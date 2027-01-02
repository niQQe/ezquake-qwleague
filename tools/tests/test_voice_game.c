/*
Voice on the game server's wire (qwl_voice_game.c): whose voice is taken from
upstream's playback and whose is played, what goes out, and that once you
left your match's voice nothing is heard or sent, by us or by upstream's own.
*/

#include "quakedef.h"
#include "qwl_voice.h"
#include "qwl_voice_internal.h"
#include "qwl_voice_game.h"
#include "qwl_test.h"

#define CLC_VOICE 83              // (any byte: the caller's)
#define ME        0
#define MATE      1
#define FOE       2
#define SPEEX_GEN 0x01            // codec 0, generation 1
#define OPUS_GEN  ((QWLV_WIRE_OPUS << 4) | 1)

// ---- the engine's, as the unit calls them

clientState_t cl;
static int captures_shut;

char *Info_ValueForKey(char *s, char *key)
{
	CHECK_STR(key, "team");
	return s;   // (a player's userinfo here is their team alone)
}

void SZ_Write(sizebuf_t *buf, const void *data, int length)
{
	CHECK(buf->cursize + length <= buf->maxsize);
	memcpy(buf->data + buf->cursize, data, (size_t)length);
	buf->cursize += length;
}

void MSG_WriteByte(sizebuf_t *sb, int c)
{
	byte b = (byte)c;
	SZ_Write(sb, &b, 1);
}

void MSG_WriteShort(sizebuf_t *sb, int c)
{
	MSG_WriteByte(sb, c & 255);
	MSG_WriteByte(sb, (c >> 8) & 255);
}

void S_Capture_Shutdown(void)
{
	captures_shut++;
}

double QWLV_Now(void)
{
	return 1;
}

// ---- the cases

static void Player(int slot, const char *team)
{
	strlcpy(cl.players[slot].name, "player", sizeof(cl.players[slot].name));
	strlcpy(cl.players[slot].userinfo, team, sizeof(cl.players[slot].userinfo));
}

static qbool Hear(int slot, int gen_byte)
{
	static const unsigned char opus[4] = { 1, 2, 3, 4 };
	return QWL_VoiceGame_Receive((unsigned)slot, gen_byte, 8, opus, sizeof(opus));
}

static int Played(void)   // what the worker would play, taken
{
	qwlv_game_in_t f;
	int n = 0;
	while (QWLV_Game_Pop(&f)) n++;
	return n;
}

static void Speak(void)
{
	static qwlv_frame_t f;
	f.len = 10;
	QWLV_Game_Push(&f, 1);
}

// The next packet out: whether our voice owns sending, and the voice bytes it took.
static qbool Send(int *bytes)
{
	static byte data[1400];
	sizebuf_t buf = { 0 };
	qbool ours;
	buf.data = data;
	buf.maxsize = sizeof(data);
	ours = QWL_VoiceGame_Transmit(CLC_VOICE, &buf);
	*bytes = buf.cursize;
	return ours;
}

static void Test_Off(void)   // voice not ours: nothing of it touched
{
	int n;
	CHECK(!Hear(MATE, OPUS_GEN));   // upstream's to play, and to send
	CHECK(!Send(&n) && n == 0);
	CHECK(captures_shut == 0);
}

static void Test_On(void)
{
	int n;
	QWLV_Game_Set(true);
	CHECK(Hear(MATE, OPUS_GEN) && Played() == 1);
	CHECK(Hear(FOE, OPUS_GEN) && Hear(ME, OPUS_GEN) && Played() == 0);   // taken, and dropped
	CHECK(!Hear(MATE, SPEEX_GEN));
	Speak();
	CHECK(Send(&n) && n == 15);   // five bytes of message, ten of packet
	CHECK(captures_shut == 1);    // upstream's mic let go, once
	CHECK(Send(&n) && n == 0 && captures_shut == 1);
}

// LEAVE, or Discord instead: before, upstream's own voice took over from ours here.
static void Test_Left(void)
{
	int n;
	QWLV_Game_Set(false);
	QWLV_Game_Hush(true);
	CHECK(Hear(MATE, OPUS_GEN) && Hear(MATE, SPEEX_GEN) && Hear(FOE, OPUS_GEN) && Played() == 0);
	Speak();
	CHECK(Send(&n) && n == 0);
	cls.demoplayback = true;
	CHECK(!Hear(MATE, OPUS_GEN));   // a demo's voice stays upstream's
	cls.demoplayback = false;
}

// Left before our voice ever took the mic: upstream's, if open, is let go of.
static void Test_LeftFirst(void)
{
	int n, before = captures_shut;
	QWLV_Game_Hush(false);
	CHECK(!Send(&n) && !Hear(MATE, OPUS_GEN));
	QWLV_Game_Hush(true);
	CHECK(Send(&n) && n == 0 && captures_shut == before + 1);
}

static void Test_Back(void)   // JOIN VOICE
{
	int n;
	QWLV_Game_Hush(false);
	QWLV_Game_Set(true);
	CHECK(Hear(MATE, OPUS_GEN) && Played() == 1);
	Speak();
	CHECK(Send(&n) && n == 15);   // (what was said while out isn't sent now)
}

int main(void)
{
	QWLV_Game_Init();
	cl.playernum = ME;
	Player(ME, "red");
	Player(MATE, "red");
	Player(FOE, "blue");
	Test_Off();
	Test_On();
	Test_Left();
	Test_LeftFirst();
	Test_Back();
	return QWL_TEST_END();
}
