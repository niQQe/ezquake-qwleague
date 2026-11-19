#ezquake-definitions

#ifdef MIXED_SAMPLING
EZ_LAYOUT_BINDING(0) uniform sampler2D tex[2];
#else
EZ_LAYOUT_BINDING(0) uniform sampler2D tex;
#endif

in vec2 TextureCoord;
in vec4 Colour;
in float AlphaTest;
in float Additive;   // QWLeague: Draw_SetAdditive
#ifdef MIXED_SAMPLING
flat in int IsNearest;
#endif

out vec4 frag_colour;

void main()
{
	vec4 texColor;

#ifdef MIXED_SAMPLING
	texColor = texture(tex[IsNearest], TextureCoord);
#else
	texColor = texture(tex, TextureCoord);
#endif

	if (AlphaTest != 0 && texColor.a < 0.666) {
		discard;
	}

#ifdef PREMULT_ALPHA_HACK
	// Some people prefer the smoothing effect from ezQuake < 3.5,
	//   caused by the alpha being blended incorrectly & effectively applied twice
	texColor.r *= texColor.a;
	texColor.g *= texColor.a;
	texColor.b *= texColor.a;
#endif

	frag_colour = texColor * Colour;
	// QWLeague: premultiplied blending (ONE, ONE_MINUS_SRC_ALPHA): with no alpha left the
	// colour is only added to what's below
	frag_colour.a *= 1.0 - Additive;
}
