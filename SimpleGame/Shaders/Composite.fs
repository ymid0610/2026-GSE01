#version 330 core
in vec2 v_UV;
uniform sampler2D u_Scene;
uniform sampler2D u_Bloom;
uniform sampler2D u_WideBloom;
uniform sampler2D u_SoftScene;
uniform bool u_Enabled;
uniform bool u_Compact;
uniform float u_Exposure;
uniform float u_BloomStrength;
uniform float u_Vignette;
uniform float u_EdgeBlur;
layout(location = 0) out vec4 FragColor;

vec3 toSRGB(vec3 x)
{
    x = max(x, vec3(0.0));
    return mix(12.92 * x, 1.055 * pow(x, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), x));
}

vec3 toneMap(vec3 x)
{
    // Filmic shoulder compresses emissive HDR highlights for a standard display.
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main()
{
    vec3 color = texture(u_Scene, v_UV).rgb;
    if (u_Enabled)
    {
        vec2 distanceToCenter = abs(v_UV - 0.5) * 2.0;
        float periphery = smoothstep(0.58, 1.0, max(distanceToCenter.x, distanceToCenter.y));
        if (u_EdgeBlur > 0.0)
        {
            vec3 soft = color;
            if (u_Compact && periphery > 0.0)
            {
                // Fuse a 3x3 peripheral filter into the final pass. Avoid two half-res draws.
                vec2 stepUV = vec2(3.5 / 1280.0, 3.5 / 800.0);
                soft = vec3(0.0);
                for (int y = -1; y <= 1; ++y)
                {
                    for (int x = -1; x <= 1; ++x)
                    {
                        float weight = (x == 0 ? 2.0 : 1.0) * (y == 0 ? 2.0 : 1.0);
                        soft += texture(u_Scene, v_UV + vec2(x, y) * stepUV).rgb * weight;
                    }
                }
                soft /= 16.0;
            }
            else if (!u_Compact)
            {
                soft = texture(u_SoftScene, v_UV).rgb;
            }
            color = mix(color, soft, periphery * u_EdgeBlur);
        }
        if (u_BloomStrength > 0.0)
        {
            color += (texture(u_Bloom, v_UV).rgb * 0.65 + texture(u_WideBloom, v_UV).rgb * 0.35) *
                     u_BloomStrength;
        }
        color = toneMap(color * u_Exposure * vec3(0.97, 1.0, 1.035));
        float radial = dot(distanceToCenter, distanceToCenter) * 0.5;
        color *= 1.0 - u_Vignette * smoothstep(0.16, 1.0, radial);
    }
    FragColor = vec4(toSRGB(clamp(color, 0.0, 1.0)), 1.0);
}