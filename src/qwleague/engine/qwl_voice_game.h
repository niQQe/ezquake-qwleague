/*
In-client voice on the game server's wire: what snd_voip.c's hooks call, on
the main thread. The rest of it (the queues, the worker's side) is in
qwl_voice_internal.h; how it fits: qwl_voice_game.c.
*/
#ifndef QWL_VOICE_GAME_H
#define QWL_VOICE_GAME_H

// A voice message from the server (svc_fte_voicechat) as S_Voip_Parse read it:
// the sender's slot, the generation byte whole (codec in the high bits), the
// sequence byte and the packet (bytes long, at most 1024 by upstream's check;
// what is over QWLV_MAX_OPUS, 1000, is taken and thrown away; copied, not kept).
// Only a teammate's is played: our own slot, a spectator, another team and an
// empty slot are taken and dropped (a server's routing bug, or an echo).
// True when our voice has taken it, so upstream's playback is to leave it
// alone (taken and dropped too once you left your match's voice:
// QWLV_Game_Hush); false when it isn't ours to take (our voice isn't on the
// game server, another codec, a demo playing). Main thread.
qbool QWL_VoiceGame_Receive(unsigned int sender, int gen_byte, int seq_byte, const unsigned char *data, int bytes);

// Called before each packet to the server goes out, as S_Voip_Transmit is:
// our frames written into buf (NULL: voice may not go out now, and what's
// waiting is thrown away). True when our voice owns sending, or you left your
// match's voice (nothing is written then), so upstream's capture is to stay
// off; false when it isn't on. Main thread.
qbool QWL_VoiceGame_Transmit(unsigned char clc, sizebuf_t *buf);

#endif
