#version 450
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec4 inColor;
layout(location = 3) in vec2 inUv;

layout(push_constant) uniform CameraBlock {
    mat4 viewProjection;
} camera;

layout(location = 0) out vec4 vertexColor;
layout(location = 1) out vec3 worldNormal;

void main() {
    gl_Position = camera.viewProjection * vec4(inPosition, 1.0);
    vertexColor = inColor;
    worldNormal = normalize(inNormal);
}
