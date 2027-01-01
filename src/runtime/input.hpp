#pragma once
#include "embed.hpp"
#include "trail.hpp"
#include "viewport.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace rook {
std::string keyName(std::string name);
// Whether some key or mouse button has this name.
bool knownKey(const std::string& name);

class Input {
    using Keys = std::set<std::string>;
    struct Pad {
        std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
        std::array<double, SDL_GAMEPAD_AXIS_COUNT> axes{};
    };
    struct Snapshot {
        Keys keys;
        std::map<int, Pad> pads;
        std::optional<SDL_Point> pointer, resize;
        int wheelX = 0, wheelY = 0;
        std::optional<bool> pause;
        std::string text, composing;
        std::vector<std::string> dropped;
        std::map<int, SDL_Point> touches;
        std::optional<std::array<double, 3>> pull;
        std::vector<std::pair<std::string, std::string>> messages;
        int keyboard = 0;
    };
    struct Device {
        SDL_JoystickID id;
        SDL_Gamepad* controller;
    };
    std::map<uint64_t, Snapshot> replay;
    std::vector<Device> devices;
    std::map<int, Pad> pads;
    std::map<int, Pad> pressed, released;
    // The step in which a held key or button went down.
    std::map<std::string, uint64_t> since;
    std::map<std::pair<int, int>, uint64_t> padSince;
    uint64_t step = 0;
    // An open dialog keeps Back on Android for a moment and renews that in every step.
    int backHeld = 0;
    bool backTrapped = false;
    void applyBack();
    bool initialized = false, replaying = false, relativeMode = false;
    bool watching = false, backgrounded = false;
    // SDL sends application lifecycle events directly to watchers, sometimes
    // from a platform thread. Apply transitions to game state in poll().
    enum Lifecycle : unsigned { Background = 1, Foreground = 2, SurfaceReset = 4 };
    std::atomic<unsigned> lifecycle{0};
    // X11 knows when a pointer moved, but SDL stamps the event when the game reads it.
    uint64_t movedAt = 0, serverStart = 0;
    static bool SDLCALL watchServer(void* user, XEvent* event);
    static bool SDLCALL watch(void* user, SDL_Event* event);
    void applyLifecycle();
    void pauseInput();
    void releaseAll();
    void readHost();
    SDL_FPoint hostPointer{};
    Trail mouseTrail;
    SDL_FPoint mouseRaw{}, mouseShown{};
    double hostX = 0, hostY = 0;
    bool hostFocus = false;
    void clearPresses();
    double relX = 0, relY = 0;
    static int buttonIndex(const std::string& name);
    static int axisIndex(const std::string& name);
    static void parse(Snapshot& state, std::string token);
    void addDevice(SDL_JoystickID id);
    void key(const std::string& name, bool down);
    void note(const std::string& key);
    void padButton(int index, int button, bool down);
    void setPads(const std::map<int, Pad>& next);
    void event(const SDL_Event& event);
    void pointer(int x, int y);
    void accumulateRelative(float rx, float ry);
    void touch(const SDL_TouchFingerEvent& finger, Uint32 type);
    void press(size_t slot, SDL_TouchID device, SDL_FingerID finger);
    void release(size_t slot);
    SDL_Window* textWindow = nullptr;
    bool textRequested = true, touchSeen = false;
    SDL_Sensor* accelerometer = nullptr;
    bool sensing = false, pullSeen = false;
    std::array<double, 3> lastPull{0, 1, 0};
    void openAccelerometer();
    const char* used = nullptr;

  public:
    explicit Input(const std::filesystem::path& path);
    ~Input();
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;
    void start();
    void poll(SDL_Window* window, int width, int height, uint64_t tick, bool& live,
              bool preserve = false);
    void clearEdges();
    void resetRelative();
    void updateMouse(int logicalX, int logicalY, bool relative, float relDX = 0, float relDY = 0);
    enum class Edge { Held, Press, Release };
    bool button(int64_t pad, const std::string& name, Edge edge) const;
    double axis(int64_t pad, const std::string& name) const;
    // One more than the highest number in use, so that a loop reaches every gamepad.
    int count() const;
    void trapBack(bool on);
    void holdBack();
    bool backTrap() const { return backTrapped || backHeld > 0; }
    bool connected(int64_t pad) const { return pad >= 0 && pad < 16 && pads.contains(int(pad)); }
    uint64_t heldSteps(const std::string& name) const;
    uint64_t heldSteps(int64_t pad, const std::string& name) const;
    static constexpr size_t MaxTouches = 10;
    struct Touch {
        SDL_TouchID device = 0;
        SDL_FingerID finger = 0;
        SDL_FPoint normal{}, normalStart{}, shown{}, position{}, start{};
        Trail trail;
        bool held = false, pressed = false, released = false, fresh = false;
        bool active() const { return held || released; }
    };
    // The program that shows the picture instead of a window, and whether it moves the pointer freely.
    embed::Guest* guest = nullptr;
    bool hostRelative = false;
    // Positions in window coordinates and the logical canvas. Mouse, touch and
    // the text input area all use this mapping.
    SDL_FPoint toCanvas(float windowX, float windowY, int width, int height) const;
    SDL_FPoint toWindow(float canvasX, float canvasY, int width, int height) const;
    void attach(SDL_Window* window);
    // Map the pointer and touches again after the canvas or its scale mode changed.
    void remap(SDL_Window* window, int width, int height);
    void textInput(bool active, int64_t kind = 0);
    bool textActive() const;
    // Android moves the picture until this area is above the keyboard.
    bool pans = true;
    void textArea(SDL_FRect area, float cursor, int width, int height);
    // Messages for game.android. A replay knows the names of its bridges from the start.
    std::map<std::string, std::deque<std::string>> messages;
    int touchCount() const;
    bool touchAvailable() const;
    // The force that things on the screen feel, in units of gravity. X points right, Y down
    // and Z into the screen.
    bool pullAvailable();
    std::array<double, 3> pull();
    // Released contacts keep a slot until their edge is read.
    std::array<Touch, 2 * MaxTouches> touches{};
    bool touchMouse = false;
    // The kind of device that the player used last.
    const char* lastDevice(bool mobile) const {
        return used ? used : mobile ? "touch" : "keyboard";
    }
    bool rumble(int64_t index, double low, double high, double seconds);
    Keys keys, hit, up;
    // Modifiers that were down when a key of this frame went down, even if both are up again.
    Keys modified;
    static constexpr const char* modifiers[] = {"shift", "ctrl", "alt", "gui"};
    bool holds(const std::string& modifier) const;
    bool modifier(const std::string& name) const;
    // The edits, with "\n" where Enter went down or without it.
    std::string typed(bool enter) const;
    // Presses that a dialog used in this step.
    Keys claimed;
    int x = 0, y = 0, dx = 0, dy = 0, wheelX = 0, wheelY = 0;
    float restX = 0, restY = 0;
    int windowWidth = 0, windowHeight = 0;
    // Output pixels per window unit.
    float density = 1;
    Scaling scaling;
    // What the display asks for, and the choice of the game on top of it.
    double displayScale = 1, zoom = 1;
    // The canvas for the current window. Only Expand and Window change the base size.
    SDL_Point canvasFor(int baseW, int baseH) const;
    bool suspended() const { return backgrounded; }
    // Handles a move to the background that polling has not seen yet.
    bool enteredBackground();
    bool paused = false, resumed = false, surfaceReset = false;
    std::string text;
    // The same text with \r where Backspace went down. Input methods replace a word that way at once.
    std::string edits;
    void type(std::string_view more);
    // What an input method still puts together, and where its cursor stands in letters.
    std::string composing;
    int composingAt = 0;
    // How much of the canvas the on-screen keyboard of a replay covers.
    int keyboard = 0;
    // A key, mouse button or "gamepad.NAME" that went down in this step, or nothing.
    std::string pressedSource() const;
    std::vector<std::string> dropped;
};
} // namespace rook
