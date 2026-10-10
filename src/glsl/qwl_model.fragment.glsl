#ezquake-definitions

// QWLeague 3D models (qwl_model3d.c), lit from the model's maps: colour,
// object-space normals (modelNorm) and shine (modelSpec: r metal, g roughness),
// when they're there (modelMaps bits 1, 2). The colour texture carries the
// look; the lighting is a studio's: brighter from above than below, a key from
// the upper left, a fill from the right, white highlights where it's metal and
// smooth, a faint rim in the room's light colour (modelRim: rgb, a = how lit).
// Bright texels (the glows) stay lit. Normals are in view space (modelTurn).
// A character (modelMaps bit 4: rigged) is lit as a figure instead: a key from
// the upper left that leaves a shadow side, a low fill, sky above and ground
// below, metal's highlights its own colour; its bright colours are paint, not
// glows.

uniform sampler2D modelTex;
uniform sampler2D modelNorm;
uniform sampler2D modelSpec;
uniform int modelMaps;
uniform mat4 modelTurn;
uniform vec4 modelRim;

in vec3 fsNormal;
in mat3 fsSkin;
in vec2 fsTexCoord;
out vec4 frag_color;

void main(void)
{
	vec3 tex = texture(modelTex, fsTexCoord).rgb;
	vec3 n = normalize(fsNormal);
	float metal = 0.0, rough = 0.6;
	if ((modelMaps & 1) != 0) {
		n = normalize((modelTurn * vec4(fsSkin * (texture(modelNorm, fsTexCoord).rgb * 2.0 - 1.0), 0.0)).xyz);
	}
	if ((modelMaps & 2) != 0) {
		vec2 sr = texture(modelSpec, fsTexCoord).rg;
		metal = sr.r; rough = clamp(sr.g, 0.05, 1.0);
	}
	if ((modelMaps & 4) != 0) {
		vec3 kl = normalize(vec3(-0.5, 0.6, 0.62));
		vec3 fl = normalize(vec3(0.8, 0.05, 0.35));
		vec3 kh = normalize(kl + vec3(0.0, 0.0, 1.0));
		float sky = mix(0.16, 0.34, n.y * 0.5 + 0.5);
		float k = max(dot(n, kl), 0.0) * 0.85;
		float f = max(dot(n, fl), 0.0) * 0.18;
		float sh = exp2(8.0 * (1.0 - rough) + 2.0);
		vec3 sc = mix(vec3(0.05), tex * 1.2 + 0.05, metal) * (1.0 - 0.75 * rough);
		vec3 cc = tex * (sky + k + f) + sc * pow(max(dot(n, kh), 0.0), sh) * (0.4 + 2.0 * k);
		float crim = pow(1.0 - abs(n.z), 3.0);
		cc = cc * mix(0.35, 1.0, modelRim.a) + modelRim.rgb * crim * 0.22 * modelRim.a;
		frag_color = vec4(cc, 1.0);
		return;
	}
	vec3 l = normalize(vec3(-0.45, 0.55, 0.7));
	vec3 l2 = normalize(vec3(0.7, 0.1, 0.5));
	vec3 h = normalize(l + vec3(0.0, 0.0, 1.0));
	vec3 h2 = normalize(l2 + vec3(0.0, 0.0, 1.0));
	float hemi = mix(0.55, 1.0, n.y * 0.5 + 0.5);
	float key = max(dot(n, l) * 0.6 + 0.4, 0.0);
	float fill = max(dot(n, l2) * 0.5 + 0.5, 0.0);
	float shin = exp2(9.0 * (1.0 - rough) + 2.0);
	float spec = (pow(max(dot(n, h), 0.0), shin) + 0.5 * pow(max(dot(n, h2), 0.0), shin)) * mix(0.15, 0.6, metal) * (1.0 - 0.7 * rough);
	vec3 c = tex * (0.5 * hemi + 0.45 * key + 0.2 * fill) + vec3(spec);
	float rim = pow(1.0 - abs(n.z), 4.0);
	c = c * mix(0.35, 1.0, modelRim.a) + modelRim.rgb * rim * 0.12 * modelRim.a;
	float v = max(max(tex.r, tex.g), tex.b);
	float glow = max(smoothstep(0.3, 0.6, (v - min(min(tex.r, tex.g), tex.b)) * v), smoothstep(0.7, 0.95, v));
	c = max(c, tex * glow * mix(0.5, 1.15, modelRim.a));
	frag_color = vec4(c, 1.0);
}
