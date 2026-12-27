#include "shortcutrecorder.h"

#include <cassert>
#include <iostream>

int main()
{
    using Recorder = ShortcutRecorder;
    using State = Recorder::State;
    using Result = Recorder::Result;

    Recorder recorder;

    assert(recorder.state() == State::Idle);
    assert(!recorder.combination());
    assert(!recorder.recording());

    std::cout << "PASS: initial state\n";

    assert(recorder.press(KEY_M, 3, false)
           == Result::Ignored);

    std::cout << "PASS: idle input ignored\n";

    assert(recorder.start());
    assert(recorder.recording());
    assert(!recorder.start());

    std::cout << "PASS: duplicate recording rejected\n";

    assert(recorder.press(KEY_LEFTCTRL, 0, false)
           == Result::Waiting);

    assert(recorder.press(KEY_LEFTSHIFT, 2, false)
           == Result::Waiting);

    assert(recorder.recording());

    std::cout << "PASS: modifier-only input ignored\n";

    assert(recorder.press(KEY_M, 3, true)
           == Result::Ignored);

    assert(!recorder.combination());

    std::cout << "PASS: repeat suppressed\n";

    assert(recorder.press(KEY_M, 3, false)
           == Result::Captured);

    assert(recorder.state() == State::Captured);
    assert(recorder.combination());
    assert(recorder.combination()->keycode == KEY_M);
    assert(recorder.combination()->modifiers == 3);

    std::cout << "PASS: Ctrl Shift M captured\n";

    assert(recorder.press(KEY_N, 3, false)
           == Result::Ignored);

    assert(recorder.combination()->keycode == KEY_M);

    std::cout << "PASS: captured value preserved\n";

    assert(recorder.start());
    assert(!recorder.combination());

    assert(recorder.press(KEY_LEFTMETA, 0, false)
           == Result::Waiting);

    assert(recorder.press(KEY_M, 8, false)
           == Result::Captured);

    assert(recorder.combination()->modifiers == 8);

    std::cout << "PASS: Meta combination captured\n";

    assert(recorder.start());

    assert(recorder.press(KEY_1, 4, false)
           == Result::Captured);

    assert(recorder.combination()->keycode == KEY_1);

    std::cout << "PASS: Alt digit captured\n";

    assert(recorder.start());

    assert(recorder.press(KEY_ESC, 0, false)
           == Result::Cancelled);

    assert(recorder.state() == State::Cancelled);
    assert(!recorder.combination());

    std::cout << "PASS: Escape cancellation\n";

    assert(recorder.start());

    assert(recorder.press(KEY_ESC, 2, false)
           == Result::Captured);

    std::cout << "PASS: modified Escape forwarded for validation\n";

    assert(recorder.start());

    assert(recorder.press(0, 2, false)
           == Result::Invalid);

    assert(recorder.press(KEY_MAX + 1, 2, false)
           == Result::Invalid);

    assert(recorder.press(KEY_M, 16, false)
           == Result::Invalid);

    assert(recorder.recording());
    assert(!recorder.combination());

    std::cout << "PASS: invalid input rejected\n";

    assert(recorder.focusLost());
    assert(!recorder.recording());
    assert(!recorder.combination());
    assert(!recorder.focusLost());

    std::cout << "PASS: focus loss cancellation\n";

    assert(recorder.start());

    assert(recorder.press(KEY_F12, 0, false)
           == Result::Captured);

    assert(recorder.combination()->keycode == KEY_F12);

    std::cout << "PASS: function key captured\n";

    recorder.reset();

    assert(recorder.state() == State::Idle);
    assert(!recorder.combination());

    std::cout << "PASS: recorder reset\n";

    for (int i = 0; i < 10000; ++i) {
        assert(recorder.start());

        assert(recorder.press(KEY_M, 3, false)
               == Result::Captured);

        recorder.reset();

        assert(recorder.start());
        assert(recorder.cancel());
    }

    std::cout << "PASS: 10000 recording cycles\n";
    std::cout << "ALL SHORTCUT RECORDER TESTS PASSED\n";
}
