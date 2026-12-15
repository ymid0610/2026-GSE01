#version 330 core
in vec4 v_Color;
in vec2 v_UV;
in float v_Emission;
flat in int v_Image;
uniform sampler2D u_Font, u_Panel, u_Icons, u_Passion, u_Button;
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
    vec4 texel = vec4(1.0);
    if (v_Image == 1)
    {
        texel = texture(u_Panel, v_UV);
    }
    else if (v_Image == 2)
    {
        texel = texture(u_Icons, v_UV);
    }
    else if (v_Image == 3)
    {
        texel = texture(u_Passion, v_UV);
    }
    else if (v_Image == 4)
    {
        texel = texture(u_Button, v_UV);
    }
    else if (v_UV.x >= 0.0)
    {
        texel.a = texture(u_Font, v_UV).r;
    }
    vec4 color = v_Color * texel;
    float alpha = color.a;
    vec3 base = u_Linearize ? toLinear(color.rgb) : color.rgb;
    vec3 emission = u_Linearize ? base * max(v_Emission, 0.0) : vec3(0.0);
    FragColor = vec4(base + emission, alpha);
    // Non-emissive opaque surfaces overwrite emission behind them, in painter order.
    // Preserve coverage for both outputs so transparent objects attenuate it correctly.
    EmissionColor = vec4(emission, alpha);
}