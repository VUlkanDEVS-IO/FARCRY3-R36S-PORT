#version 450

layout(location = 0) in vec3 in_position;

layout(set = 1, binding = 0, std140) uniform SystemConstants {
    mat4 transform;
} system_constants;

layout(location = 0) out vec2 out_uv;

void main() {
    gl_Position = system_constants.transform * vec4(in_position, 1.0);
    out_uv = in_position.xy;
}
