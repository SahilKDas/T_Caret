#version 450

layout(location = 0) in vec4 vertex_color;
layout(location = 1) in vec3 world_normal;
layout(location = 2) in vec3 world_position;

layout(location = 0) out vec4 out_color;

void main() {
    const vec3 light_direction = normalize(vec3(-0.45, 0.8, 0.55));
    const vec3 view_position = vec3(0.0, 1.5, 6.0);
    vec3 normal = normalize(world_normal);
    float diffuse = max(dot(normal, light_direction), 0.0);
    vec3 view_direction = normalize(view_position - world_position);
    vec3 half_vector = normalize(light_direction + view_direction);
    float specular = pow(max(dot(normal, half_vector), 0.0), 48.0);
    float rim = pow(1.0 - max(dot(normal, view_direction), 0.0), 2.0);
    vec3 lit = vertex_color.rgb * (0.16 + diffuse * 0.78) + vec3(specular * 0.6 + rim * 0.12);
    out_color = vec4(lit, vertex_color.a);
}
