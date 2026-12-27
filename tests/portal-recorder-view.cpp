#include "shortcutrecorderview.h"
#include "accelerators/accelerator.h"

#include <cassert>
#include <iostream>
#include <type_traits>

namespace ui = cutefish::ui;
namespace acc = cutefish::accelerators;

static_assert(
    uint32_t(ui::ShiftModifier) ==
    uint32_t(acc::ShiftDown));

static_assert(
    uint32_t(ui::ControlModifier) ==
    uint32_t(acc::ControlDown));

static_assert(
    uint32_t(ui::AltModifier) ==
    uint32_t(acc::AltDown));

static_assert(
    uint32_t(ui::SuperModifier) ==
    uint32_t(acc::MetaDown));

static_assert(
    std::is_base_of_v<ui::View, ShortcutRecorderView>);

static_assert(
    !std::is_abstract_v<ShortcutRecorderView>);

int main()
{
    std::cout << "PASS: native View compatibility\n";
    std::cout << "PASS: Shift modifier ABI\n";
    std::cout << "PASS: Control modifier ABI\n";
    std::cout << "PASS: Alt modifier ABI\n";
    std::cout << "PASS: Super to Meta compatibility\n";

    ui::KeyEvent event{};

    event.keycode = KEY_M;
    event.modifiers =
        ui::ControlModifier | ui::ShiftModifier;
    event.repeat = false;

    ShortcutRecorder recorder;

    assert(recorder.start());

    assert(recorder.press(
        event.keycode,
        event.modifiers,
        event.repeat)
        == ShortcutRecorder::Result::Captured);

    const auto result = recorder.combination();

    assert(result);
    assert(result->keycode == KEY_M);
    assert(result->modifiers ==
           (acc::ControlDown | acc::ShiftDown));

    std::cout << "PASS: native keyboard event mapping\n";

    assert(recorder.start());

    event.keycode = KEY_1;
    event.modifiers = ui::SuperModifier;

    assert(recorder.press(
        event.keycode,
        event.modifiers,
        event.repeat)
        == ShortcutRecorder::Result::Captured);

    assert(recorder.combination()->modifiers ==
           acc::MetaDown);

    std::cout << "PASS: Command digit mapping\n";

    assert(recorder.start());

    event.repeat = true;

    assert(recorder.press(
        event.keycode,
        event.modifiers,
        event.repeat)
        == ShortcutRecorder::Result::Ignored);

    assert(recorder.recording());

    std::cout << "PASS: native repeat suppression\n";

    std::cout << "ALL RECORDER COMPATIBILITY TESTS PASSED\n";
}
