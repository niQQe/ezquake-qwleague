/*
Warps in the game's 3D view: the picture bent round a point, as heat or a lens
bends what's seen through it. Orb mode's (qwl_orb.c): a slow shimmering lens
round a live orb, a ring that runs out from its burst, a twist that pinches
shut where a player teleported out and a shimmer left hanging there after, and
where they land the picture bulging out once, as if pushed aside. Each frame
the 3D view, nothing 2D on it
yet, is copied and drawn back through the warp shader (qwl_warp.fragment.glsl),
and only while a warp is up and in sight: a frame with none costs nothing.

Main thread only.
*/
#ifndef QWL_WARP_H
#define QWL_WARP_H

#define QWL_WARPS_DRAWN 8   // warps the shader takes in one frame (its WARPS)

// The shader's shapes, in its order.
typedef enum {
	WARP_SHAPE_LENS,     // the picture magnified round a point, its edge shimmering
	WARP_SHAPE_RIPPLE,   // a ring running out, gone by its end
	WARP_SHAPE_PINCH     // a twist drawn shut and let go
} qwl_warp_shape_t;

// One frame's warps, as the shader takes them. Plain data.
typedef struct qwl_warp_frame_s {
	float at[QWL_WARPS_DRAWN][4];    // centre (pixels, from the screen's bottom left), reach (pixels), shape (qwl_warp_shape_t)
	float how[QWL_WARPS_DRAWN][4];   // strength, progress 0..1, fade 0..1, seed
	int   count;
	float view[4];                   // the 3D view in texture coords: x0, y0, x1, y1 (nothing outside it touched)
	float pixels[2];                 // the screen's size
	float time;                      // seconds, wrapped: the shimmer's clock
} qwl_warp_frame_t;

// A lens held on key (an entity number, > 0) at origin this frame: it fades in
// while it's held and in sight, and out once it isn't.
void QWL_Warp_Hold(int key, const vec3_t origin);

// A ring run out from origin (a burst).
void QWL_Warp_Ripple(const vec3_t origin);

// A twist pinched shut at origin (a player teleported out), and a shimmer
// left hanging there a while after it: where they were.
void QWL_Warp_Pinch(const vec3_t origin);

// The picture bulged out once round origin and let go, a player's size and a
// half (a player landed there: the air pushed aside).
void QWL_Warp_Arrive(const vec3_t origin);

// The frame's warps drawn over the 3D view: after R_RenderView, before
// anything 2D. Nothing when none is up and in sight.
void QWL_Warp_Draw(void);

// The renderers' passes (glm_framebuffer.c, glc_framebuffer.c): the screen as
// drawn so far copied and drawn back through the warps. frame->count > 0.
void GLM_QWL_Warp(const qwl_warp_frame_t *frame);
void GLC_QWL_Warp(const qwl_warp_frame_t *frame);

#endif
