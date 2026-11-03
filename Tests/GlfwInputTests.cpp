#include "../SimpleGame/GlfwInput.h"
#include <iostream>
#include <stdexcept>

void Check(bool value, const char* message)
{
    if (!value)
    {
        throw std::runtime_error(message);
    }
}

int main()
{
    using namespace GlfwInput;
    Check(Special(GLFW_KEY_LEFT) == GameKey::Left && Special(GLFW_KEY_UP) == GameKey::Up &&
              Special(GLFW_KEY_RIGHT) == GameKey::Right && Special(GLFW_KEY_DOWN) == GameKey::Down,
          "non-contiguous GLFW arrow mapping");
    for (int i = 0; i < 12; ++i)
    {
        Check(Special(GLFW_KEY_F1 + i) == GameKey::F1 + i, "function-key mapping");
    }
    State input;
    auto e = input.Translate(GLFW_KEY_W, GLFW_PRESS, GLFW_MOD_SHIFT);
    Check(e.valid && e.down && e.character == 'w', "physical WASD independent of shift");
    Check(!input.Translate(GLFW_KEY_W, GLFW_REPEAT, 0).valid, "ignore OS key repeat");
    e = input.Translate(GLFW_KEY_W, GLFW_RELEASE, 0);
    Check(e.valid && !e.down && e.character == 'w', "release movement key");
    Check(!input.Translate(GLFW_KEY_W, GLFW_RELEASE, 0).valid, "ignore duplicate release");
    e = input.Translate(GLFW_KEY_EQUAL, GLFW_PRESS, GLFW_MOD_SHIFT);
    Check(e.character == '+', "shift equals plus");
    e = input.Translate(GLFW_KEY_EQUAL, GLFW_RELEASE, 0);
    Check(e.character == '+' && !e.down, "release exact character after shift release");
    Check(input.Translate(GLFW_KEY_KP_ADD, GLFW_PRESS, 0).character == '+', "keypad plus");
    Check(input.Translate(GLFW_KEY_KP_SUBTRACT, GLFW_PRESS, 0).character == '-', "keypad minus");
    e = input.Translate(GLFW_KEY_LEFT, GLFW_PRESS, 0);
    Check(e.valid && e.special == GameKey::Left && e.down, "arrow press");
    input.Reset();
    Check(!input.Translate(GLFW_KEY_LEFT, GLFW_RELEASE, 0).valid, "focus loss clears latch");
    Check(input.Translate(GLFW_KEY_LEFT, GLFW_PRESS, 0).valid, "press after focus reset");
    Check(!input.Translate(GLFW_KEY_UNKNOWN, GLFW_PRESS, 0).valid, "unknown key");
    Check(!input.Translate(GLFW_KEY_LAST + 1, GLFW_PRESS, 0).valid, "out-of-bounds key");
    Check(Character(GLFW_KEY_ESCAPE, 0) == 27 && Character(GLFW_KEY_TAB, 0) == 9, "escape and tab");
    Check(Character(GLFW_KEY_LEFT_BRACKET, 0) == '[' && Character(GLFW_KEY_RIGHT_BRACKET, 0) == ']',
          "exposure keys");
    std::cout << "PASS: GLFW physical keys, all arrows/functions, shift release, keypad, repeat, "
                 "focus reset\n";
}