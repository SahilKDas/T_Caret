#version 450

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec4 in_color;
layout(location = 2) in vec3 in_normal;

layout(push_constant) uniform Transform {
    mat4 view_projection;
    mat4 model;
} transform;

layout(location = 0) out vec4 vertex_color;
layout(location = 1) out vec3 world_normal;
layout(location = 2) out vec3 world_position;

void main() {
    vec4 world = transform.model * vec4(in_position, 1.0);
    gl_Position = transform.view_projection * world;
    vertex_color = in_color;
    world_normal = normalize(mat3(transpose(inverse(transform.model))) * in_normal);
    world_position = world.xyz;
}
