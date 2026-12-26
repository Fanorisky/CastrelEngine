#pragma once
#include "../graphics/canvas.hpp"
#include "input.hpp"
#include <deque>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace rook {
// The panel behind game.debug: values to tune and commands to type while the game runs.
class Panel {
  public:
    enum Kind { Float, Int, Bool, Color };

  private:
    struct Value {
        std::string name;
        Kind kind;
        double code, now, low, high;
        bool changed() const { return now != code; }
    };
    // Kept for the whole process, so values outlive a restart of the program.
    static std::vector<Value>& values();
    struct Contact {
        bool held = false, tapped = false, claimed = false, ended = false;
        double startX = 0, startY = 0;
        uint64_t since = 0;
    };
    struct Drag {
        int contact = -2;
        std::string value;
        int channel = 0;
        double from = 0, scroll = 0;
        bool moved = false;
    } drag;
    // The mouse comes after the fingers.
    std::array<Contact, 2 * Input::MaxTouches + 1> contacts{};
    std::vector<std::string> commands, history;
    std::deque<std::string> log;
    std::string pending, words, line;
    uint64_t pendingSince = 0, tick = 0;
    size_t recalled = 0;
    // Keys that went down while typing belong to the panel until they come up.
    std::set<std::string> seen, own;
    int backspace = 0, width = 0, height = 0, unit = 1;
    double scroll = 0;
    bool open = false, focused = false, typed = false, wheeled = false, hadText = false,
         tapping = false, three = false;
    std::function<bool(const char*)> copy;

    struct Area {
        double x, y, w, h;
        bool holds(double px, double py) const {
            return px >= x && py >= y && px < x + w && py < y + h;
        }
    };
    Area area() const;
    Area button(int index) const;
    Area prompt() const;
    Area chip(size_t index) const;
    Area list() const;
    static double rowHeight(const Value& value);
    std::vector<std::string> suggestions() const;
    void toggle(Input& input);
    void focus(Input& input, bool on);
    void type(Input& input, const std::function<bool(const char*)>& pressed);
    void run();
    void begin(Input& input, int contact, double x, double y);
    void move(double x, double y);
    void slide(double x);
    void copyValues();
    void say(std::string text);

  public:
    const bool enabled;
    Panel(bool enabled, std::function<bool(const char*)> copy)
        : copy(std::move(copy)), enabled(enabled) {}
    bool visible() const { return open; }
    double tune(int64_t kind, const std::string& name, double value, double low, double high);
    // True once after the player typed the command.
    bool command(const std::string& name);
    // The words after the command, each with a line break.
    const std::string& arguments() const { return words; }
    void reply(const std::string& text);
    // Reads new input. `again` means that the game has not seen the last edges yet.
    void update(Input& input, int width, int height, bool again);
    bool blocks(const Input& input, const std::string& key) const;
    bool blocksTouch(size_t slot) const { return contacts[slot].claimed; }
    bool blocksWheel() const { return wheeled; }
    bool blocksText() const { return typed; }
    void draw(castrel::Canvas& canvas) const;
};
} // namespace rook
