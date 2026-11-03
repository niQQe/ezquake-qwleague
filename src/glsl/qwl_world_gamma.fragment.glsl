#ezquake-definitions

// QWLeague: the 3D view through the player's gamma and contrast, as the
// hardware gamma ramp has them (V_UpdatePalette): contrast first, clamped,
// then the gamma curve. The menu's up over it with neutral gamma, so only the
// game gets the player's look (GLM_QWL_WorldGamma).

in vec2 TextureCoord;
out vec4 frag_colour;

uniform sampler2D base;
uniform float worldGamma;
uniform float worldContrast;

void main()
{
	vec3 c = min(texture(base, TextureCoord).rgb * worldContrast, vec3(1));
	frag_colour = vec4(pow(c, vec3(worldGamma)), 1);
}
