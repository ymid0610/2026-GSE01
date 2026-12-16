#pragma once
#include "AnimationData.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

enum class CharacterAction
{
    None = -1,
    Roll,
    Fall,
    Fire,
    Vault,
    Mine,
    Walk,
    Count
};

namespace CharacterAnimation
{
    inline constexpr int ClipCount = static_cast<int>(CharacterAction::Count);
    static_assert(AnimationData::Durations.size() == ClipCount);
    // 5m/s 현장 이동에서도 빠르게 떨리지 않도록 두 걸음의 재생 주기를 월드 거리로 정한다.
    inline constexpr double WalkCycleDistance = 2.8;
    // Blender 넘기 클립에서 손으로 벽을 짚고 다리가 턱 위로 올라가는 프레임이다.
    inline constexpr double VaultContactTime = 12.0 / 30;

    inline double Duration(CharacterAction action)
    {
        return action == CharacterAction::None ? 0
                                               : AnimationData::Durations[static_cast<int>(action)];
    }

    template <std::size_t N> double Curve(const std::array<double, N>& values, double time)
    {
        const double f = std::clamp(time * 30, 0.0, double(N - 1));
        const auto a = static_cast<std::size_t>(f), b = std::min(a + 1, N - 1);
        return values[a] + (values[b] - values[a]) * (f - a);
    }

    inline double RootMotion(CharacterAction action, double time)
    {
        return action == CharacterAction::Roll    ? Curve(AnimationData::Root0, time)
               : action == CharacterAction::Vault ? Curve(AnimationData::Root3, time)
                                                  : 0;
    }

    using Matrix = std::array<float, 16>;
    using Pose = std::array<Matrix, 21>;

    struct Weight
    {
        std::uint16_t a = 0, b = 0;
        float amount = 1;
    };

    class Library
    {
    public:
        bool Load(const std::filesystem::path& path)
        {
            ready = false;
            std::ifstream file(path, std::ios::binary);
            char magic[4];
            std::array<std::uint32_t, 4> header{};
            file.read(magic, 4);
            file.read(reinterpret_cast<char*>(header.data()), sizeof(header));
            if (!file || std::string(magic, 4) != "LOA1" ||
                header != std::array<std::uint32_t, 4>{1, ClipCount, 21, 64})
            {
                return false;
            }
            for (auto& clip : clips)
            {
                std::uint32_t frames = 0, loop = 0;
                file.read(reinterpret_cast<char*>(&frames), 4);
                file.read(reinterpret_cast<char*>(&clip.duration), 4);
                file.read(reinterpret_cast<char*>(&loop), 4);
                if (!file || frames < 2 || frames > 2000 || !std::isfinite(clip.duration) ||
                    clip.duration <= 0)
                {
                    return false;
                }
                clip.frames.resize(frames);
                clip.loop = loop != 0;
                file.read(reinterpret_cast<char*>(clip.frames.data()), frames * sizeof(Pose));
                for (const auto& pose : clip.frames)
                {
                    for (const auto& matrix : pose)
                    {
                        for (float n : matrix)
                        {
                            if (!std::isfinite(n))
                            {
                                return false;
                            }
                        }
                    }
                }
            }
            for (auto& part : weights)
            {
                std::uint32_t count = 0;
                file.read(reinterpret_cast<char*>(&count), 4);
                if (!file || count > 100000)
                {
                    return false;
                }
                part.resize(count);
                file.read(reinterpret_cast<char*>(part.data()), count * sizeof(Weight));
                for (const auto& w : part)
                {
                    if (w.a >= 21 || w.b >= 21 || !std::isfinite(w.amount) || w.amount < 0 ||
                        w.amount > 1)
                    {
                        return false;
                    }
                }
            }
            file.read(reinterpret_cast<char*>(socketRest.data()), sizeof(socketRest));
            ready = bool(file);
            return ready;
        }

        bool Ready() const
        {
            return ready;
        }

        Pose Sample(CharacterAction action, double time) const
        {
            Pose pose{};
            if (!ready || action == CharacterAction::None)
            {
                return pose;
            }
            const auto& c = clips[static_cast<int>(action)];
            const double t = c.loop ? std::fmod(std::max(0.0, time), double(c.duration))
                                    : std::clamp(time, 0.0, double(c.duration));
            const double frame = t / c.duration * (c.frames.size() - 1);
            const auto a = static_cast<std::size_t>(frame),
                       b = std::min(a + 1, c.frames.size() - 1);
            for (int j = 0; j < 21; ++j)
            {
                for (int k = 0; k < 16; ++k)
                {
                    pose[j][k] = static_cast<float>(
                        c.frames[a][j][k] + (c.frames[b][j][k] - c.frames[a][j][k]) * (frame - a));
                }
            }
            return pose;
        }

        std::array<std::vector<Weight>, 64> weights;
        std::array<std::array<float, 3>, 2> socketRest{};

    private:
        struct Clip
        {
            float duration = 0;
            bool loop = false;
            std::vector<Pose> frames;
        };

        std::array<Clip, ClipCount> clips;
        bool ready = false;
    };
}
