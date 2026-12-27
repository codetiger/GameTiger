#include <cassert>
#include <string>
#include <vector>
#include "input.h"

struct Event { int scan, down, dx, dy, buttons; };
struct Sink : x86::GuestInputSink {
    std::vector<Event> events;
    void key(uint8_t scan, bool pressed) override { events.push_back({scan, pressed, 0, 0, -1}); }
    void mouse(int8_t dx, int8_t dy, uint8_t buttons) override { events.push_back({-1, 0, dx, dy, buttons}); }
};

static std::string label(const x86::Input &input) { return input.selected().label; }

int main() {
    x86::Input input;
    Sink sink;
    // The mouse is only there if a program uses it
    input.setMouse(true, sink);
    input.show(x86::InputMode::Mouse, sink);
    input.update(x86::Right | x86::A | x86::B, 1, sink);
    assert(sink.events.size() == 1 && sink.events[0].dx == 1 && sink.events[0].buttons == 3);
    int moved = 0;
    for (int i = 2; i < 1000; ++i) input.update(x86::Down | x86::A, i, sink);
    for (const Event &event : sink.events) moved += event.dy;
    assert(moved > 150 && moved < 300 && sink.events.back().buttons == 1);
    input.update(x86::Start | x86::A, 1000, sink);
    assert(input.isZoomed());
    input.update(x86::Select, 1001, sink);
    assert(input.mode() == x86::InputMode::Direct && sink.events.back().buttons == 0);
    input.update(0, 1002, sink);
    input.update(x86::Select, 1003, sink);
    assert(input.mode() == x86::InputMode::Keyboard);
    input.update(0, 2003, sink);
    input.update(x86::A, 2004, sink);
    assert(sink.events.back().scan == 0x22 && sink.events.back().down == 1);
    input.update(0, 2005, sink);
    assert(sink.events.back().scan == 0x22 && sink.events.back().down == 0);
    input.update(x86::Down, 2006, sink);
    assert(label(input) == "b");
    input.update(0, 2007, sink);
    input.update(x86::B | x86::Start, 2008, sink);
    // The first key is released before the second one
    assert(sink.events[sink.events.size() - 2].scan == 0x0e && sink.events[sink.events.size() - 2].down == 0);
    assert(sink.events.back().scan == 0x1c && sink.events.back().down == 1);
    input.update(x86::B | x86::Start | x86::Select, 2009, sink);
    assert(input.mode() == x86::InputMode::Mouse);
    assert(sink.events.back().scan == 0x1c && sink.events.back().down == 0);
    input.setMouse(false, sink);
    assert(input.mode() == x86::InputMode::Keyboard);

    // A held key repeats, and control only stays for one key
    x86::Input keyboard;
    auto press = [&](uint8_t button, uint32_t time) { keyboard.update(button, time, sink); keyboard.update(0, time + 1, sink); };
    for (int i = 0; i < 5; ++i) press(x86::Left, i * 10);
    assert(label(keyboard) == "Ctrl");
    sink.events.clear();
    press(x86::A, 200);
    assert(keyboard.isActive(keyboard.selected()) && sink.events.size() == 1 && sink.events[0].scan == 0x1d);
    const x86::Key &control = keyboard.selected();
    for (int i = 0; i < 5; ++i) press(x86::Right, 210 + i * 10); // Back to G
    keyboard.update(x86::A, 1000, sink);
    keyboard.update(x86::A, 1100, sink);
    assert(sink.events.size() == 2 && sink.events[1].scan == 0x22);
    keyboard.update(x86::A, 1500, sink);
    keyboard.update(x86::A, 1600, sink);
    assert(sink.events.size() == 4 && sink.events[3].scan == 0x22 && sink.events[3].down);
    keyboard.update(0, 1610, sink);
    assert(sink.events.size() == 6 && !sink.events[4].down && sink.events[5].scan == 0x1d && !sink.events[5].down && !keyboard.isActive(control));

    // FN changes the upper keys, and is off again after one of them
    x86::Input function;
    auto tap = [&](uint8_t button, uint32_t time) { function.update(button, time, sink); function.update(0, time + 1, sink); };
    tap(x86::Down, 0);
    tap(x86::Down, 10);
    assert(label(function) == "Space");
    tap(x86::Left, 20);
    tap(x86::Left, 30);
    assert(label(function) == "Fn");
    sink.events.clear();
    tap(x86::A, 100);
    assert(function.isActive(function.selected()) && sink.events.empty());
    tap(x86::Down, 110); // Around the end
    tap(x86::Down, 120);
    for (int i = 0; i < 2; ++i) tap(x86::Right, 130 + i * 10);
    assert(label(function) == "F8");
    tap(x86::A, 220);
    assert(sink.events.size() == 2 && sink.events[0].scan == 0x42 && label(function) == "r"); // The same place

    // All rows have the same width. The selection reaches each key, and comes back over the ends.
    for (int isFunction = 0; isFunction < 2; ++isFunction) {
        x86::Input all;
        auto go = [&](uint8_t button) { all.update(button, 0, sink); all.update(0, 0, sink); };
        if (isFunction) { go(x86::Down); go(x86::Down); go(x86::Left); go(x86::Left); go(x86::A); go(x86::Up); go(x86::Up); }
        for (int row = 0; row < x86::Input::kRows; ++row) {
            const x86::Key *keys;
            const int count = all.keys(row, keys);
            int width = 0;
            for (int i = 0; i < count; ++i) width += keys[i].width;
            assert(width == x86::Input::kRowWidth);
        }
        for (int row = 0; row < x86::Input::kRows; ++row, go(x86::Down)) {
            const x86::Key *keys;
            const int count = all.keys((row + 2) % x86::Input::kRows, keys);
            const x86::Key *start = &all.selected();
            assert(start >= keys && start < keys + count);
            for (int i = 1; i <= count; ++i) {
                go(x86::Right);
                assert(&all.selected() == keys + (start - keys + i) % count);
            }
            go(x86::Left);
            assert(&all.selected() == keys + (start - keys + count - 1) % count);
            go(x86::Right);
        }
    }
    // The column stays on the way over the space bar
    x86::Input straight;
    straight.update(x86::Left, 0, sink);
    for (int i = 0; i < 5; ++i) { straight.update(0, 0, sink); straight.update(x86::Down, 0, sink); }
    assert(label(straight) == "f");

    // Without the keyboard, the buttons are keys
    press(x86::Select, 2000);
    assert(keyboard.mode() == x86::InputMode::Direct);
    press(x86::Up, 2010);
    assert(sink.events.back().scan == 0x48 && !sink.events.back().down);
}
