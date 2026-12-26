#version 450
layout(location = 0) out vec4 out_color;
layout(set = 0, binding = 0, rgba8) uniform writeonly image2D output_image;
void main() {
  imageStore(output_image, ivec2(0, 0), vec4(0.0, 1.0, 0.0, 1.0));
  out_color = vec4(1.0, 1.0, 1.0, 1.0);
}
