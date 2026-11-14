#include "../SimpleGame/IsometricCamera.h"
#include "../SimpleGame/CanvasCoordinates.h"
#include "../SimpleGame/CharacterFacing.h"
#include "../SimpleGame/ModelTransform.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

void Check(bool condition, const char* message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

int main()
{
    double x = 0, y = 0;
    Check(CanvasCoordinates::FromWindow(640, 400, 1280, 800, 2560, 1600, x, y) &&
              std::abs(x - 640) < .001 && std::abs(y - 400) < .001, "DPI scaled pointer mapping");
    Check(!CanvasCoordinates::FromWindow(0, 0, 1600, 800, 1600, 800, x, y), "horizontal letterbox is not clickable");
    Check(CanvasCoordinates::FromWindow(800, 400, 1600, 800, 1600, 800, x, y) &&
              std::abs(x - 640) < .001 && std::abs(y - 400) < .001, "wide window maps center correctly");
    Check(!CanvasCoordinates::FromWindow(0, 0, 1280, 1001, 1280, 1001, x, y), "vertical letterbox is not clickable");
    Check(!CanvasCoordinates::FromWindow(0, 0, 0, 0, 0, 0, x, y), "minimized window cannot pick objects");
    Check(CanvasCoordinates::FromWindow(640, 501, 1280, 1001, 1280, 1001, x, y) &&
              std::abs(x - 640) < .001 && std::abs(y - 400) < .001, "odd letterbox uses OpenGL top offset");
    const auto downed=ModelTransform::Rotate({-.70710678f,0,0,.70710678f},{0,1,0});
    Check(std::abs(downed[1])<.0001 && std::abs(downed[2]+1)<.0001,"Blender downed root pose uses full quaternion");
    IsometricCamera camera;
    const WorldPosition targets[] = {{0, 0}, {-17, 28}, {1000000000, -1000000000}};
    for (const auto target : targets)
    {
        camera.Follow(target);
        const auto center = camera.Project(target, IsometricCamera::FocusHeight);
        Check(std::abs(center.x - 640) < .0001 && std::abs(center.y - 400) < .0001,
              "player torso stays at canvas center at any world position");
    }
    // 화면 기준 8방향 입력을 실제 GLB 정면(+Z)과 GLSL 회전행렬에 대입해 검증한다.
    for (int screenY = -1; screenY <= 1; ++screenY)
    {
        for (int screenX = -1; screenX <= 1; ++screenX)
        {
            if (screenX == 0 && screenY == 0)
            {
                continue;
            }
            const WorldPosition direction{double(screenX + screenY), double(screenY - screenX)};
            const float angle = CharacterFacing::Yaw(direction);
            const double length = std::hypot(direction.x, direction.y);
            const auto rotated=ModelTransform::Rotate(ModelTransform::Yaw(angle),{0,0,1});
            const WorldPosition face{rotated[0],rotated[2]};
            Check(std::abs(face.x - direction.x / length) < .0001 &&
                      std::abs(face.y - direction.y / length) < .0001,
                  "model face matches movement direction");
            camera.Follow({0, 0});
            const auto origin = camera.Project({0, 0});
            const auto forward = camera.Project(face);
            Check((screenX == 0 ? std::abs(forward.x - origin.x) < .0001
                                : (forward.x - origin.x) * screenX > 0) &&
                      (screenY == 0 ? std::abs(forward.y - origin.y) < .0001
                                    : (forward.y - origin.y) * screenY > 0),
                  "projected model face matches screen input direction");
        }
    }
    std::cout << "PASS: centered player, large coordinates, all eight model-facing directions\n";
}
