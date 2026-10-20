#include "stdafx.h"
#include "LevelOne.h"
#include "RenderProfiler.h"
#include "Dependencies/freeglut.h"
#include <algorithm>
using namespace LevelVisuals;

void LevelOne::Notify(const std::wstring& text)
{
    message = text;
    messageTime = 5.f;
}

void LevelOne::ResetInput()
{
    keys.fill(false);
    arrows.fill(false);
}

void LevelOne::Key(unsigned char key, bool down)
{
    if (key >= 'A' && key <= 'Z')
    {
        key = static_cast<unsigned char>(key - 'A' + 'a');
    }
    const bool pressed = down && !keys[key];
    keys[key] = down;
    if (!pressed || !initialized)
    {
        return;
    }
    if (key == 'n')
    {
        if (resetConfirm > 0)
        {
            Generate(NewSeed());
        }
        else
        {
            resetConfirm = 4;
            Notify(L"현재 진행을 버리고 다시 시작하려면 4초 안에 N을 한 번 더 누르세요.");
        }
        return;
    }
    if (dead)
    {
        if (key == 13)
        {
            Restore();
        }
        return;
    }
    if (key == 'i')
    {
        showInventory = !showInventory;
        showHelp = false;
        ResetInput();
        return;
    }
    if (key == '\t')
    {
        showHud = !showHud;
    }
    if (showInventory || showHelp)
    {
        return;
    }
    switch (key)
    {
        case ' ':
            autoFire = !autoFire;
            break;
        case 'e':
            Interact();
            break;
        case '1':
            Consume(Material::Medkit);
            break;
        case '2':
            Consume(Material::Food);
            break;
        case '3':
            Consume(Material::Oxygen);
            break;
    }
}

void LevelOne::Arrow(int key, bool down)
{
    if (key == GLUT_KEY_F1 && down)
    {
        showHelp = !showHelp;
        showInventory = false;
        ResetInput();
    }
    if (key >= GLUT_KEY_LEFT && key <= GLUT_KEY_DOWN)
    {
        arrows[key - GLUT_KEY_LEFT] = down;
    }
}

void LevelOne::Update(double deltaTime)
{
    if (!initialized)
    {
        Generate(NewSeed());
    }
    const float dt = (std::min)(.1f, static_cast<float>(deltaTime));
    resetConfirm = (std::max)(0.f, resetConfirm - dt);
    messageTime = (std::max)(0.f, messageTime - dt);
    if (dead || showInventory || showHelp)
    {
        return;
    }
    time += dt;
    harvestTimer -= dt;
    survivalWarning -= dt;
    navigationTimer -= dt;
    const float horizontal =
        static_cast<float>(keys['d'] || arrows[2]) - static_cast<float>(keys['a'] || arrows[0]);
    const float vertical =
        static_cast<float>(keys['s'] || arrows[3]) - static_cast<float>(keys['w'] || arrows[1]);
    const Position direction = Normalize({horizontal + vertical, vertical - horizontal});
    playerActor->moving = horizontal != 0 || vertical != 0;
    if (playerActor->moving)
    {
        const float speed = keys['r'] && playerActor->oxygen > 5 ? LevelBalance::SprintSpeed
                                                                 : LevelBalance::MoveSpeed;
        Move(*playerActor,
             {direction.x * speed * dt, direction.y * speed * dt},
             LevelBalance::PlayerRadius);
        playerActor->facing = direction;
    }
    {
        RenderProfiler::Scope cpu(RenderProfiler::Cpu::SceneUpdate);
        scene.Update(dt);
    }
    camera.x += (playerActor->WorldPosition().x - camera.x) * (std::min)(1.f, dt * 7.f);
    camera.y += (playerActor->WorldPosition().y - camera.y) * (std::min)(1.f, dt * 7.f);
    if (navigationTimer <= 0)
    {
        RebuildNavigation();
        navigationTimer = .25f;
    }
    if (keys['q'])
    {
        Harvest();
    }

    UpdateEnemies(dt);
    if (dead)
    {
        scene.FlushDestroyed();
        return;
    }
    Fire();
    UpdateProjectiles(dt);
    if (dead)
    {
        scene.FlushDestroyed();
        return;
    }
    UpdateSurvival(dt);
    scene.FlushDestroyed();
}

void LevelOne::Render(Renderer& renderer)
{
    if (!initialized)
    {
        Generate(NewSeed());
    }
    ActorRenderContext context{renderer, camera, playerActor->WorldPosition(), time};
    renderer.Begin({.025f, .04f, .065f});
    {
        RenderProfiler::Scope cpu(RenderProfiler::Cpu::SceneRender);
        scene.Render(context, false);
    }
    renderer.BeginOverlay();
    {
        RenderProfiler::Scope cpu(RenderProfiler::Cpu::SceneRender);
        scene.Render(context, true);
    }
    renderer.End();
}
