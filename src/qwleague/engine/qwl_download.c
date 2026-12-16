/*
A file fetched over https on a worker — see qwl_download.h. What every
download of the client's shares: a replay's demo and the assets it lacks
(qwl_clip.c), the game's own files (qwl_update.c). Written to <path>.part
and moved into place only whole; a transfer gone quiet gives up rather than
waiting forever; how it went is a result for the caller to word.
*/

#include "quakedef.h"
#include "version.h"
#include "qwl_download.h"
#include "qwl_api.h"
#include "qwl_host.h"
#include "qwl_pool.h"

#include <curl/curl.h>

#define DL_STALL_BYTES 1L      // a download slower than this many bytes a second...
#define DL_STALL_SECS  20L     // ...for this long has stalled: it fails, saying so
#define DL_CONNECT_SECS 15L    // ...and a host that doesn't answer in this long, never answered
#define DL_REDIRECTS    5L     // a redirect's redirects followed at most

typedef struct {
	FILE           *f;
	const qwl_dl_t *d;
	int64_t         got;       // bytes written so far...
	qbool           too_big;   // ...past d->max_bytes: stopped
} dl_t;

// curl's write callback: size * nmemb bytes (curl's size is 1; it caps a
// piece at CURL_MAX_WRITE_SIZE, so the product can't wrap) written, and handed
// on. Returns the bytes written: short, curl stops (CURLE_WRITE_ERROR). Past
// max_bytes it stops too, counted here: curl's own cap reads a length the
// server sends, and one sent in chunks says none.
static size_t Write(void *chunk, size_t size, size_t nmemb, void *p)
{
	dl_t *dl = (dl_t *)p;
	size_t n = size * nmemb, wrote;
	if (dl->d->max_bytes > 0 && dl->got + (int64_t)n > dl->d->max_bytes) {
		dl->too_big = true;
		return 0;
	}
	wrote = fwrite(chunk, 1, n, dl->f);
	dl->got += (int64_t)wrote;
	if (dl->d->piece && wrote) dl->d->piece(dl->d->ctx, chunk, wrote);
	return wrote;
}

static int Progress(void *p, curl_off_t total, curl_off_t now, curl_off_t ut, curl_off_t un)
{
	const qwl_dl_t *d = ((dl_t *)p)->d;
	if (QWL_Pool_Quitting()) return 1;   // (1 aborts the transfer)
	return d->go_on && !d->go_on(d->ctx, (int64_t)now, (int64_t)total) ? 1 : 0;
}

// What a finished transfer came to.
static qwl_dl_result_t Result(CURLcode res, long status, curl_off_t got, qbool written, int64_t min_bytes)
{
	if (res == CURLE_ABORTED_BY_CALLBACK) return QWL_DL_CANCELLED;
	if (res == CURLE_WRITE_ERROR || (res == CURLE_OK && status == 200 && !written)) return QWL_DL_DISK;
	if (res == CURLE_FILESIZE_EXCEEDED) return QWL_DL_TOO_BIG;
	if (res == CURLE_OPERATION_TIMEDOUT) return got ? QWL_DL_STALLED : QWL_DL_NO_ANSWER;
	if (res == CURLE_COULDNT_CONNECT || res == CURLE_COULDNT_RESOLVE_HOST) return QWL_DL_UNREACHABLE;
	if (res != CURLE_OK) return QWL_DL_FAILED;
	if (status == 404) return QWL_DL_NOT_FOUND;
	if (status != 200) return QWL_DL_REFUSED;
	return got < min_bytes ? QWL_DL_EMPTY : QWL_DL_OK;
}

// Whether this is a dev box: the API on plain http, which QWLA_BaseOk allows
// to localhost and 127.0.0.1 alone (QWL_API). There, and nowhere else, a
// download may skip TLS: its stand-ins may be plain http too (c-standard §12).
static qbool DevBox(void)
{
	return !strncmp(QWL_API_Base(), "http://", 7);
}

qwl_dl_result_t QWL_Download(const qwl_dl_t *d, long *status, char *detail, size_t detailn)
{
	char tmp[MAX_OSPATH];
	const char *proto;
	qwl_dl_result_t result;
	curl_off_t got = 0;   // bytes in: none, the host never answered; some, the transfer stalled
	CURLcode res;
	CURL *curl;
	qbool written;
	dl_t dl;

	*status = 0;
	detail[0] = '\0';
	if (snprintf(tmp, sizeof(tmp), "%s.part", d->path) >= (int)sizeof(tmp) || !(dl.f = fopen(tmp, "wb"))) return QWL_DL_DISK;
	dl.d = d;
	dl.got = 0;
	dl.too_big = false;
	if (!(curl = curl_easy_init())) {
		fclose(dl.f);   // (nothing written)
		remove(tmp);
		return QWL_DL_NO_START;
	}
	curl_easy_setopt(curl, CURLOPT_URL, d->url);
	proto = DevBox() ? "http,https" : "https";   // (no file:// or the like, nor a file swapped on its way)
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, proto);
	curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, proto);
	curl_easy_setopt(curl, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)d->max_bytes);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, Write);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &dl);
	curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, Progress);
	curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &dl);
	curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);   // a public file: no session sent
	curl_easy_setopt(curl, CURLOPT_MAXREDIRS, DL_REDIRECTS);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, DL_CONNECT_SECS);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, DL_STALL_BYTES);   // a transfer gone quiet: given up, not waited on forever
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, DL_STALL_SECS);
	curl_easy_setopt(curl, CURLOPT_USERAGENT, "QWLeague-Client/" VERSION_NUMBER);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);   // (its alarm-based DNS timeout isn't thread-safe: c-standard §14)
	res = curl_easy_perform(curl);
	if (res == CURLE_OK) curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, status);
	curl_easy_getinfo(curl, CURLINFO_SIZE_DOWNLOAD_T, &got);
	if (res != CURLE_OK) strlcpy(detail, curl_easy_strerror(res), detailn);
	curl_easy_cleanup(curl);
	written = QWL_Host_FlushFile(dl.f);
	written = fclose(dl.f) == 0 && written;
	result = dl.too_big ? QWL_DL_TOO_BIG : Result(res, *status, got, written, d->min_bytes);
	if (result == QWL_DL_OK && !QWL_Host_ReplaceFile(tmp, d->path)) result = QWL_DL_PLACE;
	if (result != QWL_DL_OK) remove(tmp);
	return result;
}
