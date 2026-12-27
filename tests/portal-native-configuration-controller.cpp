#include "shortcutconfigurationcontroller.h"

#include "base/dbus.h"
#include "base/event_loop.h"

#include <cassert>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace cutefish;

using Controller = ShortcutConfigurationController;
using Status = Controller::Status;
using Draft = Controller::Draft;

struct Scenario {
    std::size_t index;
    uint32_t keycode;
    uint32_t modifiers;
    Status expected;
    std::string name;
};

int main(int argc, char **argv)
{
    if (argc != 2)
        return 1;

    const std::string owner = argv[1];

    base::EventLoop loop;

    auto *bus = base::dbus::Connection::session(&loop);

    if (!bus)
        return 1;

    const Draft::Entries entries{
        {"mute", "Toggle Mute", std::nullopt},
        {"ptt", "Push to Talk", std::nullopt}
    };

    Controller controller(bus);

    assert(controller.begin(owner, entries));

    std::cout << "PASS: native controller initialized\n";

    int cancelledCallbacks = 0;

    assert(controller.validate(
        0, 50, 3,
        [&](Status) {
            ++cancelledCallbacks;
        }));

    assert(controller.busy());

    controller.cancelValidation();

    assert(!controller.busy());
    assert(controller.active());
    assert(!controller.draft().assignment(0));

    std::cout << "PASS: pending validation cancelled\n";

    {
        auto temporary =
            std::make_unique<Controller>(bus);

        assert(temporary->begin(owner, entries));

        assert(temporary->validate(
            0, 50, 3,
            [&](Status) {
                ++cancelledCallbacks;
            }));

        temporary.reset();
    }

    std::cout << "PASS: pending controller destroyed\n";

    const std::vector<Scenario> scenarios{
        {0, 50, 3, Status::Assigned,
            "initial shortcut assigned"},

        {1, 50, 3, Status::Conflict,
            "duplicate shortcut rejected"},

        {1, 2, 4, Status::Assigned,
            "second shortcut assigned"},

        {0, 51, 2, Status::Rejected,
            "mismatched keycode rejected"},

        {0, 52, 2, Status::Rejected,
            "mismatched label rejected"},

        {0, 53, 2, Status::Rejected,
            "authorization failure handled"},

        {0, 54, 2, Status::Rejected,
            "malformed snapshot rejected"},

        {0, 57, 8, Status::Rejected,
            "reserved shortcut rejected"},

        {0, 50, 8, Status::Assigned,
            "shortcut replacement successful"},

        {1, 50, 8, Status::Conflict,
            "replacement conflict rejected"}
    };

    std::size_t index = 0;

    std::function<void()> next;

    next = [&] {
        if (index == scenarios.size()) {
            loop.quit();
            return;
        }

        const auto scenario = scenarios[index];

        assert(!controller.busy());

        const bool queued = controller.validate(
            scenario.index,
            scenario.keycode,
            scenario.modifiers,
            [&, scenario](Status status) {
                assert(status == scenario.expected);
                assert(!controller.busy());

                const auto &draft = controller.draft();

                if (index == 1) {
                    assert(!draft.assignment(1));
                    assert(!controller.complete());
                }

                if (index >= 2) {
                    assert(controller.complete());
                    assert(controller.build());

                    assert(draft.assignment(0));
                    assert(draft.assignment(1));
                }

                if (index >= 3 && index <= 7) {
                    assert(draft.assignment(0)->keycode == 50);
                    assert(draft.assignment(0)->modifiers == 3);
                }

                if (index == 9) {
                    assert(draft.assignment(1)->keycode == 2);
                    assert(draft.assignment(1)->modifiers == 4);
                }

                std::cout << "PASS: " << scenario.name
                          << std::endl;

                ++index;
                next();
            });

        assert(queued);
        assert(controller.busy());

        assert(!controller.build());

        assert(!controller.validate(
            0, 50, 3,
            [](Status) {
                assert(false);
            }));
    };

    next();

    const int result = loop.run();

    assert(index == scenarios.size());
    assert(cancelledCallbacks == 0);

    std::cout << "PASS: stale callbacks suppressed\n";

    assert(controller.complete());

    const auto batch = controller.build();

    assert(batch);
    assert(batch->sealed());
    assert(batch->size() == 2);

    assert(batch->item(0)->entry.id == "mute");
    assert(batch->item(0)->entry.keyLabel == "Command + M");

    assert(batch->item(1)->entry.id == "ptt");
    assert(batch->item(1)->entry.keyLabel == "Alt + 1");

    std::cout << "PASS: final approval batch verified\n";

    std::cout << "\n=== APPROVAL PREVIEW ===\n"
              << batch->summary()
              << "\n=== END PREVIEW ===\n";

    controller.cancel();

    assert(!controller.active());
    assert(!controller.busy());
    assert(!controller.build());

    std::cout << "PASS: final cleanup\n";

    std::cout
        << "ALL NATIVE CONFIGURATION CONTROLLER TESTS PASSED"
        << std::endl;

    return result;
}
