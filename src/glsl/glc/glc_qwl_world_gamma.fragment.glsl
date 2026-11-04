#version 120

#ezquake-definitions

// QWLeague: the 3D view through the player's gamma and contrast, as the
// hardware gamma ramp has them (V_UpdatePalette): contrast first, clamped,
// then the gamma curve — the classic renderer's twin of
// qwl_world_gamma.fragment.glsl (GLC_QWL_WorldGamma).

uniform sampler2D base;
uniform float worldGamma;
uniform float worldContrast;

varying vec2 TextureCoord;

void main()
{
	vec3 c = min(texture2D(base, TextureCoord).rgb * worldContrast, vec3(1.0));
	gl_FragColor = vec4(pow(c, vec3(worldGamma)), 1.0);
}
