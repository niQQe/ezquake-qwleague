#ezquake-definitions

// QWLeague: the 3D view through the player's gamma and contrast, alone — the
// classic renderer's (glc_qwl_world_gamma.fragment.glsl).

varying vec2 TextureCoord;

void main()
{
	gl_Position = gl_Vertex;
	TextureCoord = gl_MultiTexCoord0.xy;
}
