#ezquake-definitions

// QWLeague 3D models (qwl_model3d.c): the vertex blended between two of the
// model's frames (modelLerp: 0 the first, 1 the second; one frame for a still
// model), then, a rigged one (modelSkinned), moved by its two strongest bones
// (skin: bone, bone, weight, weight; modelBones: each bone's matrix, model
// space), through modelMvp; the normal turned with it and the model
// (modelTurn), so the lights stay with the camera.

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 texCoord;
layout(location = 3) in vec3 position2;
layout(location = 4) in vec3 normal2;
layout(location = 5) in vec4 skin;

uniform mat4 modelMvp;
uniform mat4 modelTurn;
uniform float modelLerp;
uniform int modelSkinned;
uniform mat4 modelBones[32];

out vec3 fsNormal;
out mat3 fsSkin;          // the bones' turn, for the normal map's normals
out vec2 fsTexCoord;

void main(void)
{
	vec4 p = vec4(mix(position, position2, modelLerp), 1.0);
	vec3 n = mix(normal, normal2, modelLerp);
	fsSkin = mat3(1.0);
	if (modelSkinned != 0) {
		mat4 b = modelBones[int(skin.x + 0.5)] * skin.z + modelBones[int(skin.y + 0.5)] * skin.w;
		p = b * p;
		n = mat3(b) * n;
		fsSkin = mat3(b);
	}
	gl_Position = modelMvp * p;
	fsNormal = (modelTurn * vec4(n, 0.0)).xyz;
	fsTexCoord = texCoord;
}
