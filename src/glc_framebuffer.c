/*
Copyright (C) 2018 ezQuake team

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
*/

// GLM_FrameBuffer.c
// Framebuffer support in OpenGL core

#ifdef RENDERER_OPTION_CLASSIC_OPENGL

// For the moment, also contains general framebuffer code as immediate-mode isn't supported

#include "quakedef.h"
#include "qwl_host.h"   // QWLeague: QWL_UI_Neutralize
#include "qwl_warp.h"
#include "gl_model.h"
#include "gl_local.h"
#include "glc_local.h"
#include "gl_framebuffer.h"
#include "tr_types.h"
#include "r_buffers.h"
#include "r_state.h"
#include "r_program.h"
#include "r_renderer.h"
#include "r_matrix.h"
#include "r_texture.h"

#define POST_PROCESS_PALETTE    1
#define POST_PROCESS_3DONLY     2
#define POST_PROCESS_FXAA       4

static texture_ref non_framebuffer_screen_texture;
static texture_ref qwl_world_gamma_texture;   // QWLeague: the screen copies of GLC_QWL_WorldGamma and GLC_QWL_Warp
static texture_ref qwl_warp_texture;

// QWLeague: a vid_restart frees every texture, these with them, and the slots
// they held soon go to others: a stale reference here would delete another
// texture as its own (UI text's glyph page, after an import's restart, drew
// blocks). So they're forgotten, then made again.
static void ScreenTexturesForget(void)
{
	static int restart_seen = -1;
	if (restart_seen == vid_restart_count) {
		return;
	}
	restart_seen = vid_restart_count;
	R_TextureReferenceInvalidate(non_framebuffer_screen_texture);
	R_TextureReferenceInvalidate(qwl_world_gamma_texture);
	R_TextureReferenceInvalidate(qwl_warp_texture);
}

qbool GLC_CompilePostProcessProgram(void)
{
	extern cvar_t vid_software_palette, vid_framebuffer;
	int fxaa_preset = GL_FramebufferFxaaPreset();
	int post_process_flags =
		(vid_software_palette.integer ? POST_PROCESS_PALETTE : 0) |
		(vid_framebuffer.integer == USE_FRAMEBUFFER_3DONLY ? POST_PROCESS_3DONLY : 0) |
		(fxaa_preset > 0 ? POST_PROCESS_FXAA : 0) | (fxaa_preset << 4); // mix in preset to detect change

	if (R_ProgramRecompileNeeded(r_program_post_process_glc, post_process_flags)) {
		static char included_definitions[131072];

		memset(included_definitions, 0, sizeof(included_definitions));
		if (post_process_flags & POST_PROCESS_PALETTE) {
			strlcat(included_definitions, "#define EZ_POSTPROCESS_PALETTE\n", sizeof(included_definitions));
		}
		if (post_process_flags & POST_PROCESS_3DONLY) {
			strlcat(included_definitions, "#define EZ_POSTPROCESS_OVERLAY\n", sizeof(included_definitions));
		}
		if (post_process_flags & POST_PROCESS_FXAA) {
			qbool supported = true;
			if (glConfig.coreProfile) {
				// gpu_shader4 and gpu_shader5 functionality is core in GL 3.3+
			}
			else {
				if (!GL_VersionAtLeast(3, 0) || !SDL_GL_ExtensionSupported("GL_EXT_gpu_shader4"))
				{
					Com_Printf("WARNING: Missing GL_EXT_gpu_shader4, FXAA not available.");
					supported = false;
				}

				if (!GL_VersionAtLeast(4, 2) || !SDL_GL_ExtensionSupported("GL_ARB_gpu_shader5"))
				{
					Com_Printf("WARNING: Missing GL_ARB_gpu_shader5, FXAA not available.");
					supported = false;
				}
			}
			if (supported)
			{
				extern const unsigned char fxaa_h_glsl[];
				char buffer[64] = {0};
				const char *settings;
				if (glConfig.coreProfile) {
					settings =
						"#define EZ_POSTPROCESS_FXAA\n"
						"#define FXAA_PC 1\n"
						"#define FXAA_GLSL_130 1\n"
						"#define FXAA_GREEN_AS_LUMA 1\n";
				}
				else {
					settings =
						"#extension GL_EXT_gpu_shader4 : enable\n"
#ifndef __APPLE__
						"#extension GL_ARB_gpu_shader5 : enable\n"
#endif
						"#define EZ_POSTPROCESS_FXAA\n"
						"#define FXAA_PC 1\n"
						"#define FXAA_GLSL_120 1\n"
						"#define FXAA_GREEN_AS_LUMA 1\n";
				}
				snprintf(buffer, sizeof(buffer), "#define FXAA_QUALITY__PRESET %d\n", fxaa_preset);
				strlcat(included_definitions, settings, sizeof(included_definitions));
				strlcat(included_definitions, buffer, sizeof(included_definitions));
				strlcat(included_definitions, (const char *)fxaa_h_glsl, sizeof(included_definitions));
			}
		}

		// Initialise program for drawing image
		R_ProgramCompileWithInclude(r_program_post_process_glc, included_definitions);

		R_ProgramSetCustomOptions(r_program_post_process_glc, post_process_flags);
	}

	return R_ProgramReady(r_program_post_process_glc);
}

void GLC_RenderFramebuffers(void)
{
	qbool flip2d = GL_FramebufferEnabled2D();
	qbool flip3d = GL_FramebufferEnabled3D();

	if (GLC_CompilePostProcessProgram()) {
		float blend_alpha = R_PostProcessViewBlend() ? v_blend[3] : 0;
		float blend_values[4] = {
			v_blend[0] * blend_alpha,
			v_blend[1] * blend_alpha,
			v_blend[2] * blend_alpha,
			1 - blend_alpha
		};
		float gamma = bound(0.3, v_gamma.value, 3);
		float contrast = bound(1, v_contrast.value, 3);

		if (R_OldGammaBehaviour()) {
			extern float vid_gamma;

			// The palette and textures already have vid_gamma baked in
			gamma /= vid_gamma;
			contrast = pow(contrast, vid_gamma);
		}

		R_ProgramUse(r_program_post_process_glc);
		// QWLeague: neutral gamma and contrast under the UI (QWL_UI_Neutralize)
		R_ProgramUniform1f(r_program_uniform_post_process_glc_gamma, QWL_UI_Neutralize(gamma));
		R_ProgramUniform4fv(r_program_uniform_post_process_glc_v_blend, blend_values);
		R_ProgramUniform1f(r_program_uniform_post_process_glc_contrast, QWL_UI_Neutralize(contrast));
		R_ProgramUniform1f(r_program_uniform_post_process_glc_r_inv_width, 1.0f / (float)VID_ScaledWidth3D());
		R_ProgramUniform1f(r_program_uniform_post_process_glc_r_inv_height, 1.0f / (float)VID_ScaledHeight3D());
		R_ApplyRenderingState(r_state_default_2d);

		if (flip2d && flip3d) {
			renderer.TextureUnitBind(0, GL_FramebufferTextureReference(framebuffer_std, fbtex_standard));
			renderer.TextureUnitBind(1, GL_FramebufferTextureReference(framebuffer_hud, fbtex_standard));

			R_ProgramUniform1i(r_program_uniform_post_process_glc_base, 0);
			R_ProgramUniform1i(r_program_uniform_post_process_glc_overlay, 1);
		}
		else if (flip3d) {
			renderer.TextureUnitBind(0, GL_FramebufferTextureReference(framebuffer_std, fbtex_standard));

			R_ProgramUniform1i(r_program_uniform_post_process_glc_base, 0);
		}
		else if (flip2d) {
			renderer.TextureUnitBind(0, GL_FramebufferTextureReference(framebuffer_hud, fbtex_standard));

			R_ProgramUniform1i(r_program_uniform_post_process_glc_overlay, 0);
		}
		else {
			// Create screen texture if required
			ScreenTexturesForget();   // QWLeague
			if (!R_TextureReferenceIsValid(non_framebuffer_screen_texture) || R_TextureWidth(non_framebuffer_screen_texture) != glwidth || R_TextureHeight(non_framebuffer_screen_texture) != glheight) {
				if (R_TextureReferenceIsValid(non_framebuffer_screen_texture)) {
					renderer.TextureDelete(non_framebuffer_screen_texture);
				}
				non_framebuffer_screen_texture = R_LoadTexture("glc:postprocess", glwidth, glheight, NULL, TEX_NOCOMPRESS | TEX_NOSCALE | TEX_NO_TEXTUREMODE, 4);
				if (R_TextureReferenceIsValid(non_framebuffer_screen_texture))
					renderer.TextureSetFiltering(non_framebuffer_screen_texture, texture_minification_nearest, texture_magnification_nearest);
			}

			if (!R_TextureReferenceIsValid(non_framebuffer_screen_texture)) {
				return;
			}

			// Copy from screen to texture
			renderer.TextureUnitBind(0, non_framebuffer_screen_texture);
			GL_BuiltinProcedure(glCopyTexSubImage2D, "mode=GL_TEXTURE_2D(%u), level=%d, xoffset=%d, yoffset=%d, x=%d, y=%d, width=%d, height=%d", GL_TEXTURE_2D, 0, 0, 0, 0, 0, glwidth, glheight);
		}

		R_IdentityModelView();
		R_IdentityProjectionView();

		GLC_Begin(GL_TRIANGLE_STRIP);
		// Top left corner.
		glTexCoord2f(0, 0);
		GLC_Vertex2f(-1, -1);

		// Upper right corner.
		glTexCoord2f(0, 1);
		GLC_Vertex2f(-1, 1);

		// Bottom right corner.
		glTexCoord2f(1, 0);
		GLC_Vertex2f(1, -1);

		// Bottom left corner.
		glTexCoord2f(1, 1);
		GLC_Vertex2f(1, 1);
		GLC_End();

		R_ProgramUse(r_program_none);
	}
}

// QWLeague: the texture the screen as drawn so far is copied into, to be drawn
// back through a QWLeague pass — the classic renderer's (GLM_QWL_ScreenTexture):
// made (again) at the screen's size, with the filtering given. False when it
// can't be.
static qbool GLC_QWL_ScreenTexture(texture_ref *texture, const char *name, texture_minification_id min, texture_magnification_id mag)
{
	ScreenTexturesForget();
	if (R_TextureReferenceIsValid(*texture) && R_TextureWidth(*texture) == glwidth && R_TextureHeight(*texture) == glheight) {
		return true;
	}
	if (R_TextureReferenceIsValid(*texture)) {
		renderer.TextureDelete(*texture);
	}
	*texture = R_LoadTexture(name, glwidth, glheight, NULL, TEX_NOCOMPRESS | TEX_NOSCALE | TEX_NO_TEXTUREMODE, 4);
	if (!R_TextureReferenceIsValid(*texture)) {
		return false;
	}
	renderer.TextureSetFiltering(*texture, min, mag);
	return true;
}

// QWLeague: texture (bound to unit 0, the program in use) filled with the screen
// as drawn so far and drawn back over the whole of it through the program.
static void GLC_QWL_ScreenRedraw(texture_ref texture)
{
	R_ApplyRenderingState(r_state_default_2d);
	renderer.TextureUnitBind(0, texture);
	GL_BuiltinProcedure(glCopyTexSubImage2D, "mode=GL_TEXTURE_2D(%u), level=%d, xoffset=%d, yoffset=%d, x=%d, y=%d, width=%d, height=%d", GL_TEXTURE_2D, 0, 0, 0, 0, 0, glwidth, glheight);

	R_IdentityModelView();
	R_IdentityProjectionView();

	GLC_Begin(GL_TRIANGLE_STRIP);
	glTexCoord2f(0, 0);
	GLC_Vertex2f(-1, -1);
	glTexCoord2f(0, 1);
	GLC_Vertex2f(-1, 1);
	glTexCoord2f(1, 0);
	GLC_Vertex2f(1, -1);
	glTexCoord2f(1, 1);
	GLC_Vertex2f(1, 1);
	GLC_End();

	R_ProgramUse(r_program_none);
}

// QWLeague: the 3D view alone through the player's gamma and contrast — the
// classic renderer's twin of GLM_QWL_WorldGamma (the match screen's flyover
// under a menu that keeps the frame's gamma neutral). The screen as drawn so
// far, nothing 2D yet, copied and drawn back through the curve.
qbool GLC_CompileQWLWorldGammaProgram(void);
qbool GLC_CompileQWLWorldGammaProgram(void)
{
	if (R_ProgramRecompileNeeded(r_program_qwl_world_gamma_glc, 0)) {
		R_ProgramCompile(r_program_qwl_world_gamma_glc);
	}
	return R_ProgramReady(r_program_qwl_world_gamma_glc);
}

void GLC_QWL_WorldGamma(float gamma, float contrast)
{
	if (!GLC_CompileQWLWorldGammaProgram()) {
		return;
	}
	if (!GLC_QWL_ScreenTexture(&qwl_world_gamma_texture, "qwl:worldgamma-glc", texture_minification_nearest, texture_magnification_nearest)) {
		return;
	}
	R_Viewport(0, 0, glwidth, glheight);
	R_ProgramUse(r_program_qwl_world_gamma_glc);
	R_ProgramUniform1i(r_program_uniform_qwl_world_gamma_glc_base, 0);
	R_ProgramUniform1f(r_program_uniform_qwl_world_gamma_glc_gamma, gamma);
	R_ProgramUniform1f(r_program_uniform_qwl_world_gamma_glc_contrast, contrast);
	GLC_QWL_ScreenRedraw(qwl_world_gamma_texture);
}

// QWLeague: the 3D view bent round orb mode's warps — the classic renderer's
// twin of GLM_QWL_Warp. Not over a multisampled framebuffer, which can't be
// copied from.
extern cvar_t vid_framebuffer_multisample;

qbool GLC_CompileQWLWarpProgram(void);
qbool GLC_CompileQWLWarpProgram(void)
{
	if (R_ProgramRecompileNeeded(r_program_qwl_warp_glc, 0)) {
		R_ProgramCompile(r_program_qwl_warp_glc);
	}
	return R_ProgramReady(r_program_qwl_warp_glc);
}

void GLC_QWL_Warp(const qwl_warp_frame_t *frame)
{
	if (GL_FramebufferEnabled3D() && vid_framebuffer_multisample.integer > 1) {
		return;
	}
	if (!GLC_CompileQWLWarpProgram()) {
		return;
	}
	if (!GLC_QWL_ScreenTexture(&qwl_warp_texture, "qwl:warp-glc", texture_minification_linear, texture_magnification_linear)) {
		return;
	}
	R_Viewport(0, 0, glwidth, glheight);
	R_ProgramUse(r_program_qwl_warp_glc);
	R_ProgramUniform1i(r_program_uniform_qwl_warp_glc_base, 0);
	R_ProgramUniform4fv(r_program_uniform_qwl_warp_glc_at, &frame->at[0][0]);
	R_ProgramUniform4fv(r_program_uniform_qwl_warp_glc_how, &frame->how[0][0]);
	R_ProgramUniform1i(r_program_uniform_qwl_warp_glc_count, frame->count);
	R_ProgramUniform4fv(r_program_uniform_qwl_warp_glc_view, frame->view);
	R_ProgramUniform2fv(r_program_uniform_qwl_warp_glc_pixels, frame->pixels);
	R_ProgramUniform1f(r_program_uniform_qwl_warp_glc_time, frame->time);
	GLC_QWL_ScreenRedraw(qwl_warp_texture);
}

#endif // #ifdef RENDERER_OPTION_CLASSIC_OPENGL
