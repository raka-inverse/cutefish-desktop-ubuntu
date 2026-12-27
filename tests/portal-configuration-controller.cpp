#include "shortcutconfigurationcontroller.h"

#include <cassert>
#include <iostream>
#include <type_traits>

using Controller = ShortcutConfigurationController;
using Draft = Controller::Draft;
using Result = Controller::Result;

static_assert(!std::is_copy_constructible_v<Controller>);
static_assert(!std::is_copy_assignable_v<Controller>);

int main()
{
    Controller controller(nullptr);

    const Draft::Entries entries{
        {"mute", "Toggle Mute", std::string("CTRL+SHIFT+m")},
        {"ptt", "Push to Talk", std::nullopt}
    };

    const Result mute{
        50, 3,
        "Ctrl + Shift + M",
        "v1:50:3:109:pc:Ctrl + Shift + M"
    };

    const Result ptt{
        57, 2,
        "Ctrl + Space",
        "v1:57:2:32:pc:Ctrl + Space"
    };

    assert(!controller.active());
    assert(!controller.busy());
    assert(!controller.complete());
    assert(!controller.build());

    std::cout << "PASS: initial state\n";

    assert(!controller.begin("", entries));

    assert(!controller.begin(
        "org.cutefish.Shortcuts1", entries));

    std::cout << "PASS: invalid owner rejected\n";

    assert(controller.begin(":1.42", entries));

    assert(controller.active());
    assert(controller.owner() == ":1.42");
    assert(controller.draft().size() == 2);

    std::cout << "PASS: configuration started\n";

    assert(!controller.begin(":1.99", entries));

    std::cout << "PASS: concurrent configuration rejected\n";

    assert(controller.assignResolved(0, mute));

    assert(!controller.complete());
    assert(!controller.build());

    std::cout << "PASS: partial assignment preserved\n";

    assert(!controller.assignResolved(1, mute));

    assert(controller.draft().assignment(0));
    assert(!controller.draft().assignment(1));

    std::cout << "PASS: duplicate shortcut rejected\n";

    assert(!controller.assignResolved(99, ptt));

    std::cout << "PASS: invalid index rejected\n";

    auto malformed = ptt;

    malformed.snapshot = "v1:50:2:32:pc:Ctrl + Space";

    assert(!controller.assignResolved(1, malformed));

    std::cout << "PASS: inconsistent snapshot rejected\n";

    int callbacks = 0;

    assert(!controller.validate(
        1, 57, 2,
        [&](auto) {
            ++callbacks;
        }));

    assert(callbacks == 0);
    assert(!controller.busy());

    std::cout << "PASS: missing D-Bus connection handled\n";

    assert(controller.assignResolved(1, ptt));

    assert(controller.complete());

    const auto batch = controller.build();

    assert(batch);
    assert(batch->sealed());
    assert(batch->size() == 2);

    std::cout << "PASS: approval batch generated\n";

    controller.cancelValidation();

    assert(controller.complete());
    assert(controller.build());

    std::cout << "PASS: validation cancellation preserves draft\n";

    controller.cancel();

    assert(!controller.active());
    assert(!controller.busy());
    assert(!controller.build());
    assert(controller.owner().empty());

    std::cout << "PASS: configuration cleanup\n";

    assert(batch->sealed());
    assert(batch->size() == 2);

    std::cout << "PASS: independent approval batch preserved\n";

    for (int i = 0; i < 10000; ++i) {
        assert(controller.begin(":1.42", entries));
        assert(controller.assignResolved(0, mute));
        assert(controller.assignResolved(1, ptt));
        assert(controller.build());

        controller.cancel();
    }

    std::cout << "PASS: 10000 controller cycles\n";

    std::cout << "ALL CONFIGURATION CONTROLLER TESTS PASSED\n";
}
