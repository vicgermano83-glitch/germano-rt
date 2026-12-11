#version 450
layout(location = 0) in vec4 vertexColor;
layout(location = 1) in vec3 worldNormal;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 normal = normalize(worldNormal);
    vec3 lightDirection = normalize(vec3(-0.38, 0.82, 0.42));
    float diffuse = max(dot(normal, lightDirection), 0.0);
    float ambient = 0.24;
    float lighting = ambient + diffuse * 0.76;
    vec3 litColor = max(vertexColor.rgb, vec3(0.0)) * lighting;
    outColor = vec4(litColor, vertexColor.a);
}
