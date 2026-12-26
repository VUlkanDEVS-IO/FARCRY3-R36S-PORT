#version 450

layout(location = 0) in vec2 in_uv;
layout(location = 0) out vec4 out_color;

layout(set = 2, binding = 0) uniform texture2D color_texture;
layout(set = 2, binding = 1) uniform sampler color_sampler;

void main() {
    out_color = texture(sampler2D(color_texture, color_sampler), in_uv);
}
