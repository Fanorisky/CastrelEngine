#include "input.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace rook {
std::string keyName(std::string name) {
    for (auto& c : name)
        if (c >= 'A' && c <= 'Z') c += 32;
    if (name == "return") return "enter";
    if (name == "esc") return "escape";
    return name;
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
    int button = SDL_GameControllerGetButtonFromString(key.c_str());
    if (button == SDL_CONTROLLER_BUTTON_INVALID)
        throw std::runtime_error("unknown gamepad button: " + name);
    return button;
}
int Input::axisIndex(const std::string& name) {
    auto key = keyName(name);
    if (key == "lefttrigger") return SDL_CONTROLLER_AXIS_TRIGGERLEFT;
    if (key == "righttrigger") return SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
    int axis = SDL_GameControllerGetAxisFromString(key.c_str());
    if (axis == SDL_CONTROLLER_AXIS_INVALID)
        throw std::runtime_error("unknown gamepad axis: " + name);
    return axis;
}

void Input::parse(Snapshot& s, std::string token) {
    if (token.starts_with("text=")) {
        for (size_t i = 5; i < token.size(); ++i) {
            if (token[i] != '%') {
                s.text += token[i];
                continue;
            }
            unsigned byte = 0;
            auto* hex = token.data() + i + 1;
            if (token.size() - i < 3 || std::from_chars(hex, hex + 2, byte, 16).ptr != hex + 2 ||
                !byte)
                throw std::runtime_error("invalid text escape in replay");
            s.text += char(byte);
            i += 2;
        }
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
                number(key.substr(eq + 1), axis >= SDL_CONTROLLER_AXIS_TRIGGERLEFT ? 0. : -1., 1.);
        }
    } else
        s.keys.insert(key);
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
    }
}
void Input::start() {
    if (replaying || SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) return;
    initialized = true;
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        addDevice(i);
}
Input::~Input() {
    for (auto d : devices)
        SDL_GameControllerClose(d.controller);
    if (initialized) SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
}
void Input::addDevice(int index) {
    if (!initialized || !SDL_IsGameController(index) || devices.size() >= 16) return;
    auto id = SDL_JoystickGetDeviceInstanceID(index);
    for (auto d : devices)
        if (d.id == id) return;
    if (auto* pad = SDL_GameControllerOpen(index)) devices.push_back({id, pad});
}

void Input::key(const std::string& name, bool down) {
    if (down) {
        if (keys.insert(name).second) hit.insert(name);
    } else if (keys.erase(name))
        up.insert(name);
}
void Input::padButton(int index, int button, bool down) {
    auto& held = pads[index].buttons.at(button);
    if (held != down) {
        (down ? pressed : released)[index].buttons[button] = true;
        held = down;
    }
}
void Input::setPads(const std::map<int, Pad>& next) {
    for (auto& [i, state] : pads) {
        if (next.contains(i)) continue;
        for (int j = 0; j < SDL_CONTROLLER_BUTTON_MAX; ++j)
            if (state.buttons[j]) released[i].buttons[j] = true;
    }
    std::erase_if(pads, [&](auto& item) { return !next.contains(item.first); });
    for (auto& [i, state] : next) {
        for (int j = 0; j < SDL_CONTROLLER_BUTTON_MAX; ++j)
            padButton(i, j, state.buttons[j]);
        pads[i].axes = state.axes;
    }
}

void Input::event(const SDL_Event& e) {
    switch (e.type) {
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        if (!e.key.repeat) key(keyName(SDL_GetKeyName(e.key.keysym.sym)), e.type == SDL_KEYDOWN);
        break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        key("mouse" + std::to_string(e.button.button), e.type == SDL_MOUSEBUTTONDOWN);
        break;
    case SDL_MOUSEWHEEL: {
        int sign = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1;
        wheelX += e.wheel.x * sign;
        wheelY += e.wheel.y * sign;
        break;
    }
    case SDL_TEXTINPUT:
        text += e.text.text;
        break;
    case SDL_WINDOWEVENT:
        if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            paused = true;
            up.insert(keys.begin(), keys.end());
            keys.clear();
            setPads({});
        }
        if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) paused = false;
        break;
    case SDL_CONTROLLERDEVICEADDED:
        addDevice(e.cdevice.which);
        break;
    case SDL_CONTROLLERDEVICEREMOVED:
        for (auto it = devices.begin(); it != devices.end(); ++it) {
            if (it->id != e.cdevice.which) continue;
            SDL_GameControllerClose(it->controller);
            devices.erase(it);
            break;
        }
        break;
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP:
        for (size_t i = 0; i < devices.size(); ++i)
            if (!paused && devices[i].id == e.cbutton.which &&
                e.cbutton.button < SDL_CONTROLLER_BUTTON_MAX)
                padButton(int(i), e.cbutton.button, e.type == SDL_CONTROLLERBUTTONDOWN);
        break;
    }
}
void Input::clearEdges() {
    hit.clear();
    up.clear();
    pressed.clear();
    released.clear();
    dx = dy = wheelX = wheelY = 0;
    text.clear();
}
void Input::pointer(int mx, int my) {
    dx += mx - x;
    dy += my - y;
    x = mx;
    y = my;
}
void Input::poll(SDL_Window* window, int width, int height, uint64_t tick, bool& live,
                 bool preserve) {
    if (!preserve) clearEdges();
    if (!windowWidth) {
        windowWidth = width;
        windowHeight = height;
    }
    if (window) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT ||
                (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE))
                live = false;
            if (!replaying) event(e);
        }
        if (!replaying) {
            SDL_GetWindowSize(window, &windowWidth, &windowHeight);
            int mx, my;
            SDL_GetMouseState(&mx, &my);
            int logicalX = int(int64_t(mx) * width / std::max(1, windowWidth));
            int logicalY = int(int64_t(my) * height / std::max(1, windowHeight));
            if (SDL_GetRelativeMouseMode()) {
                x = logicalX;
                y = logicalY;
                SDL_GetRelativeMouseState(&mx, &my);
                dx += mx;
                dy += my;
            } else
                pointer(logicalX, logicalY);
            if (!paused && (!devices.empty() || !pads.empty())) {
                std::map<int, Pad> next;
                for (size_t i = 0; i < devices.size(); ++i) {
                    auto& pad = next[int(i)];
                    auto* device = devices[i].controller;
                    for (int j = 0; j < SDL_CONTROLLER_BUTTON_MAX; ++j)
                        pad.buttons[j] =
                            SDL_GameControllerGetButton(device, SDL_GameControllerButton(j));
                    for (int j = 0; j < SDL_CONTROLLER_AXIS_MAX; ++j) {
                        double value = SDL_GameControllerGetAxis(device, SDL_GameControllerAxis(j));
                        pad.axes[j] = value / (value < 0 ? 32768. : 32767.);
                    }
                }
                setPads(next);
            }
        }
    }
    if (auto it = replay.find(tick); it != replay.end()) {
        auto& s = it->second;
        for (auto& k : s.keys)
            if (!keys.contains(k)) hit.insert(k);
        for (auto& k : keys)
            if (!s.keys.contains(k)) up.insert(k);
        keys = s.keys;
        setPads(s.pads);
        text = s.text;
        wheelX = s.wheelX;
        wheelY = s.wheelY;
        if (s.pause) paused = *s.pause;
        if (s.resize) {
            windowWidth = s.resize->x;
            windowHeight = s.resize->y;
        }
        if (s.pointer) pointer(s.pointer->x, s.pointer->y);
    }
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
