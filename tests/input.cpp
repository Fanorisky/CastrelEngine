#include "input.hpp"
#include <iostream>
#include <stdexcept>

void check(bool result, const char* message) {
    if (!result) throw std::runtime_error(std::string(message) + ": " + SDL_GetError());
}

int main() {
    using Edge = rook::Input::Edge;
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    check(!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER), "SDL init");
    auto* window = SDL_CreateWindow("input", 0, 0, 100, 100, 0);
    check(window, "window");
    int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                          SDL_CONTROLLER_BUTTON_MAX, 0);
    check(index >= 0, "attach controller");
    auto* pad = SDL_JoystickOpen(index);
    check(pad, "joystick");
    {
        rook::Input input({});
        input.start();
        bool live = true;
        input.poll(window, 100, 100, 0, live);
        check(input.count() == 1, "duplicate device");
        check(!SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_A, 1), "press");
        check(!SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTX, -32768), "axis");
        input.poll(window, 100, 100, 1, live);
        check(input.button(0, "a", Edge::Press) && input.button(0, "a", Edge::Held), "edge");
        check(input.axis(0, "leftx") == -1, "minimum axis");
        input.poll(window, 100, 100, 2, live);
        check(!input.button(0, "a", Edge::Press) && input.button(0, "a", Edge::Held), "hold");
        check(!SDL_JoystickDetachVirtual(index), "detach");
        input.poll(window, 100, 100, 3, live);
        check(!input.count() && input.button(0, "a", Edge::Release), "release on disconnect");
    }
    SDL_JoystickClose(pad);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
