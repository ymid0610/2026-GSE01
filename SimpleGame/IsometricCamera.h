#pragma once
#include "WorldTypes.h"

// CPU의 화면 밖 판정과 GPU의 모델 투영이 같은 기준을 사용하도록 관리한다.
class IsometricCamera
{
public:
    static constexpr float CanvasWidth = 1280;
    static constexpr float CanvasHeight = 800;
    static constexpr float HorizontalScale = 32;
    static constexpr float DepthScale = 18.475f;
    static constexpr float HeightScale = 36.95f;

    struct ScreenPoint
    {
        double x, y;
    };

    void Follow(WorldPosition position)
    {
        target = position;
    }

    WorldPosition Position() const
    {
        return target;
    }

    ScreenPoint ScreenOrigin() const
    {
        // 캐릭터 높이 1.8의 절반을 주시해 발바닥 대신 몸통을 화면 중앙에 둔다.
        return {CanvasWidth * .5, CanvasHeight * .5 + FocusHeight * HeightScale};
    }

    ScreenPoint Project(WorldPosition position, double height = 0) const
    {
        const double x = position.x - target.x, y = position.y - target.y;
        const auto origin = ScreenOrigin();
        return {origin.x + (x - y) * HorizontalScale,
                origin.y + (x + y) * DepthScale - height * HeightScale};
    }

    WorldPosition GroundAt(double x, double y) const
    {
        const auto origin = ScreenOrigin();
        const double difference = (x - origin.x) / HorizontalScale;
        const double sum = (y - origin.y) / DepthScale;
        return {target.x + (sum + difference) * .5, target.y + (sum - difference) * .5};
    }

    static constexpr double FocusHeight = .9;

private:
    WorldPosition target;
};
