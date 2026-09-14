#version 330 core
in vec2 v_UV;
uniform sampler2D u_Source;
uniform float u_Threshold;
layout(location = 0) out vec4 FragColor;

void main()
{
    // u_Source contains visible emission only, not diffuse scene brightness.
    // A footprint average retains small lamps during the half-resolution reduction.
    vec2 texel = 0.5 / vec2(textureSize(u_Source, 0));
    vec3 color = texture(u_Source, v_UV + vec2(-texel.x, -texel.y)).rgb;
    color += texture(u_Source, v_UV + vec2(texel.x, -texel.y)).rgb;
    color += texture(u_Source, v_UV + vec2(-texel.x, texel.y)).rgb;
    color += texture(u_Source, v_UV + vec2(texel.x, texel.y)).rgb;
    color *= 0.25;
    float brightness = max(max(color.r, color.g), color.b);
    float knee = max(u_Threshold * 0.4, 0.0001);
    float soft = clamp(brightness - u_Threshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee);
    float contribution = max(brightness - u_Threshold, soft) / max(brightness, 0.0001);
    FragColor = vec4(color * contribution, 1.0);
}