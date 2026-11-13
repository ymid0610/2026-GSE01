#pragma once
#include "GameInput.h"
#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>
#include <array>

namespace GlfwInput
{
    struct Event
    {
        unsigned char character = 0;
        int special = 0;
        bool down = false;
        bool valid = false;
    };

    inline int Special(int key)
    {
        if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F12)
        {
            return GameKey::F1 + key - GLFW_KEY_F1;
        }
        switch (key)
        {
            case GLFW_KEY_LEFT:
                return GameKey::Left;
            case GLFW_KEY_UP:
                return GameKey::Up;
            case GLFW_KEY_RIGHT:
                return GameKey::Right;
            case GLFW_KEY_DOWN:
                return GameKey::Down;
            default:
                return 0;
        }
    }

    inline unsigned char Character(int key, int mods)
    {
        if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z)
        {
            return static_cast<unsigned char>('a' + key - GLFW_KEY_A);
        }
        if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
        {
            return static_cast<unsigned char>('0' + key - GLFW_KEY_0);
        }
        switch (key)
        {
            case GLFW_KEY_SPACE:
                return ' ';
            case GLFW_KEY_ESCAPE:
                return 27;
            case GLFW_KEY_TAB:
                return 9;
            case GLFW_KEY_ENTER:
            case GLFW_KEY_KP_ENTER:
                return 13;
            case GLFW_KEY_BACKSPACE:
                return 8;
            case GLFW_KEY_EQUAL:
                return mods & GLFW_MOD_SHIFT ? '+' : '=';
            case GLFW_KEY_MINUS:
            case GLFW_KEY_KP_SUBTRACT:
                return '-';
            case GLFW_KEY_KP_ADD:
                return '+';
            case GLFW_KEY_LEFT_BRACKET:
                return '[';
            case GLFW_KEY_RIGHT_BRACKET:
                return ']';
            default:
                return 0;
        }
    }

    // GLFW의 물리 키를 게임 입력으로 변환하고 눌림/해제 상태를 추적한다.
    class State
    {
    public:
        Event Translate(int key, int action, int mods)
        {
            if (key < 0 || key > GLFW_KEY_LAST || action == GLFW_REPEAT)
            {
                return {};
            }
            if (action != GLFW_PRESS && action != GLFW_RELEASE)
            {
                return {};
            }
            if (action == GLFW_RELEASE)
            {
                Event released = held[key];
                held[key] = {};
                released.down = false;
                return released;
            }
            if (held[key].valid)
            {
                return {};
            }
            Event pressed;
            pressed.special = Special(key);
            pressed.character = Character(key, mods);
            pressed.down = true;
            pressed.valid = pressed.special != 0 || pressed.character != 0;
            held[key] = pressed;
            return pressed;
        }

        void Reset()
        {
            held.fill({});
        }

    private:
        // Shift를 먼저 떼어도 누를 때의 문자로 해제 이벤트를 보내기 위해 저장한다.
        std::array<Event, GLFW_KEY_LAST + 1> held = {};
    };
}