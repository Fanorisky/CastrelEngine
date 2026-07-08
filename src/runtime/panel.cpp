#include "panel.hpp"
#include "font.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <span>
#include <stdexcept>

namespace rook {
namespace {
constexpr uint32_t back = 0x0d1018, line1 = 0x2a3042, ink = 0xe6e9f2, dim = 0x8b93a8,
                   accent = 0xffc766;
constexpr int bar = 14, letter = 6;
constexpr const char* buttons[]{"COPY", "RESET", "X"};
constexpr size_t mouse = 2 * Input::MaxTouches;

std::string number(double value) {
    char text[32];
    SDL_snprintf(text, sizeof text, "%.4f", value);
    std::string result = text;
    while (result.back() == '0')
        result.pop_back();
    if (result.back() == '.') result.pop_back();
    return result == "-0" ? "0" : result;
}
std::string color(double value) {
    char text[16];
    SDL_snprintf(text, sizeof text, "0x%06x", unsigned(value) & 0xffffff);
    return text;
}
std::string literal(const std::string& name) {
    std::string result = "\"";
    for (const char c : name) {
        if (c == '"' || c == '\\' || c == '$') result += '\\';
        result += c;
    }
    return result + '"';
}
size_t letters(const std::string& text) {
    return size_t(std::ranges::count_if(text, [](char c) { return (c & 0xc0) != 0x80; }));
}
} // namespace

std::vector<Panel::Value>& Panel::values() {
    static std::vector<Value> all;
    return all;
}

double Panel::tune(int64_t kind, const std::string& name, double value, double low, double high) {
    if (kind < Float || kind > Color) throw std::runtime_error("invalid kind of value");
    if (!(low < high)) throw std::runtime_error("debug.tune: the range of '" + name + "' is empty");
    if (!enabled) return value;
    auto& all = values();
    auto it = std::ranges::find(all, name, &Value::name);
    if (it == all.end()) {
        all.push_back({name, Kind(kind), value, value, low, high});
        return value;
    }
    // A new value in the code wins over the panel.
    if (it->kind != kind || it->code != value) it->code = it->now = value;
    it->kind = Kind(kind);
    it->low = low;
    it->high = high;
    return it->now;
}
bool Panel::command(const std::string& name) {
    if (!enabled) return false;
    if (name.empty() || name.find_first_of(" \t\"") != name.npos)
        throw std::runtime_error("debug.command: a name is one word");
    if (std::ranges::find(commands, name) == commands.end()) commands.push_back(name);
    if (pending != name) return false;
    pending.clear();
    return true;
}
void Panel::reply(const std::string& text) {
    if (enabled) say(text);
}
void Panel::say(std::string text) {
    std::cerr << text << std::endl;
    log.push_back(std::move(text));
    if (log.size() > 3) log.pop_front();
}

// Everything is measured in units, which grow with the canvas.
Panel::Area Panel::area() const {
    const double w = std::min(width, 160 * unit);
    return {width - w, 0, w, double(height)};
}
Panel::Area Panel::button(int index) const {
    const auto a = area();
    double right = a.x + a.w;
    for (int i = 2;; --i) {
        const double w = (std::string_view(buttons[i]).size() * letter + 8) * unit;
        right -= w;
        if (i == index) return {right, 0, w, double(bar * unit)};
    }
}
Panel::Area Panel::prompt() const {
    const auto a = area();
    return {a.x, double(bar * unit), a.w, commands.empty() ? 0. : double(bar * unit)};
}
std::vector<std::string> Panel::suggestions() const {
    std::vector<std::string> result;
    if (!focused || line.find(' ') != line.npos) return result;
    for (auto& name : commands)
        if (name.starts_with(line) && name != line && result.size() < 4) result.push_back(name);
    return result;
}
Panel::Area Panel::chip(size_t index) const {
    const auto a = area();
    double x = a.x + 4 * unit;
    const auto names = suggestions();
    for (size_t i = 0;; ++i) {
        const double w = double(letters(names[i]) * letter + 6) * unit;
        if (i == index) return {x, double(2 * bar * unit), w, double(bar * unit)};
        x += w + 3 * unit;
    }
}
Panel::Area Panel::list() const {
    const auto a = area(), p = prompt();
    double y = p.y + p.h;
    if (!suggestions().empty()) y += bar * unit;
    y += double(log.size()) * 9 * unit + (log.empty() ? 0 : 3 * unit);
    return {a.x, y, a.w, std::max(0., a.h - y)};
}
double Panel::rowHeight(const Value& value) {
    return value.kind == Bool ? 16 : value.kind == Color ? 44 : 22;
}

void Panel::focus(Input& input, bool on) {
    if (on && !focused) {
        hadText = input.textActive();
        recalled = history.size();
    }
    if (on) {
        input.textInput(true);
        const auto p = prompt();
        input.textArea({float(p.x), float(p.y), float(p.w), float(p.h)}, 0, width, height);
    } else if (focused && !hadText) {
        input.textInput(false);
    }
    focused = on;
}
void Panel::toggle(Input& input) {
    if (!open && values().empty() && commands.empty()) return;
    open = !open;
    drag = {};
    if (!open) focus(input, false);
}

void Panel::run() {
    std::vector<std::string> next;
    bool inside = false, word = false;
    for (const char c : line) {
        if (c == '"') {
            inside = !inside;
            word = true;
            if (inside) next.emplace_back();
        } else if (c == ' ' && !inside) {
            word = false;
        } else {
            if (!word) next.emplace_back();
            word = true;
            next.back() += c;
        }
    }
    if (next.empty()) return;
    if (history.empty() || history.back() != line) history.push_back(line);
    recalled = history.size();
    line.clear();
    const auto name = next.front();
    if (std::ranges::find(commands, name) == commands.end()) return say("No command: " + name);
    words.clear();
    for (size_t i = 1; i < next.size(); ++i)
        words += next[i] + "\n";
    pending = name;
    pendingSince = tick;
}
void Panel::type(Input& input, const std::function<bool(const char*)>& pressed) {
    for (const char c : input.text)
        if (uint8_t(c) >= 32 && line.size() < 200) line += c;
    backspace = input.keys.contains("backspace") ? backspace + 1 : 0;
    if (pressed("backspace") || (backspace > 24 && backspace % 3 == 0)) {
        while (!line.empty() && (line.back() & 0xc0) == 0x80)
            line.pop_back();
        if (!line.empty()) line.pop_back();
    }
    if (pressed("up") && recalled > 0) line = history[--recalled];
    if (pressed("down") && recalled < history.size())
        line = ++recalled < history.size() ? history[recalled] : "";
    if (pressed("tab"))
        if (const auto names = suggestions(); !names.empty()) line = names.front() + " ";
    if (pressed("enter")) run();
    if (pressed("escape")) focus(input, false);
}

void Panel::copyValues() {
    std::string code;
    for (auto& v : values()) {
        if (!v.changed()) continue;
        static constexpr const char* names[]{"tune", "tuneInt", "tuneBool", "tuneColor"};
        code += std::string("debug.") + names[v.kind] + "(" + literal(v.name) + ", ";
        if (v.kind == Color)
            code += color(v.now);
        else if (v.kind == Bool)
            code += v.now != 0 ? "true" : "false";
        else
            code += number(v.now) + ", " + number(v.low) + ", " + number(v.high);
        code += ")\n";
    }
    if (code.empty()) return say("Nothing changed");
    // The terminal shows them too, for a game on a phone.
    std::cerr << code << std::flush;
    log.push_back(copy(code.c_str()) ? "Copied" : "See the terminal");
    if (log.size() > 3) log.pop_front();
}
void Panel::begin(Input& input, int contact, double x, double y) {
    for (int i = 0; i < 3; ++i) {
        if (!button(i).holds(x, y)) continue;
        if (i == 0) copyValues();
        if (i == 1)
            for (auto& v : values())
                v.now = v.code;
        if (i == 2) toggle(input);
        return;
    }
    if (prompt().holds(x, y)) return focus(input, true);
    const auto names = suggestions();
    for (size_t i = 0; i < names.size(); ++i)
        if (chip(i).holds(x, y)) {
            line = names[i] + " ";
            return;
        }
    focus(input, false);
    const auto rows = list();
    if (!rows.holds(x, y)) return;
    drag = {contact, "", 0, y, scroll, false};
    double top = rows.y - scroll;
    for (auto& v : values()) {
        const double bottom = top + rowHeight(v) * unit, at = (y - top) / unit;
        if (y >= top && y < bottom) {
            if (at < 11 && v.kind != Bool && v.changed() && x > rows.x + rows.w / 2) {
                v.now = v.code;
            } else if (at >= 11 || v.kind == Bool) {
                drag.value = v.name;
                drag.channel = v.kind == Color ? std::clamp(int(at - 11) / 11, 0, 2) : 0;
                if (v.kind != Bool) slide(x);
            }
            return;
        }
        top = bottom;
    }
}
void Panel::slide(double x) {
    const auto it = std::ranges::find(values(), drag.value, &Value::name);
    if (it == values().end() || it->kind == Bool) return;
    const auto a = area();
    const double t = std::clamp((x - a.x - 6 * unit) / (a.w - 12 * unit), 0., 1.);
    if (it->kind == Color) {
        const int shift = 16 - 8 * drag.channel;
        const auto rgb = uint32_t(it->now);
        it->now = (rgb & ~(255u << shift)) | uint32_t(std::lround(t * 255)) << shift;
        return;
    }
    const double range = it->high - it->low;
    const double step = it->kind == Int ? 1 : std::pow(10, std::floor(std::log10(range / 100)));
    it->now = std::clamp(std::round((it->low + t * range) / step) * step, it->low, it->high);
    // Keeps 0.3 from becoming 0.30000000000000004, which the copied code would not match.
    if (it->kind == Float) it->now = std::strtod(number(it->now).c_str(), nullptr);
}
void Panel::move(double x, double y) {
    if (std::abs(y - drag.from) > 4 * unit) drag.moved = true;
    if (!drag.value.empty()) return slide(x);
    double total = 0;
    for (auto& v : values())
        total += rowHeight(v) * unit;
    scroll = std::clamp(drag.scroll + drag.from - y, 0., std::max(0., total - list().h));
}

void Panel::update(Input& input, int w, int h, bool again) {
    if (!enabled) return;
    ++tick;
    width = w;
    height = h;
    unit = std::max(1, std::min(w, h) / 240);
    if (!pending.empty() && tick - pendingSince > 120) {
        say(std::exchange(pending, {}) + " did not run: call debug.command in update");
    }
    const auto old = std::exchange(seen, input.hit);
    const auto pressed = [&](const char* key) {
        return input.hit.contains(key) && !(again && old.contains(key));
    };
    if (!again) {
        typed = wheeled = false;
        for (auto& c : contacts)
            if (std::exchange(c.ended, false)) c.claimed = false;
    }
    if (pressed("f1")) toggle(input);
    typed |= focused;

    int held = 0;
    const auto follow = [&](size_t slot, bool down, bool tap, double x, double y) {
        auto& c = contacts[slot];
        const bool began = !c.held && (down || (tap && !c.tapped));
        c.tapped = tap;
        if (began) {
            c.startX = x;
            c.startY = y;
            c.since = tick;
            c.ended = false;
            c.claimed = open && area().holds(x, y);
            if (c.claimed) begin(input, int(slot), x, y);
        } else if (c.held && drag.contact == int(slot)) {
            move(x, y);
        }
        if ((c.held || began) && !down) {
            c.ended = true;
            if (drag.contact == int(slot)) {
                const auto it = std::ranges::find(values(), drag.value, &Value::name);
                if (it != values().end() && it->kind == Bool && !drag.moved) it->now = it->now == 0;
                drag = {};
            }
        }
        c.held = down;
        if (down && slot != mouse) {
            ++held;
            // Fingers that move or rest are playing.
            if (std::hypot(x - c.startX, y - c.startY) > 20 * unit || tick - c.since > 30)
                tapping = false;
        }
    };
    const int before = int(std::ranges::count_if(std::span(contacts).first(mouse), &Contact::held));
    for (size_t i = 0; i < input.touches.size(); ++i) {
        auto& t = input.touches[i];
        follow(i, t.held, t.pressed, t.position.x, t.position.y);
    }
    if (held && !before) {
        tapping = true;
        three = false;
    }
    if (held > 3) tapping = false;
    three |= held == 3;
    if (!held && before && std::exchange(tapping, false) && three) toggle(input);
    // A finger also moves the mouse, which would count twice.
    if (!input.touchMouse)
        follow(mouse, input.keys.contains("mouse1"), pressed("mouse1"), input.x, input.y);

    if (open && input.wheelY && area().holds(input.x, input.y) && !again) {
        wheeled = true;
        drag = {-1, "", 0, 0, scroll, false};
        move(0, input.wheelY * 22. * unit);
        drag = {};
    }
    if (focused) {
        typed = true;
        if (!again) type(input, pressed);
    }
    std::erase_if(own,
                  [&](auto& key) { return !input.keys.contains(key) && !input.up.contains(key); });
    if (typed) own.insert(input.keys.begin(), input.keys.end());
}
bool Panel::blocks(const Input& input, const std::string& key) const {
    if (!enabled) return false;
    if (key == "f1") return open || !values().empty() || !commands.empty();
    if (key == "mouse1")
        return contacts[mouse].claimed ||
               (input.touchMouse && std::ranges::any_of(contacts, &Contact::claimed));
    return !key.starts_with("mouse") && (typed || own.contains(key));
}

void Panel::draw(castrel::Canvas& canvas) const {
    if (!open) return;
    const double u = unit;
    const auto fill = [&](Area a, uint32_t rgb, double alpha = 1, double radius = 0) {
        canvas.rect(a.x, a.y, a.w, a.h, radius, rgb, alpha);
    };
    const auto write = [&](const std::string& text, double x, double y, uint32_t rgb,
                           double right) {
        for (const char c : text) {
            if (x + letter * u > right) return;
            for (const auto& b : glyphBoxes(uint8_t(c)))
                canvas.rect(x + u * b.x, y + u * b.y, u * b.w, u * b.h, 0, rgb, 1);
            x += letter * u;
        }
    };
    const auto a = area(), rows = list();
    const double end = a.x + a.w - 3 * u;
    fill(a, back, 0.9);
    double y = rows.y - scroll;
    canvas.push();
    canvas.clip(rows.x, rows.y, rows.w, rows.h);
    const auto track = [&](double t, double at, uint32_t rgb) {
        const double left = a.x + 6 * u, size = a.w - 12 * u;
        fill({left, at + 3 * u, size, 2 * u}, line1);
        fill({left, at + 3 * u, size * t, 2 * u}, rgb);
        fill({left + size * t - 2.5 * u, at, 5 * u, 8 * u}, rgb, 1, u);
    };
    for (auto& v : values()) {
        const double h = rowHeight(v) * u;
        if (y + h > rows.y && y < rows.y + rows.h) {
            const auto shown = v.kind == Bool    ? std::string(v.now != 0 ? "ON" : "OFF")
                               : v.kind == Color ? color(v.now)
                                                 : number(v.now);
            const double at = end - double(shown.size()) * letter * u;
            const double text = y + (v.kind == Bool ? 5 : 2) * u;
            write(v.name, a.x + 4 * u, text, ink, at - 3 * u);
            write(shown, at, text, v.changed() ? accent : dim, end + u);
            const uint32_t knob = v.changed() ? accent : 0x9aa6c4;
            if (v.kind == Color) {
                fill({at - 10 * u, y + 2 * u, 7 * u, 7 * u}, uint32_t(v.now));
                for (int i = 0; i < 3; ++i)
                    track((uint32_t(v.now) >> (16 - 8 * i) & 255) / 255., y + (12 + 11 * i) * u,
                          std::array{0xff5d73u, 0x67d98bu, 0x6aa8ffu}[size_t(i)]);
            } else if (v.kind != Bool) {
                track(std::clamp((v.now - v.low) / (v.high - v.low), 0., 1.), y + 12 * u, knob);
            }
            fill({a.x, y + h - u, a.w, u}, line1, 0.5);
        }
        y += h;
    }
    canvas.pop();
    fill({a.x, 0, a.w, bar * u}, line1);
    write("DEBUG", a.x + 4 * u, 4 * u, accent, button(0).x);
    for (int i = 0; i < 3; ++i) {
        const auto b = button(i);
        write(buttons[i], b.x + 4 * u, 4 * u, ink, end + 3 * u);
    }
    if (commands.empty() && log.empty()) return;
    double at = bar * u;
    if (!commands.empty()) {
        const auto p = prompt();
        fill({p.x + 2 * u, p.y + 2 * u, p.w - 4 * u, p.h - 3 * u}, focused ? 0x1d2538 : 0x141926, 1,
             u);
        const size_t room = size_t(std::max(1., (p.w - 20 * u) / (letter * u)));
        const auto shown = line.size() > room ? line.substr(line.size() - room) : line;
        const bool empty = !focused && line.empty();
        write(empty ? "> command" : "> " + shown + (focused ? "_" : ""), p.x + 5 * u, p.y + 4 * u,
              empty ? dim : ink, end);
        at = p.y + p.h;
        const auto names = suggestions();
        for (size_t i = 0; i < names.size(); ++i) {
            const auto b = chip(i);
            fill({b.x, b.y + u, b.w, b.h - 3 * u}, line1, 1, 2 * u);
            write(names[i], b.x + 3 * u, b.y + 3 * u, accent, end);
        }
        if (!names.empty()) at += bar * u;
    }
    for (auto& entry : log) {
        write(entry, a.x + 4 * u, at + 2 * u, dim, end);
        at += 9 * u;
    }
}
} // namespace rook
