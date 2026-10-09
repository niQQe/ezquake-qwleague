#ezquake-definitions

// QWLeague 3D models (qwl_model3d.c): position through modelMvp; the normal
// turned with the model (modelTurn), so the lights stay with the camera.

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 texCoord;

uniform mat4 modelMvp;
uniform mat4 modelTurn;

out vec3 fsNormal;
out vec2 fsTexCoord;

void main(void)
{
	gl_Position = modelMvp * vec4(position, 1.0);
	fsNormal = (modelTurn * vec4(normal, 0.0)).xyz;
	fsTexCoord = texCoord;
}
