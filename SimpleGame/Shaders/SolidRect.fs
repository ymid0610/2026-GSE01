#version 330 core
in vec4 v_Color;
in vec2 v_UV;
in float v_Emission;
uniform sampler2D u_Font;
uniform bool u_Linearize;
layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 EmissionColor;

vec3 toLinear(vec3 color)
{
    color = clamp(color, 0.0, 1.0);
    return mix(color / 12.92, pow((color + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), color));
}

void main()
{
    float coverage = v_UV.x < 0.0 ? 1.0 : texture(u_Font, v_UV).r;
    float alpha = v_Color.a * coverage;
    vec3 base = u_Linearize ? toLinear(v_Color.rgb) : v_Color.rgb;
    vec3 emission = u_Linearize ? base * max(v_Emission, 0.0) : vec3(0.0);
    FragColor = vec4(base + emission, alpha);
    // Non-emissive opaque surfaces overwrite emission behind them, in painter order.
    // Preserve coverage for both outputs so transparent objects attenuate it correctly.
    EmissionColor = vec4(emission, alpha);
}