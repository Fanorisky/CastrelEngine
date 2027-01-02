#include "input.hpp"
#include <utility>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace rook {
std::string keyName(std::string name) {
    for (auto& c : name)
        if (c >= 'A' && c <= 'Z') c += 32;
    if (name == "return") return "enter";
    if (name == "esc") return "escape";
    if (name == "ac back") return "back";
    if (name == "pointer" || name == "mouse.left") return "mouse1";
    if (name == "mouse.middle") return "mouse2";
    if (name == "mouse.right") return "mouse3";
    if (name.starts_with("key.") && name.size() > 4) return "key." + keyName(name.substr(4));
    return name;
}
bool knownKey(const std::string& given) {
    const auto name = keyName(given);
    if (name == "back" || name == "enter" || name == "shift" || name == "ctrl" || name == "alt")
        return true;
    // Only newer SDL versions know this key of old Sun keyboards.
    if (name == "front" || name == "key.front") return false;
    if (name.starts_with("mouse"))
        return name.size() > 5 && name.find_first_not_of("0123456789", 5) == name.npos;
    if (name.starts_with("key."))
        return name == "key.enter" || name == "key.back" ||
               SDL_GetScancodeFromName(name.c_str() + 4) != SDL_SCANCODE_UNKNOWN;
    return SDL_GetKeyFromName(name.c_str()) != SDLK_UNKNOWN;
}

namespace {
template <class T> T number(std::string_view token, T min, T max) {
    T result{};
    auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), result);
    if (error != std::errc() || end != token.data() + token.size() ||
        !(result >= min && result <= max))
        throw std::runtime_error("invalid replay value: " + std::string(token));
    return result;
}
SDL_Point pair(std::string_view token, int min) {
    auto i = token.find(',');
    if (i == std::string_view::npos) throw std::runtime_error("expected x,y in input replay");
    return {number(token.substr(0, i), min, 100000), number(token.substr(i + 1), min, 100000)};
}
} // namespace

int Input::buttonIndex(const std::string& name) {
    std::string key = keyName(name);
    if (key.starts_with("dpad_")) key.erase(2, 3);
    int button = SDL_GetGamepadButtonFromString(key.c_str());
    if (button == SDL_GAMEPAD_BUTTON_INVALID)
        throw std::runtime_error("unknown gamepad button: " + name);
    return button;
}
int Input::axisIndex(const std::string& name) {
    auto key = keyName(name);
    if (key == "lefttrigger") return SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
    if (key == "righttrigger") return SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
    int axis = SDL_GetGamepadAxisFromString(key.c_str());
    if (axis == SDL_GAMEPAD_AXIS_INVALID)
        throw std::runtime_error("unknown gamepad axis: " + name);
    return axis;
}

// Entries hold no spaces, so text spells them %20.
static std::string unescape(std::string_view text) {
    std::string result;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '%') {
            result += text[i];
            continue;
        }
        unsigned byte = 0;
        auto* hex = text.data() + i + 1;
        if (text.size() - i < 3 || std::from_chars(hex, hex + 2, byte, 16).ptr != hex + 2 || !byte)
            throw std::runtime_error("invalid text escape in replay");
        result += char(byte);
        i += 2;
    }
    return result;
}

void Input::parse(Snapshot& s, std::string token) {
    if (token.starts_with("text=")) {
        s.text += unescape(std::string_view(token).substr(5));
        return;
    }
    if (token.starts_with("compose=")) {
        s.composing = unescape(std::string_view(token).substr(8));
        return;
    }
    if (token.starts_with("drop=")) {
        s.dropped.push_back(unescape(std::string_view(token).substr(5)));
        return;
    }
    if (token.starts_with("message=")) {
        const auto split = token.find(':');
        if (split == token.npos || split == 8)
            throw std::runtime_error("expected message=BRIDGE:TEXT in input replay");
        s.messages.emplace_back(token.substr(8, split - 8),
                                unescape(std::string_view(token).substr(split + 1)));
        return;
    }
    auto key = keyName(token);
    if (key == "wheelup")
        ++s.wheelY;
    else if (key == "wheeldown")
        --s.wheelY;
    else if (key == "wheelleft")
        --s.wheelX;
    else if (key == "wheelright")
        ++s.wheelX;
    else if (key.starts_with("mouse="))
        s.pointer = pair(key.substr(6), -100000);
    else if (key.starts_with("touch") && key.find('=') != key.npos) {
        auto split = key.find('=');
        int slot = number(key.substr(5, split - 5), 0, int(MaxTouches) - 1);
        s.touches[slot] = pair(key.substr(split + 1), -100000);
    } else if (key.starts_with("tilt=")) {
        auto rest = std::string_view(key).substr(5);
        auto& pull = s.pull.emplace();
        for (size_t i = 0; i < 3; ++i) {
            const auto comma = rest.find(',');
            if ((comma == rest.npos) != (i == 2))
                throw std::runtime_error("expected tilt=x,y,z in input replay");
            pull[i] = number(rest.substr(0, comma), -16., 16.);
            if (i < 2) rest.remove_prefix(comma + 1);
        }
    } else if (key.starts_with("keyboard="))
        s.keyboard = number(key.substr(9), 0, 8192);
    else if (key.starts_with("resize="))
        s.resize = pair(key.substr(7), 1);
    else if (key == "focus=lost")
        s.pause = true;
    else if (key == "focus=gained")
        s.pause = false;
    else if (key.starts_with("pad") && key.size() > 3 && key[3] >= '0' && key[3] <= '9') {
        auto split = key.find('_');
        auto index = number(key.substr(3, split - 3), 0, 15);
        auto& pad = s.pads[index];
        if (split == std::string::npos) return;
        auto eq = key.find('=', split);
        auto name = key.substr(split + 1, eq - split - 1);
        if (eq == std::string::npos)
            pad.buttons[buttonIndex(name)] = true;
        else {
            auto axis = axisIndex(name);
            pad.axes[axis] =
                number(key.substr(eq + 1), axis >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? 0. : -1., 1.);
        }
    } else {
        s.keys.insert(key);
        // A replay presses the keys of a US keyboard.
        if (key.starts_with("key.") && key.size() > 4)
            s.keys.insert(key.substr(4));
        else if (!key.starts_with("mouse") && key != "back")
            s.keys.insert("key." + key);
    }
}

Input::Input(const std::filesystem::path& path) : replaying(!path.empty()) {
    if (!replaying) return;
    std::ifstream file(path);
    if (!file) throw std::runtime_error("cannot open input replay: " + path.string());
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream row(line.substr(0, line.find('#')));
        std::string token;
        if (!(row >> token)) continue;
        auto tick = number<uint64_t>(token, 0, UINT64_MAX);
        auto [it, added] = replay.try_emplace(tick);
        if (!added) throw std::runtime_error("duplicate replay frame: " + line);
        while (row >> token)
            parse(it->second, token);
        for (auto& [bridge, text] : it->second.messages) messages[bridge];
    }
}

bool SDLCALL Input::watchServer(void* user, XEvent* event) {
    // The start of XMotionEvent, XGenericEventCookie and XIEvent, without a need for the headers of X11.
    struct Any {
        int type;
        unsigned long serial;
        int sent;
        void* display;
    };
    struct Motion : Any {
        unsigned long window, root, child, time;
    };
    struct Cookie : Any {
        int extension, kind;
        unsigned number;
        void* data;
    };
    struct Device : Any {
        int extension, kind;
        unsigned long time;
    };
    constexpr int motionNotify = 6, genericEvent = 35, motion = 6, touchUpdate = 19;
    auto& self = *static_cast<Input*>(user);
    self.movedAt = 0;
    unsigned long time = 0;
    const int type = reinterpret_cast<const Any*>(event)->type;
    if (type == motionNotify) time = reinterpret_cast<const Motion*>(event)->time;
    if (type == genericEvent) {
        const auto* cookie = reinterpret_cast<const Cookie*>(event);
        if (cookie->data && (cookie->kind == motion || cookie->kind == touchUpdate))
            time = static_cast<const Device*>(cookie->data)->time;
    }
    if (!time) return true;
    const uint64_t now = SDL_GetTicksNS(), server = uint64_t(time) * 1'000'000;
    // Both clocks run alike. The event that came through fastest tells how far apart they are.
    if (const uint64_t start = now - server; !self.serverStart || int64_t(start - self.serverStart) < 0 ||
                                             start - self.serverStart > 1'000'000'000)
        self.serverStart = start;
    self.movedAt = server + self.serverStart;
    return true;
}

bool SDLCALL Input::watch(void* user, SDL_Event* e) {
    if (e->type == SDL_EVENT_MOUSE_MOTION || e->type == SDL_EVENT_FINGER_MOTION)
        if (const auto at = std::exchange(static_cast<Input*>(user)->movedAt, 0)) e->common.timestamp = at;
    auto& flags = static_cast<Input*>(user)->lifecycle;
    switch (e->type) {
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        flags.store(Background);
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        flags.fetch_or(Foreground | SurfaceReset);
        break;
    case SDL_EVENT_RENDER_DEVICE_RESET:
    case SDL_EVENT_RENDER_TARGETS_RESET:
        flags.fetch_or(SurfaceReset);
        break;
    }
    return true;
}

void Input::applyLifecycle() {
    if (!lifecycle.load()) return;
    const unsigned flags = lifecycle.exchange(0);
    // A complete pause and resume can happen inside a single SDL_PollEvent.
    if (flags & Background) {
        backgrounded = true;
        pauseInput();
    }
    if (flags & Foreground) {
        resumed = true;
        backgrounded = paused = false;
        resetRelative();
    }
    if (flags & SurfaceReset) surfaceReset = true;
}

bool Input::enteredBackground() {
    if ((lifecycle.load() & (Background | Foreground)) != Background) return false;
    applyLifecycle();
    return true;
}

void Input::start() {
    resetRelative();
    if (replaying || watching) return;
    if (!SDL_AddEventWatch(watch, this)) throw std::runtime_error(SDL_GetError());
    watching = true;
#ifdef SDL_PLATFORM_LINUX
    if (const char* driver = SDL_GetCurrentVideoDriver(); driver && !std::strcmp(driver, "x11"))
        SDL_SetX11EventHook(watchServer, this);
#endif
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) return;
    initialized = true;
    int count = 0;
    auto* joysticks = SDL_GetJoysticks(&count);
    for (int i = 0; i < count; ++i)
        addDevice(joysticks[i]);
    SDL_free(joysticks);
}
Input::~Input() {
    if (watching) SDL_RemoveEventWatch(watch, this);
#ifdef SDL_PLATFORM_LINUX
    if (watching) SDL_SetX11EventHook(nullptr, nullptr);
#endif
    for (auto d : devices)
        if (d.controller) SDL_CloseGamepad(d.controller);
    if (initialized) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    if (accelerometer) {
        SDL_CloseSensor(accelerometer);
#ifdef __ANDROID__
        // SDL holds a lock while it waits for its sensor thread, which needs the same lock to
        // finish a reading. No new ones arrive now, so let the last one through.
        SDL_Delay(20);
#endif
    }
    if (sensing) SDL_QuitSubSystem(SDL_INIT_SENSOR);
}
void Input::openAccelerometer() {
    if (sensing || replaying || !textWindow) return;
    if (!SDL_InitSubSystem(SDL_INIT_SENSOR)) return;
    sensing = true;
    int count = 0;
    auto* ids = SDL_GetSensors(&count);
    for (int i = 0; ids && i < count && !accelerometer; ++i)
        if (SDL_GetSensorTypeForID(ids[i]) == SDL_SENSOR_ACCEL) accelerometer = SDL_OpenSensor(ids[i]);
    SDL_free(ids);
}
bool Input::pullAvailable() {
    openAccelerometer();
    return pullSeen || accelerometer;
}
std::array<double, 3> Input::pull() {
    openAccelerometer();
    float v[3]{};
    if (!accelerometer || !SDL_GetSensorData(accelerometer, v, 3)) return lastPull;
    // The first reading can arrive a moment after opening.
    if (v[0] == 0 && v[1] == 0 && v[2] == 0) return lastPull;
    // Sensors use the natural orientation of the device and point up, away from the pull.
    double x = -v[0], y = v[1];
    const auto quarter = [](SDL_DisplayOrientation at) {
        return at == SDL_ORIENTATION_LANDSCAPE           ? 1
               : at == SDL_ORIENTATION_PORTRAIT_FLIPPED  ? 2
               : at == SDL_ORIENTATION_LANDSCAPE_FLIPPED ? 3
                                                         : 0;
    };
    const auto display = SDL_GetDisplayForWindow(textWindow);
    const int turns = quarter(SDL_GetCurrentDisplayOrientation(display)) -
                      quarter(SDL_GetNaturalDisplayOrientation(display));
    for (int i = 0; i < (turns & 3); ++i)
        x = std::exchange(y, -x);
    return lastPull = {x / SDL_STANDARD_GRAVITY, y / SDL_STANDARD_GRAVITY,
                       v[2] / SDL_STANDARD_GRAVITY};
}
void Input::addDevice(SDL_JoystickID id) {
    if (!initialized || !SDL_IsGamepad(id)) return;
    for (auto d : devices)
        if (d.controller && d.id == id) return;
    // Players keep their number when another one leaves.
    auto slot = std::ranges::find(devices, nullptr, &Device::controller);
    if (slot == devices.end() && devices.size() >= 16) return;
    auto* pad = SDL_OpenGamepad(id);
    if (!pad) return;
    if (slot == devices.end()) slot = devices.insert(slot, {0, nullptr});
    *slot = {SDL_GetGamepadID(pad), pad};
}

void Input::note(const std::string& key) {
    // A phone has Back without a keyboard.
    if (key == "back") return;
    used = !key.starts_with("mouse") ? "keyboard" : touchMouse ? "touch" : "mouse";
}
bool Input::rumble(int64_t index, double low, double high, double seconds) {
    if (index < 0 || size_t(index) >= devices.size() || !devices[size_t(index)].controller)
        return false;
    const auto power = [](double value) { return Uint16(std::clamp(value, 0., 1.) * 65535); };
    return SDL_RumbleGamepad(devices[size_t(index)].controller, power(low), power(high),
                             Uint32(std::clamp(seconds, 0., 10.) * 1000));
}
void Input::key(const std::string& name, bool down) {
    if (down) {
        if (keys.insert(name).second) {
            hit.insert(name);
            since[name] = step;
        }
        for (const char* modifier : modifiers)
            if (holds(modifier)) modified.insert(modifier);
        note(name);
    } else if (keys.erase(name))
        up.insert(name);
}
bool Input::holds(const std::string& modifier) const {
    return keys.contains(modifier) || keys.contains("left " + modifier) || keys.contains("right " + modifier);
}
bool Input::modifier(const std::string& name) const {
    if (std::ranges::find(modifiers, name) == std::end(modifiers))
        throw std::runtime_error("expected modifier shift, ctrl, alt or gui");
    return holds(name) || modified.contains(name);
}
std::string Input::typed(bool enter) const {
    std::string result;
    for (const char c : edits)
        if (c != '\v') result += c;
        else if (enter) result += '\n';
    return result;
}
uint64_t Input::heldSteps(const std::string& name) const {
    const auto it = since.find(name);
    return keys.contains(name) && it != since.end() ? step - it->second : 0;
}
uint64_t Input::heldSteps(int64_t index, const std::string& name) const {
    const int code = buttonIndex(name);
    const auto it = padSince.find({int(index), code});
    return button(index, name, Edge::Held) && it != padSince.end() ? step - it->second : 0;
}
std::string Input::pressedSource() const {
    std::string found;
    for (auto& name : hit) {
        if (name.starts_with("key.")) continue;
        // Both sides also report a common name.
        const bool common = name == "shift" || name == "ctrl" || name == "alt";
        if (found.empty() || !common) found = name;
        if (!common) return found;
    }
    for (auto& [index, pad] : pressed)
        for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i)
            if (found.empty() && pad.buttons[i]) {
                found = SDL_GetGamepadStringForButton(SDL_GamepadButton(i));
                if (found.starts_with("dp")) found.replace(0, 2, "dpad_");
                found = "gamepad." + found;
            }
    return found;
}
int Input::count() const { return pads.empty() ? 0 : pads.rbegin()->first + 1; }
void Input::padButton(int index, int button, bool down) {
    auto& held = pads[index].buttons.at(button);
    if (down) used = "gamepad";
    if (held != down) {
        (down ? pressed : released)[index].buttons[button] = true;
        held = down;
        if (down) padSince[{index, button}] = step;
    }
}
void Input::setPads(const std::map<int, Pad>& next) {
    for (auto& [i, state] : pads) {
        if (next.contains(i)) continue;
        for (int j = 0; j < SDL_GAMEPAD_BUTTON_COUNT; ++j)
            if (state.buttons[j]) released[i].buttons[j] = true;
    }
    std::erase_if(pads, [&](auto& item) { return !next.contains(item.first); });
    for (auto& [i, state] : next) {
        for (int j = 0; j < SDL_GAMEPAD_BUTTON_COUNT; ++j)
            padButton(i, j, state.buttons[j]);
        pads[i].axes = state.axes;
        for (double value : state.axes)
            if (std::abs(value) > 0.5) used = "gamepad";
    }
}

void Input::pauseInput() {
    paused = true;
    releaseAll();
}
void Input::releaseAll() {
    // Drop stale presses but retain releases already received on focus loss.
    clearPresses();
    up.insert(keys.begin(), keys.end());
    keys.clear();
    setPads({});
    composing.clear();
    for (size_t i = 0; i < touches.size(); ++i)
        release(i);
    resetRelative();
}

// Takes what the program around the game sent since the last frame.
void Input::readHost() {
    embed::Message message;
    while (guest->read(message)) {
        const auto& text = message.text;
        switch (message.kind) {
        case embed::Message::Down:
            if (text.starts_with("mouse")) touchMouse = touchCount() > 0;
            key(text, true);
            break;
        case embed::Message::Up:
            key(text, false);
            break;
        case embed::Message::Pointer:
            if (!touchMouse && std::abs(message.x - hostPointer.x) + std::abs(message.y - hostPointer.y) > 3) used = "mouse";
            hostPointer = {message.x, message.y};
            break;
        case embed::Message::Motion:
            used = "mouse";
            hostX += message.x;
            hostY += message.y;
            break;
        case embed::Message::Wheel:
            used = "mouse";
            wheelX += int(message.x);
            wheelY += int(message.y);
            break;
        case embed::Message::Edits: {
            std::string plain;
            for (const char c : text)
                if (c != '\r' && c != '\v') plain += c;
            this->text += plain;
            edits += text;
            break;
        }
        case embed::Message::Composing:
            composing = text;
            composingAt = int(message.x);
            break;
        case embed::Message::Touch: {
            const auto finger = SDL_FingerID(std::atoi(text.c_str() + text.find(' ') + 1)) + 1;
            auto it = std::ranges::find_if(touches, [&](const Touch& t) { return t.held && t.finger == finger; });
            if (text.starts_with("down") && it == touches.end()) {
                it = std::ranges::find_if(touches, [](const Touch& t) { return !t.active(); });
                if (it == touches.end()) break;
                press(size_t(it - touches.begin()), 0, finger);
                it->normalStart = {message.x, message.y};
                touchMouse = true;
            }
            if (it == touches.end()) break;
            it->normal = {message.x, message.y};
            if (text.starts_with("up")) release(size_t(it - touches.begin()));
            break;
        }
        case embed::Message::Focus:
            hostFocus = message.x != 0;
            if (!hostFocus) releaseAll();
            break;
        }
    }
}

void Input::event(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (!paused && !e.key.repeat) {
            const bool down = e.type == SDL_EVENT_KEY_DOWN;
            const auto name = keyName(SDL_GetKeyName(e.key.key));
            key(name, down);
            // Sticky keys and on-screen keyboards set modifiers without pressing them.
            if (down)
                for (const auto& [flag, held] : {std::pair{SDL_KMOD_SHIFT, "shift"}, {SDL_KMOD_CTRL, "ctrl"},
                                                 {SDL_KMOD_ALT, "alt"}, {SDL_KMOD_GUI, "gui"}})
                    if (e.key.mod & flag) modified.insert(held);
            if (down && name == "backspace") edits += '\r';
            if (down && name == "enter") edits += '\v';
            const std::string place = SDL_GetScancodeName(e.key.scancode);
            if (!place.empty()) key("key." + keyName(place), down);
            for (const std::string both : {"shift", "ctrl", "alt"})
                if (name == "left " + both || name == "right " + both)
                    key(both, keys.contains("left " + both) || keys.contains("right " + both));
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        // A click counts where it happened.
        mouseTrail.clear();
        if (!paused) {
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT)
                touchMouse = e.button.which == SDL_TOUCH_MOUSEID;
            key("mouse" + std::to_string(e.button.button),
                e.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
        }
        break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        touch(e.tfinger, e.type);
        break;
    case SDL_EVENT_WINDOW_MOUSE_ENTER:
        mouseTrail.clear();
        break;
    case SDL_EVENT_MOUSE_MOTION:
        mouseTrail.add(e.motion.timestamp, {e.motion.x, e.motion.y});
        // A desk that shakes is not a player.
        if (!paused && e.motion.which != SDL_TOUCH_MOUSEID &&
            std::abs(e.motion.xrel) + std::abs(e.motion.yrel) > 3)
            used = "mouse";
        break;
    case SDL_EVENT_MOUSE_WHEEL: {
        if (paused) break;
        used = "mouse";
        int sign = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1;
        // Touchpads send many small steps.
        auto add = [&](float step, float& rest, int& total) {
            if (rest * step * sign < 0) rest = 0;
            rest += step * sign;
            int whole = int(rest);
            rest -= whole;
            total += whole;
        };
        add(e.wheel.x, restX, wheelX);
        add(e.wheel.y, restY, wheelY);
        break;
    }
    case SDL_EVENT_TEXT_INPUT:
        if (!paused) type(e.text.text);
        composing.clear();
        break;
    case SDL_EVENT_TEXT_EDITING:
        composing = !paused && e.edit.text ? e.edit.text : "";
        composingAt = e.edit.start;
        break;
    // The window has no focus yet while files come from another one.
    case SDL_EVENT_DROP_FILE:
        if (e.drop.data) dropped.emplace_back(e.drop.data);
        break;
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        pauseInput();
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        paused = backgrounded;
        resetRelative();
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
        addDevice(e.gdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        for (auto it = devices.begin(); it != devices.end(); ++it) {
            if (!it->controller || it->id != e.gdevice.which) continue;
            SDL_CloseGamepad(it->controller);
            *it = {0, nullptr};
            break;
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        for (size_t i = 0; i < devices.size(); ++i)
            if (!paused && devices[i].controller && devices[i].id == e.gbutton.which &&
                e.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT)
                padButton(int(i), e.gbutton.button, e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
        break;
    }
}
void Input::type(std::string_view more) {
    text += more;
    // What a shortcut types is not for text fields. AltGr counts as Ctrl on some systems.
    if ((holds("ctrl") || holds("gui")) && !keys.contains("right alt")) return;
    for (const char c : more)
        if (c != '\r' && c != '\v') edits += c;
}
void Input::clearPresses() {
    hit.clear();
    modified.clear();
    pressed.clear();
    for (auto& t : touches)
        t.pressed = false;
    dx = dy = wheelX = wheelY = 0;
    text.clear();
    edits.clear();
    dropped.clear();
}
void Input::applyBack() {
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, backTrap() ? "1" : "0");
}
void Input::trapBack(bool on) {
    backTrapped = on;
    applyBack();
}
void Input::holdBack() {
    if (!std::exchange(backHeld, 30)) applyBack();
}
void Input::clearEdges() {
    ++step;
    claimed.clear();
    clearPresses();
    up.clear();
    released.clear();
    for (auto& t : touches)
        t.released = false;
}
void Input::resetRelative() {
    relX = 0;
    relY = 0;
}
void Input::accumulateRelative(float rx, float ry) {
    auto step = [](double& residual, float delta) -> int {
        if (!std::isfinite(delta)) return 0;
        residual += double(delta);
        double whole = std::trunc(residual);
        constexpr double lo = double(std::numeric_limits<int>::min());
        constexpr double hi = double(std::numeric_limits<int>::max());
        if (whole < lo || whole > hi) {
            residual = 0;
            return whole < 0 ? std::numeric_limits<int>::min() : std::numeric_limits<int>::max();
        }
        residual -= whole;
        return int(whole);
    };
    dx += step(relX, rx);
    dy += step(relY, ry);
}
void Input::updateMouse(int logicalX, int logicalY, bool relative, float relDX, float relDY) {
    if (relative) {
        x = logicalX;
        y = logicalY;
        if (!relativeMode) {
            relativeMode = true;
            resetRelative();
        }
        if (paused)
            resetRelative();
        else
            accumulateRelative(relDX, relDY);
    } else {
        relativeMode = false;
        resetRelative();
        pointer(logicalX, logicalY);
    }
}
void Input::pointer(int mx, int my) {
    dx += mx - x;
    dy += my - y;
    x = mx;
    y = my;
}
void Input::poll(SDL_Window* window, int baseW, int baseH, uint64_t tick, bool& live,
                 bool preserve) {
    resumed = false;
    if (backHeld && !--backHeld) applyBack();
    if (!preserve) clearEdges();
    if (!windowWidth) {
        windowWidth = baseW;
        windowHeight = baseH;
    }
    if (window || guest) {
        SDL_Event e;
        for (;;) {
            const bool received = SDL_PollEvent(&e);
            // Apply callbacks from the pump before handling a fresh tap, even
            // when the lifecycle notification itself was never queued.
            if (watching) applyLifecycle();
            if (!received) break;
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                live = false;
            if (!replaying && (!guest || e.type == SDL_EVENT_GAMEPAD_ADDED || e.type == SDL_EVENT_GAMEPAD_REMOVED ||
                               (hostFocus && (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                                              e.type == SDL_EVENT_GAMEPAD_BUTTON_UP))))
                event(e);
        }
        if (!replaying) {
            int w = 0, h = 0;
            if (guest) {
                if (guest->gone()) live = false;
                readHost();
                const auto size = guest->size();
                windowWidth = size.x;
                windowHeight = size.y;
                displayScale = guest->scale();
            } else if (SDL_GetWindowSize(window, &w, &h) && w > 0 && h > 0) {
                windowWidth = w;
                windowHeight = h;
            }
            if (const float d = guest ? 1 : SDL_GetWindowPixelDensity(window); d > 0) density = d;
            if (const float d = guest ? 0 : SDL_GetWindowDisplayScale(window); d > 0) displayScale = d;
            scaling.unit = displayScale * zoom;
            const auto [width, height] = canvasFor(baseW, baseH);
            float mx = 0, my = 0;
            if (guest)
                mx = hostPointer.x, my = hostPointer.y;
            else
                SDL_GetMouseState(&mx, &my);
            const auto now = SDL_GetTicksNS();
            mouseRaw = {mx, my};
            mouseShown = guest ? mouseRaw : mouseTrail.at(now, mouseRaw);
            const auto logical = toCanvas(mouseShown.x, mouseShown.y, width, height);
            bool relative = guest ? hostRelative : SDL_GetWindowRelativeMouseMode(window);
            float rmx = float(std::exchange(hostX, 0)), rmy = float(std::exchange(hostY, 0));
            if (relative && !guest) SDL_GetRelativeMouseState(&rmx, &rmy);
            updateMouse(int(std::floor(logical.x)), int(std::floor(logical.y)), relative, rmx, rmy);
            for (auto& t : touches) {
                if (!t.active()) continue;
                auto canvas = [&](SDL_FPoint p) {
                    return toCanvas(p.x * windowWidth, p.y * windowHeight, width, height);
                };
                t.shown = t.held && !guest ? t.trail.at(now, t.normal) : t.normal;
                t.position = canvas(t.shown);
                if (t.fresh) t.start = canvas(t.normalStart);
                t.fresh = false;
            }
            if (guest && !hostFocus) {
                setPads({});
            } else if (!paused && (!devices.empty() || !pads.empty())) {
                std::map<int, Pad> next;
                for (size_t i = 0; i < devices.size(); ++i) {
                    if (!devices[i].controller) continue;
                    auto& pad = next[int(i)];
                    auto* device = devices[i].controller;
                    for (int j = 0; j < SDL_GAMEPAD_BUTTON_COUNT; ++j)
                        pad.buttons[j] =
                            SDL_GetGamepadButton(device, SDL_GamepadButton(j));
                    for (int j = 0; j < SDL_GAMEPAD_AXIS_COUNT; ++j) {
                        double value = SDL_GetGamepadAxis(device, SDL_GamepadAxis(j));
                        pad.axes[j] = value / (value < 0 ? 32768. : 32767.);
                    }
                }
                setPads(next);
            }
        } else {
            relativeMode = false;
            resetRelative();
        }
    }
    if (auto it = replay.find(tick); it != replay.end()) {
        auto& s = it->second;
        for (auto& k : s.keys)
            if (!keys.contains(k)) {
                hit.insert(k);
                since[k] = step;
                if (!k.starts_with("key.")) note(k);
            }
        for (auto& k : keys)
            if (!s.keys.contains(k)) up.insert(k);
        keys = s.keys;
        setPads(s.pads);
        for (size_t i = 0; i < touches.size(); ++i) {
            auto next = s.touches.find(int(i));
            if (next == s.touches.end()) {
                release(i);
                continue;
            }
            auto& t = touches[i];
            const SDL_FPoint point{float(next->second.x), float(next->second.y)};
            if (!t.held) {
                press(i, 0, 0);
                t.start = point;
            }
            t.position = point;
        }
        text.clear();
        edits = hit.contains("backspace") ? "\r" : "";
        // A replay also spells Backspace as %08, for several in one step.
        for (size_t from = 0; from <= s.text.size();) {
            const auto to = std::min(s.text.find('\b', from), s.text.size());
            if (from) edits += '\r';
            type(std::string_view(s.text).substr(from, to - from));
            from = to + 1;
        }
        if (hit.contains("enter")) edits += '\v';
        keyboard = s.keyboard;
        composing = s.composing;
        composingAt = int(SDL_utf8strlen(composing.c_str()));
        dropped = s.dropped;
        for (auto& [bridge, message] : s.messages) messages[bridge].push_back(message);
        if (s.pull) {
            lastPull = *s.pull;
            pullSeen = true;
        }
        wheelX = s.wheelX;
        wheelY = s.wheelY;
        if (s.pause) {
            paused = *s.pause;
            resetRelative();
        }
        if (s.resize) {
            windowWidth = s.resize->x;
            windowHeight = s.resize->y;
        }
        if (s.pointer) pointer(s.pointer->x, s.pointer->y);
    }
}
void Input::remap(SDL_Window* window, int width, int height) {
    if ((!window && !guest) || replaying) return;
    float mx = hostPointer.x, my = hostPointer.y;
    if (!guest) SDL_GetMouseState(&mx, &my);
    if (mx == mouseRaw.x && my == mouseRaw.y) mx = mouseShown.x, my = mouseShown.y;
    const auto logical = toCanvas(mx, my, width, height);
    x = int(std::floor(logical.x));
    y = int(std::floor(logical.y));
    for (auto& t : touches) {
        if (!t.active()) continue;
        t.position = toCanvas(t.shown.x * windowWidth, t.shown.y * windowHeight, width, height);
        t.start = toCanvas(t.normalStart.x * windowWidth, t.normalStart.y * windowHeight, width,
                           height);
    }
}
SDL_Point Input::canvasFor(int baseW, int baseH) const {
    if (!windowWidth) return {baseW, baseH};
    if (scaling.mode == ScaleMode::Window)
        return windowCanvas(int(std::lround(windowWidth * density)),
                            int(std::lround(windowHeight * density)), scaling.unit);
    if (scaling.mode != ScaleMode::Expand) return {baseW, baseH};
    return expandedCanvas(baseW, baseH, windowWidth, windowHeight);
}
SDL_FPoint Input::toCanvas(float windowX, float windowY, int width, int height) const {
    return rook::toCanvas(windowX * density, windowY * density, width, height,
                          int(std::lround(windowWidth * density)),
                          int(std::lround(windowHeight * density)), scaling);
}
SDL_FPoint Input::toWindow(float canvasX, float canvasY, int width, int height) const {
    const auto view = viewport(width, height, int(std::lround(windowWidth * density)),
                               int(std::lround(windowHeight * density)), scaling);
    return {float((view.x + double(canvasX) * view.w / std::max(1, width)) / density),
            float((view.y + double(canvasY) * view.h / std::max(1, height)) / density)};
}

void Input::press(size_t slot, SDL_TouchID device, SDL_FingerID finger) {
    touches[slot] = {};
    auto& t = touches[slot];
    t.device = device;
    t.finger = finger;
    t.held = t.pressed = t.fresh = touchSeen = true;
    used = "touch";
}
void Input::release(size_t slot) {
    auto& t = touches[slot];
    if (t.held) t.released = true;
    t.held = false;
}
void Input::touch(const SDL_TouchFingerEvent& e, Uint32 type) {
    // Trackpads report positions on the pad, and a mouse already has its own state.
    const auto device = SDL_GetTouchDeviceType(e.touchID);
    if (paused || e.touchID == SDL_MOUSE_TOUCHID ||
        device == SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE ||
        device == SDL_TOUCH_DEVICE_INDIRECT_RELATIVE)
        return;
    auto it = std::find_if(touches.begin(), touches.end(), [&](const Touch& t) {
        return t.held && t.device == e.touchID && t.finger == e.fingerID;
    });
    if (type == SDL_EVENT_FINGER_DOWN && it == touches.end()) {
        it = std::find_if(touches.begin(), touches.end(),
                          [](const Touch& t) { return !t.active(); });
        if (it == touches.end() || touchCount() >= int(MaxTouches)) return;
        press(size_t(it - touches.begin()), e.touchID, e.fingerID);
        it->normalStart = {e.x, e.y};
    }
    if (it == touches.end()) return;
    it->normal = {e.x, e.y};
    it->trail.add(e.timestamp, it->normal);
    if (type == SDL_EVENT_FINGER_UP || type == SDL_EVENT_FINGER_CANCELED)
        release(size_t(it - touches.begin()));
}
int Input::touchCount() const {
    return int(std::count_if(touches.begin(), touches.end(),
                             [](const Touch& t) { return t.held; }));
}
bool Input::touchAvailable() const {
    if (touchSeen || replaying || !textWindow) return touchSeen;
    int count = 0;
    auto* ids = SDL_GetTouchDevices(&count);
    const bool found = std::any_of(ids, ids + count, [](SDL_TouchID id) {
        return id != SDL_MOUSE_TOUCHID && id != SDL_PEN_TOUCHID &&
               SDL_GetTouchDeviceType(id) == SDL_TOUCH_DEVICE_DIRECT;
    });
    SDL_free(ids);
    return found;
}

void Input::attach(SDL_Window* window) {
    if (replaying || !window) return;
    textWindow = window;
    // Games may poll typed text without asking for it. Keep that working unless
    // it would cover the game with an on-screen keyboard.
    if (!SDL_HasScreenKeyboardSupport() || SDL_HasKeyboard()) SDL_StartTextInput(window);
}
void Input::textInput(bool active, int64_t kind) {
    textRequested = active;
    if (!textWindow) return;
    const auto start = [&] {
        constexpr std::array types{SDL_TEXTINPUT_TYPE_TEXT, SDL_TEXTINPUT_TYPE_TEXT, SDL_TEXTINPUT_TYPE_NUMBER,
                                   SDL_TEXTINPUT_TYPE_TEXT_EMAIL, SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN};
        const auto index = size_t(std::clamp<int64_t>(kind, 0, types.size() - 1));
        if (!index) return SDL_StartTextInput(textWindow);
        const auto options = SDL_CreateProperties();
        SDL_SetNumberProperty(options, SDL_PROP_TEXTINPUT_TYPE_NUMBER, types[index]);
        SDL_SetNumberProperty(options, SDL_PROP_TEXTINPUT_CAPITALIZATION_NUMBER, SDL_CAPITALIZE_NONE);
        SDL_SetBooleanProperty(options, SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN, false);
        // Several lines of a visible password without suggestions. Some keyboards ignore the last part alone.
        if (index == 1) SDL_SetNumberProperty(options, SDL_PROP_TEXTINPUT_ANDROID_INPUTTYPE_NUMBER, 0x1 | 0x90 | 0x20000 | 0x80000);
        const bool started = SDL_StartTextInputWithProperties(textWindow, options);
        SDL_DestroyProperties(options);
        return started;
    };
    if (!(active ? start() : SDL_StopTextInput(textWindow)))
        throw std::runtime_error(std::string("SDL: ") + SDL_GetError());
}
bool Input::textActive() const {
    return textWindow ? SDL_TextInputActive(textWindow) : textRequested;
}
void Input::textArea(SDL_FRect area, float cursor, int width, int height) {
    if (!textWindow) return;
    auto pixel = [](float n) { return int(std::clamp(n, -100000.f, 100000.f)); };
    const auto from = toWindow(area.x, area.y, width, height);
    const auto to = toWindow(area.x + area.w, area.y + area.h, width, height);
    const auto caret = toWindow(area.x + cursor, area.y, width, height);
    // Some phones ignore the request not to move it, but never do it for the upper edge.
    const SDL_Rect rect{pixel(from.x), pans ? pixel(from.y) : 0, pixel(to.x - from.x), pixel(to.y - from.y)};
    SDL_SetTextInputArea(textWindow, &rect, pixel(caret.x - from.x));
}

bool Input::button(int64_t index, const std::string& name, Edge edge) const {
    int code = buttonIndex(name);
    if (index < 0 || index >= 16) return false;
    auto& states = edge == Edge::Held ? pads : (edge == Edge::Press ? pressed : released);
    auto it = states.find(int(index));
    return it != states.end() && it->second.buttons[code];
}
double Input::axis(int64_t index, const std::string& name) const {
    int code = axisIndex(name);
    if (index < 0 || index >= 16) return 0;
    auto it = pads.find(int(index));
    return it == pads.end() ? 0 : it->second.axes[code];
}
} // namespace rook
