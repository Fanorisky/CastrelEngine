#include "input.hpp"
#include "rook/compiler.hpp"
#include <algorithm>
#include <iostream>
#include <limits>
#include <map>
#include <stdexcept>

void check(bool result, const char* message) {
    if (!result) throw std::runtime_error(std::string(message) + ": " + SDL_GetError());
}

// An input method corrects "teh" with keys and text in one step.
void testCorrection(SDL_Window* window) {
    rook::Input input({});
    bool live = true;
    SDL_PumpEvents();
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    for (int i = 0; i < 2; ++i)
        for (const bool down : {true, false}) {
            SDL_Event e{};
            e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
            e.key.key = SDLK_BACKSPACE;
            e.key.scancode = SDL_SCANCODE_BACKSPACE;
            e.key.down = down;
            check(SDL_PushEvent(&e), "push a key");
        }
    SDL_Event e{};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = "he";
    check(SDL_PushEvent(&e), "push a text");
    input.poll(window, 100, 100, 0, live);
    check(input.edits == "\r\rhe" && input.text == "he", "deletes twice before it types");
    input.poll(window, 100, 100, 1, live);
    check(input.edits.empty(), "and only once");
    check(SDL_PushEvent(&e), "push a text");
    SDL_Event enter{};
    enter.type = SDL_EVENT_KEY_DOWN;
    enter.key.key = SDLK_RETURN;
    enter.key.scancode = SDL_SCANCODE_RETURN;
    enter.key.down = true;
    check(SDL_PushEvent(&enter), "push Enter");
    enter.type = SDL_EVENT_KEY_UP;
    enter.key.down = false;
    check(SDL_PushEvent(&enter), "release Enter");
    e.text.text = "y";
    check(SDL_PushEvent(&e), "push another text");
    input.poll(window, 100, 100, 2, live);
    check(input.typed(true) == "he\ny" && input.typed(false) == "hey" && input.text == "hey",
          "Enter keeps its place");
}

void testRelativeMouseAccumulation(SDL_Window* window) {
    rook::Input input({});
    bool live = true;
    uint64_t tick = 0;

    auto stepRelative = [&](float rx, float ry, bool preserve = false) {
        input.poll(nullptr, 100, 100, tick++, live, preserve);
        input.updateMouse(50, 50, true, rx, ry);
    };

    // Subpixel deltas < 1.0 accumulate accurately across polls in both directions.
    for (int i = 0; i < 3; ++i) {
        stepRelative(0.25f, -0.25f);
        check(input.dx == 0 && input.dy == 0, "subpixel delta before threshold");
    }
    stepRelative(0.25f, -0.25f);
    check(input.dx == 1 && input.dy == -1, "subpixel delta crosses 1.0");

    // Non-binary fractional increments preserve residual across emitted integer steps.
    stepRelative(0.4f, -0.6f);
    check(input.dx == 0 && input.dy == 0, "fractional step 1");
    stepRelative(0.4f, -0.6f);
    check(input.dx == 0 && input.dy == -1, "fractional step 2");
    stepRelative(0.4f, -0.6f);
    check(input.dx == 1 && input.dy == 0, "fractional step 3");
    stepRelative(0.8f, -0.2f);
    check(input.dx == 1 && input.dy == -1, "fractional step 4");

    // Direction reversals cancel pending fractional residuals before crossing zero.
    stepRelative(0.6f, 0.0f);
    check(input.dx == 0, "reverse step 1");
    stepRelative(-0.4f, 0.0f);
    check(input.dx == 0, "reverse step 2");
    stepRelative(-0.6f, 0.0f);
    check(input.dx == 0, "reverse step 3");
    stepRelative(-0.6f, 0.0f);
    check(input.dx == -1, "reverse step 4");

    // preserve=true accumulates integer deltas while retaining fractional residuals.
    stepRelative(0.6f, -0.6f, false);
    check(input.dx == 0 && input.dy == 0, "preserve step 1");
    stepRelative(0.6f, -0.6f, true);
    check(input.dx == 1 && input.dy == -1, "preserve step 2");
    stepRelative(0.9f, -0.9f, true);
    check(input.dx == 2 && input.dy == -2, "preserve step 3");
    stepRelative(0.9f, -0.9f, false);
    check(input.dx == 1 && input.dy == -1, "preserve step 4");

    // Leaving relative mode resets fractional residuals.
    stepRelative(0.75f, -0.75f);
    check(input.dx == 0 && input.dy == 0, "before leaving relative");
    input.poll(nullptr, 100, 100, tick++, live);
    input.updateMouse(50, 50, false);
    stepRelative(0.5f, -0.5f);
    check(input.dx == 0 && input.dy == 0, "residual cleared on leaving relative mode");
    stepRelative(0.5f, -0.5f);
    check(input.dx == 1 && input.dy == -1, "accumulates cleanly after re-entering relative mode");

    // Pausing drops fractional residuals and ignores relative deltas while paused.
    stepRelative(0.75f, -0.75f);
    check(input.dx == 0 && input.dy == 0, "before pause");
    input.paused = true;
    stepRelative(0.75f, -0.75f);
    check(input.dx == 0 && input.dy == 0, "ignored while paused");
    input.paused = false;
    stepRelative(0.5f, -0.5f);
    check(input.dx == 0 && input.dy == 0, "residual cleared on pause");
    stepRelative(0.5f, -0.5f);
    check(input.dx == 1 && input.dy == -1, "accumulates cleanly after unpause");

    // Window focus loss/gain events also reset residuals through SDL event polling.
    if (SDL_SetWindowRelativeMouseMode(window, true)) {
        stepRelative(0.75f, -0.75f);
        SDL_Event lost{};
        lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
        check(SDL_PushEvent(&lost), "push focus lost");
        input.poll(window, 100, 100, tick++, live);
        check(input.paused, "paused on focus lost");
        SDL_Event gained{};
        gained.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
        check(SDL_PushEvent(&gained), "push focus gained");
        input.poll(window, 100, 100, tick++, live);
        check(!input.paused, "resumed on focus gained");
        stepRelative(0.5f, -0.5f);
        check(input.dx == 0 && input.dy == 0, "residual cleared across focus loss");
        stepRelative(0.5f, -0.5f);
        check(input.dx == 1 && input.dy == -1, "accumulates cleanly after focus gained");

        stepRelative(0.75f, -0.75f);
        SDL_Event bg{};
        bg.type = SDL_EVENT_WILL_ENTER_BACKGROUND;
        check(SDL_PushEvent(&bg), "push background");
        input.poll(window, 100, 100, tick++, live);
        check(input.paused, "paused on enter background");
        SDL_Event fg{};
        fg.type = SDL_EVENT_DID_ENTER_FOREGROUND;
        check(SDL_PushEvent(&fg), "push foreground");
        input.poll(window, 100, 100, tick++, live);
        check(!input.paused, "resumed on enter foreground");
        stepRelative(0.5f, -0.5f);
        check(input.dx == 0 && input.dy == 0, "residual cleared across background");
        stepRelative(0.5f, -0.5f);
        check(input.dx == 1 && input.dy == -1, "accumulates cleanly after foreground");
        SDL_SetWindowRelativeMouseMode(window, false);
    }

    // Explicit resetRelative() clears residuals, and non-finite inputs do not poison state.
    stepRelative(0.75f, -0.75f);
    input.resetRelative();
    stepRelative(0.5f, -0.5f);
    check(input.dx == 0 && input.dy == 0, "resetRelative cleared residual");
    stepRelative(std::numeric_limits<float>::quiet_NaN(),
                 std::numeric_limits<float>::infinity());
    check(input.dx == 0 && input.dy == 0, "non-finite delta ignored");
    stepRelative(0.5f, -0.5f);
    check(input.dx == 1 && input.dy == -1, "residual intact after non-finite delta");
}

void testWheel(SDL_Window* window) {
    rook::Input input({});
    input.start();
    bool live = true;
    uint64_t tick = 0;
    auto turn = [&](float x, float y, SDL_MouseWheelDirection direction = SDL_MOUSEWHEEL_NORMAL) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.windowID = SDL_GetWindowID(window);
        e.wheel.x = x;
        e.wheel.y = y;
        e.wheel.direction = direction;
        check(SDL_PushEvent(&e), "wheel event");
    };
    auto poll = [&] { input.poll(window, 100, 100, tick++, live); };
    turn(0, 1);
    turn(0, 2);
    poll();
    check(input.wheelY == 3, "whole steps");
    for (int i = 0; i < 3; ++i) {
        turn(-0.25f, 0.25f);
        poll();
        check(input.wheelX == 0 && input.wheelY == 0, "small steps wait");
    }
    turn(-0.25f, 0.25f);
    poll();
    check(input.wheelX == -1 && input.wheelY == 1, "small steps add up");
    turn(0, 0.75f);
    turn(0, -0.5f);
    turn(0, 0.5f, SDL_MOUSEWHEEL_FLIPPED);
    poll();
    check(input.wheelY == -1, "a turn back starts afresh");
}

void testKeys(SDL_Window* window) {
    rook::Input input({});
    input.start();
    bool live = true;
    uint64_t tick = 0;
    auto press = [](SDL_Keycode key, SDL_Scancode place, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.key = key;
        e.key.scancode = place;
        e.key.down = down;
        check(SDL_PushEvent(&e), "push key");
    };
    auto poll = [&](bool preserve = false) { input.poll(window, 100, 100, tick++, live, preserve); };
    poll();
    // A French keyboard types Z where a US keyboard has W.
    press(SDLK_Z, SDL_SCANCODE_W, true);
    poll();
    check(input.hit.contains("z") && input.hit.contains("key.w") && !input.keys.contains("w") &&
              !input.keys.contains("key.z"),
          "place and letter of a key");
    check(input.heldSteps("z") == 0, "held from this step");
    poll(true);
    check(input.heldSteps("z") == 0, "frames without a step do not count");
    poll();
    input.clearEdges();
    check(input.heldSteps("z") == 2 && input.heldSteps("key.w") == 2, "held for two steps");
    press(SDLK_Z, SDL_SCANCODE_W, false);
    poll();
    check(input.up.contains("key.w") && input.heldSteps("z") == 0, "released");

    press(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT, true);
    poll();
    check(input.hit.contains("shift") && input.hit.contains("left shift"), "either shift");
    press(SDLK_RSHIFT, SDL_SCANCODE_RSHIFT, true);
    press(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT, false);
    poll();
    check(input.keys.contains("shift") && !input.hit.contains("shift") && !input.up.contains("shift"),
          "the other shift keeps it down");
    press(SDLK_RSHIFT, SDL_SCANCODE_RSHIFT, false);
    poll();
    check(input.up.contains("shift") && !input.keys.contains("shift"), "both released");
    press(SDLK_LCTRL, SDL_SCANCODE_LCTRL, true);
    press(SDLK_S, SDL_SCANCODE_S, true);
    press(SDLK_S, SDL_SCANCODE_S, false);
    press(SDLK_LCTRL, SDL_SCANCODE_LCTRL, false);
    poll();
    check(input.hit.contains("s") && !input.keys.contains("ctrl") && input.modifier("ctrl") && !input.modifier("shift"),
          "a shortcut within one frame");
    input.clearEdges();
    check(!input.modifier("ctrl"), "modifiers of an old frame");
    auto write = [&](const char* text) {
        SDL_Event e{};
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.text = text;
        check(SDL_PushEvent(&e), "push a text");
    };
    press(SDLK_LCTRL, SDL_SCANCODE_LCTRL, true);
    write("1");
    press(SDLK_LCTRL, SDL_SCANCODE_LCTRL, false);
    write("a");
    poll();
    check(input.modifier("ctrl") && input.typed(false) == "a" && input.text == "1a", "letters after a shortcut");
    input.clearEdges();
    SDL_Event sticky{};
    sticky.type = SDL_EVENT_KEY_DOWN;
    sticky.key.key = SDLK_S;
    sticky.key.scancode = SDL_SCANCODE_S;
    sticky.key.mod = SDL_KMOD_LCTRL;
    sticky.key.down = true;
    check(SDL_PushEvent(&sticky), "push a sticky shortcut");
    poll();
    check(input.modifier("ctrl"), "a modifier without its key");
    press(SDLK_S, SDL_SCANCODE_S, false);
    poll();
    input.clearEdges();
    for (auto& [name, plain] : std::map<std::string, std::string>{
             {"pointer", "mouse1"}, {"Mouse.Left", "mouse1"}, {"mouse.middle", "mouse2"},
             {"mouse.right", "mouse3"}, {"key.W", "key.w"}, {"key.Return", "key.enter"}})
        check(rook::keyName(name) == plain, "key alias");

    check(!input.backTrap(), "Back leaves the game");
    input.holdBack();
    poll();
    check(input.backTrap(), "a dialog keeps Back");
    for (int i = 0; i < 30; ++i)
        poll();
    check(!input.backTrap(), "Back returns when the dialog is gone");
    input.trapBack(true);
    input.holdBack();
    for (int i = 0; i < 31; ++i)
        poll();
    check(input.backTrap(), "the game's own choice stays");
    input.trapBack(false);
    check(!input.backTrap(), "the game gives Back up");
}

// The compiler warns about key names. Both must know the same ones.
void testNames() {
    std::string wrong;
    auto agree = [&](std::string name) {
        if (rook::knownKey(name) != rook::keyProblem(name).empty()) wrong += " \"" + name + "\"";
    };
    for (int code = 0; code < SDL_SCANCODE_COUNT; ++code) {
        const auto place = SDL_Scancode(code);
        const std::string name = SDL_GetScancodeName(place);
        if (!name.empty()) agree("key." + name);
        const std::string typed = SDL_GetKeyName(SDL_GetKeyFromScancode(place, SDL_KMOD_NONE, false));
        if (!typed.empty()) agree(typed);
    }
    for (auto& name : rook::keyNames()) {
        agree(name);
        if (!name.starts_with("mouse") && name != "pointer") agree("key." + name);
    }
    for (auto name : {"é", "w", "7", "/", "mouse7", "key.shift", "key.nothing", "spcae", "left_shift",
                      "gamepad.a", "mouse", "mouse.up", "", "ww"})
        agree(name);
    if (!wrong.empty())
        throw std::runtime_error("the compiler and the engine disagree about these keys:" + wrong);
}

void testGamepads(SDL_Window* window, SDL_VirtualJoystickDesc& desc) {
    using Edge = rook::Input::Edge;
    rook::Input input({});
    input.start();
    bool live = true;
    uint64_t tick = 0;
    auto poll = [&] { input.poll(window, 100, 100, tick++, live); };
    std::array<SDL_JoystickID, 2> ids{SDL_AttachVirtualJoystick(&desc), 0};
    poll();
    ids[1] = SDL_AttachVirtualJoystick(&desc);
    poll();
    check(input.count() == 2 && input.connected(0) && input.connected(1), "two gamepads");
    auto* second = SDL_OpenJoystick(ids[1]);
    check(SDL_SetJoystickVirtualButton(second, SDL_GAMEPAD_BUTTON_SOUTH, true), "press second");
    poll();
    check(input.button(1, "a", Edge::Press) && input.heldSteps(1, "a") == 0, "second presses");
    check(SDL_DetachVirtualJoystick(ids[0]), "unplug the first");
    poll();
    check(!input.connected(0) && input.connected(1) && input.count() == 2, "second keeps its number");
    check(input.button(1, "a", Edge::Held) && !input.button(1, "a", Edge::Press) &&
              !input.button(0, "a", Edge::Held) && input.heldSteps(1, "a") == 1,
          "second keeps its buttons");
    ids[0] = SDL_AttachVirtualJoystick(&desc);
    poll();
    check(input.connected(0) && input.count() == 2 && !input.button(0, "a", Edge::Held),
          "a new gamepad takes the free number");
    SDL_CloseJoystick(second);
    for (auto id : ids)
        check(SDL_DetachVirtualJoystick(id), "unplug");
    poll();
    check(input.count() == 0, "no gamepads");
}

void testLifecycleCallbacks(SDL_Window* window) {
    rook::Input input({});
    input.start();
    bool live = true;
    auto step = [&] { input.poll(window, 100, 100, 0, live, true); };
    auto push = [](SDL_EventType type) {
        SDL_Event e{};
        e.type = type;
        if (type == SDL_EVENT_MOUSE_BUTTON_DOWN || type == SDL_EVENT_MOUSE_BUTTON_UP)
            e.button.button = SDL_BUTTON_LEFT;
        check(SDL_PushEvent(&e), "push lifecycle test event");
    };
    step();
    push(SDL_EVENT_MOUSE_BUTTON_DOWN);
    step();
    check(input.keys.contains("mouse1") && input.hit.contains("mouse1"), "held before pause");
    push(SDL_EVENT_WINDOW_FOCUS_LOST);
    SDL_OnApplicationWillEnterBackground();
    SDL_OnApplicationDidEnterBackground();
    step();
    check(input.paused && !input.resumed && input.keys.empty() && input.hit.empty() &&
              input.up.contains("mouse1"),
          "background releases held input");
    SDL_OnApplicationWillEnterForeground();
    push(SDL_EVENT_WINDOW_FOCUS_GAINED);
    push(SDL_EVENT_MOUSE_BUTTON_DOWN);
    step();
    check(input.paused && input.keys.empty(), "wait for foreground completion");
    SDL_OnApplicationDidEnterForeground();
    step();
    check(!input.paused && input.resumed && input.surfaceReset, "foreground resets surface");
    input.surfaceReset = false;
    step();
    check(!input.resumed && !input.surfaceReset, "resume delivered once");

    input.keys.insert("space");
    SDL_OnApplicationDidEnterBackground();
    SDL_OnApplicationDidEnterForeground();
    push(SDL_EVENT_MOUSE_BUTTON_DOWN);
    push(SDL_EVENT_MOUSE_BUTTON_UP);
    step();
    check(input.resumed && !input.paused && input.keys.empty() && input.up.contains("space"),
          "pause and resume in one poll");
    check(input.hit.contains("mouse1") && input.up.contains("mouse1"), "first tap after resume");
    input.surfaceReset = false;
    push(SDL_EVENT_RENDER_DEVICE_RESET);
    step();
    check(input.surfaceReset && !input.resumed, "renderer reset without app resume");

    SDL_OnApplicationDidEnterForeground();
    SDL_OnApplicationDidEnterBackground();
    step();
    check(input.paused && !input.resumed, "last lifecycle event wins");
    SDL_OnApplicationDidEnterForeground();
    step();
}

void testText(SDL_Window* window) {
    rook::Input input({});
    input.start();
    check(!SDL_TextInputActive(window), "text input starts inactive");
    input.attach(window);
    check(SDL_TextInputActive(window) && input.textActive(), "active without a screen keyboard");
    input.textInput(false);
    check(!SDL_TextInputActive(window) && !input.textActive(), "stop text input");
    input.textInput(true);
    check(SDL_TextInputActive(window) && input.textActive(), "restart text input");
    bool live = true;
    input.scaling = rook::ScaleMode::Stretch;
    input.poll(window, 50, 200, 0, live);
    input.textArea({5, 20, 10, 40}, 5, 50, 200);
    SDL_Rect area;
    int cursor = 0;
    check(SDL_GetTextInputArea(window, &area, &cursor), "text area");
    check(area.x == 10 && area.y == 10 && area.w == 20 && area.h == 20 && cursor == 10,
          "text area in window coordinates");
    input.scaling = rook::ScaleMode::Fit;
    input.textArea({4, 20, 8, 40}, 4, 50, 200);
    check(SDL_GetTextInputArea(window, &area, &cursor), "letterboxed text area");
    check(area.x == 39 && area.y == 10 && area.w == 4 && area.h == 20 && cursor == 2,
          "text area follows the letterbox");
    SDL_Event e{};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = "\u00e9";
    check(SDL_PushEvent(&e), "push text");
    e.text.text = "b";
    check(SDL_PushEvent(&e), "push text");
    input.poll(window, 50, 200, 1, live);
    check(input.text == "\u00e9b", "typed text");
    input.poll(window, 50, 200, 2, live);
    check(input.text.empty(), "text lasts one tick");
    input.textInput(false);

    SDL_Event back{};
    back.type = SDL_EVENT_KEY_DOWN;
    back.key.key = SDLK_AC_BACK;
    back.key.down = true;
    check(SDL_PushEvent(&back), "push back");
    input.poll(window, 50, 200, 3, live);
    check(input.hit.contains("back") && rook::keyName("AC Back") == "back", "back key name");
}

void testTouch(SDL_Window* window) {
    rook::Input input({});
    input.scaling = rook::ScaleMode::Stretch;
    input.start();
    input.attach(window);
    bool live = true;
    uint64_t tick = 0;
    auto push = [](SDL_EventType type, SDL_FingerID finger, float x, float y,
                   SDL_TouchID device = 7) {
        SDL_Event e{};
        e.type = type;
        e.tfinger.touchID = device;
        e.tfinger.fingerID = finger;
        e.tfinger.x = x;
        e.tfinger.y = y;
        check(SDL_PushEvent(&e), "push finger");
    };
    auto poll = [&](bool preserve = false) {
        input.poll(window, 200, 50, tick++, live, preserve);
    };
    auto& t = input.touches;
    poll();
    check(!input.touchAvailable() && !input.touchCount(), "no touch yet");
    push(SDL_EVENT_FINGER_DOWN, 40, 0.25f, 0.5f, SDL_MOUSE_TOUCHID);
    poll();
    check(!input.touchCount(), "ignore touches made from the mouse");

    push(SDL_EVENT_FINGER_DOWN, 40, 0.25f, 0.5f);
    push(SDL_EVENT_FINGER_MOTION, 40, 0.5f, 1);
    push(SDL_EVENT_FINGER_DOWN, 41, 1, 0);
    poll();
    check(input.touchAvailable() && input.touchCount() == 2, "two fingers");
    check(t[0].pressed && t[0].held && t[0].position.x == 100 && t[0].position.y == 50 &&
              t[0].start.x == 50 && t[0].start.y == 25,
          "logical touch position");
    check(t[1].finger == 41 && t[1].position.x == 200, "second slot");
    push(SDL_EVENT_FINGER_UP, 40, 0.5f, 1);
    poll();
    check(t[0].released && !t[0].held && !t[0].pressed && t[1].held && !t[1].pressed,
          "release keeps the other slot");
    push(SDL_EVENT_FINGER_DOWN, 42, 0, 0);
    push(SDL_EVENT_FINGER_CANCELED, 41, 1, 0);
    poll();
    check(t[0].finger == 42 && t[0].pressed && t[1].released, "reuse free slot");
    push(SDL_EVENT_FINGER_UP, 42, 0, 0);
    poll();

    push(SDL_EVENT_FINGER_DOWN, 50, 0.5f, 0.5f);
    push(SDL_EVENT_FINGER_UP, 50, 0.5f, 0.5f);
    poll();
    auto tap = std::find_if(t.begin(), t.end(), [](auto& item) { return item.finger == 50; });
    check(tap != t.end() && tap->pressed && tap->released && !tap->held && !input.touchCount(),
          "tap within one frame");
    poll(true);
    check(tap->pressed && tap->released, "preserve edges without a simulation tick");
    input.clearEdges();
    check(!tap->active(), "consume clears edges");

    for (int i = 0; i < 12; ++i)
        push(SDL_EVENT_FINGER_DOWN, 100 + i, 0, 0);
    poll();
    check(input.touchCount() == 10, "touch limit");
    SDL_Event lost{};
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    check(SDL_PushEvent(&lost), "push focus lost");
    push(SDL_EVENT_FINGER_DOWN, 200, 0, 0);
    poll();
    check(!input.touchCount() && t[0].released && !t[0].pressed, "pause releases touches");
    lost.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    check(SDL_PushEvent(&lost), "push focus gained");
    push(SDL_EVENT_FINGER_MOTION, 100, 1, 1);
    poll();
    check(!input.touchCount() && !t[0].active(), "stale finger stays released");

    SDL_Event mouse{};
    mouse.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    mouse.button.button = SDL_BUTTON_LEFT;
    mouse.button.which = SDL_TOUCH_MOUSEID;
    check(SDL_PushEvent(&mouse), "push touch mouse");
    poll();
    check(input.touchMouse && input.hit.contains("mouse1"), "first finger drives the mouse");
}

int main() {
    using Edge = rook::Input::Edge;
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    check(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD), "SDL init");
    auto* window = SDL_CreateWindow("input", 100, 100, 0);
    check(window, "window");
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    desc.name = "Castrel test gamepad";
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    check(id != 0, "attach controller");
    auto* pad = SDL_OpenJoystick(id);
    check(pad, "joystick");
    {
        rook::Input input({});
        input.start();
        bool live = true;
        input.poll(window, 100, 100, 0, live);
        check(input.count() == 1, "duplicate device");
        check(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true), "press");
        check(SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, -32768), "axis");
        input.poll(window, 100, 100, 1, live);
        check(input.button(0, "a", Edge::Press) && input.button(0, "a", Edge::Held), "edge");
        check(input.axis(0, "leftx") == -1, "minimum axis");
        input.poll(window, 100, 100, 2, live);
        check(!input.button(0, "a", Edge::Press) && input.button(0, "a", Edge::Held), "hold");
        check(SDL_DetachVirtualJoystick(id), "detach");
        input.poll(window, 100, 100, 3, live);
        check(!input.count() && input.button(0, "a", Edge::Release), "release on disconnect");
    }
    testRelativeMouseAccumulation(window);
    testCorrection(window);
    testWheel(window);
    testKeys(window);
    testNames();
    testGamepads(window, desc);
    testLifecycleCallbacks(window);
    testText(window);
    testTouch(window);
    SDL_CloseJoystick(pad);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
