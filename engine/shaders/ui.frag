#version 450

layout(location = 0) in vec4 vertex_color;
layout(location = 1) in vec2 texture_coordinates;
layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D font_atlas;

void main() {
    float coverage = texture(font_atlas, texture_coordinates).r;
    out_color = vec4(vertex_color.rgb, vertex_color.a * coverage);
}
