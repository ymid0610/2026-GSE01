#pragma once
#include <array>
#include <cmath>

// GLB의 쿼터니언을 그대로 보존한다. Y 회전 부호는 기존 게임의 heading 규약에 맞춘다.
namespace ModelTransform
{
    using Vec3 = std::array<float, 3>;
    using Quat = std::array<float, 4>;

    inline Vec3 Add(Vec3 a, const Vec3& b)
    {
        for (int i = 0; i < 3; ++i)
        {
            a[i] += b[i];
        }
        return a;
    }

    inline Quat Yaw(float angle)
    {
        return {0, -std::sin(angle * .5f), 0, std::cos(angle * .5f)};
    }

    inline Quat Multiply(const Quat& a, const Quat& b)
    {
        return {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
                a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
                a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    }

    inline Vec3 Rotate(const Quat& q, const Vec3& v)
    {
        const Vec3 t{2 * (q[1] * v[2] - q[2] * v[1]),
                     2 * (q[2] * v[0] - q[0] * v[2]),
                     2 * (q[0] * v[1] - q[1] * v[0])};
        return {v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1],
                v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2],
                v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0]};
    }
}
