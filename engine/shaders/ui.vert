#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec4 in_color;
layout(location = 3) in vec2 in_texture_coordinates;

layout(location = 0) out vec4 vertex_color;
layout(location = 1) out vec2 texture_coordinates;

void main() {
    gl_Position = vec4(in_position.xy, 0.0, 1.0);
    vertex_color = in_color;
    texture_coordinates = in_texture_coordinates;
}
