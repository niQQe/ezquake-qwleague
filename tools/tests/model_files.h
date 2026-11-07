/*
Model files built in memory for the tests (test_model.c) and the fuzz
corpus: an .md3 with one surface of three vertices, one triangle and two
frames; a Quake .mdl with a 4x2 skin, three vertices, one triangle and one
frame; and a .rig of two bones for the .md3. Their numbers are what the
known-answer checks expect.
*/

#ifndef QWL_TEST_MODEL_FILES_H
#define QWL_TEST_MODEL_FILES_H

#include <stdint.h>
#include <string.h>

static inline void Put32(unsigned char *p, int32_t v) { memcpy(p, &v, 4); }
static inline void Put16(unsigned char *p, int16_t v) { memcpy(p, &v, 2); }
static inline void PutF(unsigned char *p, float v) { memcpy(p, &v, 4); }

#define MD3_LEN (108 + 108 + 68 + 12 + 24 + 48)

// An .md3: one surface "body" (shader "models/test.tga"), vertices
// (1, -2, 0.5), (2, 0, 0), (0, 3, -1) in frame 0 and twice that in frame 1,
// uv (0.25, 0.5) for the first; one triangle whose last index (7) is past
// the vertices (the parser clamps it to 2).
static inline int Md3(unsigned char *b)
{
	static const int16_t xyz[3][3] = { { 64, -128, 32 }, { 128, 0, 0 }, { 0, 192, -64 } };
	unsigned char *s = b + 108;
	int f, i;
	memset(b, 0, MD3_LEN);
	memcpy(b, "IDP3", 4);
	Put32(b + 4, 15);
	Put32(b + 76, 2);              // frames
	Put32(b + 84, 1);              // surfaces
	Put32(b + 100, 108);           // where they start
	memcpy(s, "IDP3", 4);
	memcpy(s + 4, "body", 4);
	Put32(s + 72, 2);              // its frames
	Put32(s + 80, 3);              // vertices
	Put32(s + 84, 1);              // triangles
	Put32(s + 88, 176);            // triangles at
	Put32(s + 92, 108);            // shaders at
	Put32(s + 96, 188);            // texture coords at
	Put32(s + 100, 212);           // vertices at
	Put32(s + 104, 260);           // its end
	memcpy(s + 108, "models/test.tga", 15);
	Put32(s + 176, 0);
	Put32(s + 180, 1);
	Put32(s + 184, 7);
	for (i = 0; i < 3; i++) {
		PutF(s + 188 + 8 * i, 0.25f * (i + 1));
		PutF(s + 192 + 8 * i, 0.5f);
	}
	for (f = 0; f < 2; f++) for (i = 0; i < 3; i++) {
		unsigned char *x = s + 212 + 8 * (f * 3 + i);
		Put16(x, (int16_t)(xyz[i][0] * (f + 1)));
		Put16(x + 2, (int16_t)(xyz[i][1] * (f + 1)));
		Put16(x + 4, (int16_t)(xyz[i][2] * (f + 1)));
		Put16(x + 6, 0);
	}
	return MD3_LEN;
}

#define MDL_LEN (84 + 4 + 8 + 36 + 16 + 4 + 24 + 12)

// A Quake .mdl: a 4x2 skin, three vertices (one on the seam), one triangle
// facing front, one frame; scale 1, origin 0.
static inline int Mdl(unsigned char *b)
{
	int o = 84, i;
	memset(b, 0, MDL_LEN);
	memcpy(b, "IDPO", 4);
	Put32(b + 4, 6);
	for (i = 0; i < 3; i++) PutF(b + 8 + 4 * i, 1.0f);
	Put32(b + 48, 1);              // skins
	Put32(b + 52, 4);              // its width
	Put32(b + 56, 2);              // its height
	Put32(b + 60, 3);              // vertices
	Put32(b + 64, 1);              // triangles
	Put32(b + 68, 1);              // frames
	Put32(b + o, 0);               // a single skin
	for (i = 0; i < 8; i++) b[o + 4 + i] = (unsigned char)(i + 1);
	o += 4 + 8;
	for (i = 0; i < 3; i++) {      // texture coords: onseam, s, t
		Put32(b + o + 12 * i, i == 0);
		Put32(b + o + 12 * i + 4, i);
		Put32(b + o + 12 * i + 8, 1);
	}
	o += 36;
	Put32(b + o, 1);               // the triangle, facing front
	Put32(b + o + 4, 0);
	Put32(b + o + 8, 1);
	Put32(b + o + 12, 2);
	o += 16;
	Put32(b + o, 0);               // a single frame
	o += 4 + 24;
	for (i = 0; i < 3; i++) {
		b[o + 4 * i] = (unsigned char)(10 * i);
		b[o + 4 * i + 1] = (unsigned char)(20 * i);
		b[o + 4 * i + 2] = 5;
		b[o + 4 * i + 3] = 0;
	}
	return MDL_LEN;
}

#define RIG_LEN (12 + 2 * 48 + 4 + 4 + 3 * 4)

// A .rig for the .md3: bones "root" and "head" (its parent root), then the
// one surface's three vertices' weights.
static inline int Rig(unsigned char *b)
{
	int o = 12, i;
	memset(b, 0, RIG_LEN);
	memcpy(b, "QWLR", 4);
	Put32(b + 4, 1);
	Put32(b + 8, 2);
	memcpy(b + o, "root", 4);
	Put32(b + o + 32, -1);
	o += 48;
	memcpy(b + o, "head", 4);
	Put32(b + o + 32, 0);
	PutF(b + o + 44, 1.5f);
	o += 48;
	Put32(b + o, 1);               // surfaces
	Put32(b + o + 4, 3);           // the surface's vertices
	o += 8;
	for (i = 0; i < 3; i++) {
		b[o + 4 * i] = 0;
		b[o + 4 * i + 1] = (unsigned char)(i == 2 ? 9 : 1);   // a bone past the rig's: clamped to 1
		b[o + 4 * i + 2] = 255;
		b[o + 4 * i + 3] = 0;
	}
	return RIG_LEN;
}

#endif // QWL_TEST_MODEL_FILES_H
