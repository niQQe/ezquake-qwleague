#ezquake-definitions

// QWLeague: the 3D view drawn back through the frame's warps — the classic
// renderer's (glc_qwl_warp.fragment.glsl).

varying vec2 TextureCoord;

void main()
{
	gl_Position = gl_Vertex;
	TextureCoord = gl_MultiTexCoord0.xy;
}
