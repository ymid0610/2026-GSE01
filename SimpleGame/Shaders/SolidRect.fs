#version 330 core
in vec4 v_Color;
in vec2 v_UV;
uniform sampler2D u_Font;
layout(location=0) out vec4 FragColor;
void main() {
    float coverage = v_UV.x < 0.0 ? 1.0 : texture(u_Font, v_UV).r;
    FragColor = vec4(v_Color.rgb, v_Color.a * coverage);
}