#version 330 core
// One ordered triangle instance references an immutable mesh and an object transform.
layout(location = 0) in uvec2 a_Triangle;
uniform samplerBuffer u_Mesh;
uniform samplerBuffer u_Instances;
out vec4 v_Color;
out vec2 v_UV;
out float v_Emission;

void main()
{
    int vertex = (int(a_Triangle.x) + gl_VertexID) * 3;
    vec4 geometry = texelFetch(u_Mesh, vertex);
    vec4 color = texelFetch(u_Mesh, vertex + 1);
    float emission = texelFetch(u_Mesh, vertex + 2).x;
    int instance = int(a_Triangle.y) * 4;
    vec4 basis = texelFetch(u_Instances, instance);
    vec4 offset = texelFetch(u_Instances, instance + 1);
    vec4 tint = texelFetch(u_Instances, instance + 2);
    vec4 uv = texelFetch(u_Instances, instance + 3);
    vec2 p = vec2(basis.x * geometry.x + basis.y * geometry.y,
                  basis.z * geometry.x + basis.w * geometry.y) +
             offset.xy;
    gl_Position = vec4(p.x / 640.0 - 1.0, 1.0 - p.y / 400.0, 0.0, 1.0);
    v_Color = color * tint;
    v_Color.rgb = mix(v_Color.rgb, vec3(0.95, 0.87, 0.75), step(0.001, offset.z));
    v_UV = uv.x >= 0.0 ? mix(uv.xy, uv.zw, geometry.xy) : geometry.zw;
    v_Emission = emission + offset.w;
}
