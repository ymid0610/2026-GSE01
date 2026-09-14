#version 330 core
in vec2 v_UV;
uniform sampler2D u_Source;
uniform vec2 u_Direction;
layout(location = 0) out vec4 FragColor;

void main()
{
    const float weights[5] = float[](0.227027, 0.194595, 0.121622, 0.054054, 0.016216);
    vec3 sum = texture(u_Source, v_UV).rgb * weights[0];
    for (int i = 1; i < 5; ++i)
    {
        sum += texture(u_Source, v_UV + u_Direction * float(i)).rgb * weights[i];
        sum += texture(u_Source, v_UV - u_Direction * float(i)).rgb * weights[i];
    }
    FragColor = vec4(sum, 1.0);
}