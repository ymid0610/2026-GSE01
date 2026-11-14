#pragma once
#include <algorithm>

// GLFW 포인터는 창 좌표, 렌더링은 프레임버퍼 좌표다. DPI와 레터박스 여백을 함께 보정한다.
namespace CanvasCoordinates
{
    inline bool FromWindow(double x,
                           double y,
                           int windowWidth,
                           int windowHeight,
                           int framebufferWidth,
                           int framebufferHeight,
                           double& canvasX,
                           double& canvasY)
    {
        if (windowWidth <= 0 || windowHeight <= 0 || framebufferWidth <= 0 ||
            framebufferHeight <= 0)
        {
            return false;
        }
        const float scale = std::min(framebufferWidth / 1280.f, framebufferHeight / 800.f);
        const int width = std::max(1, static_cast<int>(1280 * scale));
        const int height = std::max(1, static_cast<int>(800 * scale));
        const int left = (framebufferWidth - width) / 2;
        const int top = framebufferHeight - (framebufferHeight - height) / 2 - height;
        const double px = x * framebufferWidth / windowWidth - left;
        const double py = y * framebufferHeight / windowHeight - top;
        if (px < 0 || py < 0 || px >= width || py >= height)
        {
            return false;
        }
        canvasX = px * 1280 / width;
        canvasY = py * 800 / height;
        return true;
    }
}
