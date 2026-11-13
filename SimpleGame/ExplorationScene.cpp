#include "stdafx.h"
#include "ExplorationScene.h"
#include "GameInput.h"
#include <cmath>
#include <algorithm>

ExplorationScene::ExplorationScene()
    : world(std::unique_ptr<ChunkGenerator>(new ProceduralChunkGenerator()))
{
    world.Update(player);
}

void ExplorationScene::UpdatePlayer(double dt)
{
    // 화면 방향 입력을 등각 투영의 월드 X/Y 방향으로 변환한다.
    const double x = double(keys['d'] || arrows[2]) - double(keys['a'] || arrows[0]);
    const double y = double(keys['s'] || arrows[3]) - double(keys['w'] || arrows[1]);
    // 이동 벡터를 정규화해 대각선 이동도 같은 속도를 유지한다.
    const double length = std::hypot(x + y, y - x);
    if (length > 0)
    {
        const double step = 6 * std::min(dt, .1) / length;
        player.x += (x + y) * step;
        player.y += (y - x) * step;
        heading = static_cast<float>(std::atan2(-(x + y), y - x));
    }
}

void ExplorationScene::Update(double dt)
{
    UpdatePlayer(dt);
    camera = player;
    world.Update(camera);
}

void ExplorationScene::Render(Renderer& renderer)
{
    // 월드에 후처리를 적용한 뒤 HUD를 그려 글자가 흐려지지 않게 한다.
    RenderWorld(renderer);
    RenderHud(renderer);
    renderer.End();
}

void ExplorationScene::RenderWorld(Renderer& renderer)
{
    renderer.Begin({.025f, .04f, .055f});
    models.Begin(camera, false);
    for (const auto& entry : world.Chunks())
    {
        RenderChunk(entry.second);
    }
    models.AddResident(0, player, .02f, heading);
    models.Draw();
}

void ExplorationScene::RenderChunk(const WorldChunk& chunk)
{
    const WorldPosition center{(static_cast<double>(chunk.x) + .5) * WorldChunk::Size,
                               (static_cast<double>(chunk.y) + .5) * WorldChunk::Size};
    // 중심이 원점인 Blender 지면을 청크 크기로 늘려 경계 없이 이어 붙인다.
    models.Add(BlenderModels::Terrain, center, 0, WorldChunk::Size, 1, WorldChunk::Size);
    for (const auto& prop : chunk.props)
    {
        // 큰 모델이 화면 밖에서 걸쳐 보이는 경우를 고려해 여유를 두고 제외한다.
        const double dx = prop.position.x - camera.x, dy = prop.position.y - camera.y;
        const double screenX = 530 + (dx - dy) * 32;
        const double screenY = 390 + (dx + dy) * 18.475;
        if (screenX < -180 || screenX > 1460 || screenY < -180 || screenY > 1000)
        {
            continue;
        }
        const auto scenery = prop.kind == PropKind::Tree   ? BlenderModels::Scenery::Canopy
                             : prop.kind == PropKind::Rock ? BlenderModels::Scenery::Boulder
                                                           : BlenderModels::Scenery::Grass;
        models.Add(BlenderModels::Environment(BlenderModels::Region::Verda, scenery),
                   prop.position,
                   0,
                   prop.scale,
                   prop.scale,
                   prop.scale,
                   {},
                   prop.angle);
    }
}

void ExplorationScene::RenderHud(Renderer& renderer)
{
    renderer.BeginOverlay();
    renderer.Rect(20, 20, 750, 125, {.015f, .025f, .04f, .92f});
    renderer.Text(38, 30, L"OPENGL / 2.5D SANDBOX", 25, {.7f, .95f, .86f});
    renderer.Text(38, 70, L"WASD / Arrows: move   F2: post FX   F5: bloom   Esc: exit", 16, {});
    renderer.Text(38,
                  102,
                  L"Position: " + std::to_wstring(static_cast<long long>(player.x)) + L", " +
                      std::to_wstring(static_cast<long long>(player.y)) + L"   Chunks: " +
                      std::to_wstring(world.Chunks().size()),
                  16,
                  {.65f, .72f, .8f});
    if (!models.Ready())
    {
        renderer.Text(38,
                      170,
                      L"Blender models unavailable. Check Assets/Models/BlenderRuntime.",
                      20,
                      {1, .4f, .3f});
    }
}

void ExplorationScene::Key(unsigned char key, bool down)
{
    keys[key] = down;
}

void ExplorationScene::Arrow(int key, bool down)
{
    if (key >= GameKey::Left && key <= GameKey::Down)
    {
        arrows[key - GameKey::Left] = down;
    }
}

void ExplorationScene::ResetInput()
{
    keys.fill(false);
    arrows.fill(false);
}

void ExplorationScene::ReleaseGraphics()
{
    models.Release();
}
