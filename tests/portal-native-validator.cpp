#include "recordedshortcutvalidator.h"

#include "base/dbus.h"
#include "base/event_loop.h"

#include <cassert>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

using namespace cutefish;

struct Scenario {
    uint32_t keycode;
    uint32_t modifiers;
    bool accepted;
    std::string label;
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

    RecordedShortcutValidator validator(bus);

    const std::vector<Scenario> scenarios{
        {50, 3, true, "Ctrl + Shift + M", "PC shortcut"},
        {50, 8, true, "Command + M", "Command shortcut"},
        {2, 4, true, "Alt + 1", "digit shortcut"},
        {51, 2, false, "", "mismatched keycode"},
        {52, 2, false, "", "mismatched label"},
        {53, 2, false, "", "D-Bus authorization error"},
        {54, 2, false, "", "truncated snapshot"},
        {57, 8, false, "", "shortcut conflict"},
        {50, 3, true, "Ctrl + Shift + M", "reuse after rejection"}
    };

    assert(!validator.validate(
        owner, 0, 3, [](auto) {
            assert(false);
        }));

    assert(!validator.validate(
        owner, 50, 16, [](auto) {
            assert(false);
        }));

    assert(!validator.validate(
        "org.cutefish.Shortcuts1",
        50, 3, [](auto) {
            assert(false);
        }));

    std::cout << "PASS: invalid requests rejected locally\n";

    std::size_t index = 0;

    std::function<void()> next;

    next = [&] {
        if (index == scenarios.size()) {
            loop.quit();
            return;
        }

        const auto scenario = scenarios[index];

        assert(!validator.busy());

        const bool queued = validator.validate(
            owner,
            scenario.keycode,
            scenario.modifiers,
            [&, scenario](auto result) {
                assert(!validator.busy());

                assert(bool(result) == scenario.accepted);

                if (result) {
                    assert(result->keycode == scenario.keycode);
                    assert(result->modifiers == scenario.modifiers);
                    assert(result->label == scenario.label);
                    assert(!result->snapshot.empty());
                }

                std::cout << "PASS: " << scenario.name
                          << std::endl;

                ++index;
                next();
            });

        assert(queued);
        assert(validator.busy());

        assert(!validator.validate(
            owner, 50, 3, [](auto) {
                assert(false);
            }));
    };

    next();

    const int result = loop.run();

    assert(index == scenarios.size());
    assert(!validator.busy());

    std::cout << "PASS: concurrent requests rejected\n";
    std::cout << "PASS: reentrant callbacks completed\n";

    std::cout << "ALL NATIVE VALIDATION TESTS PASSED\n";

    return result;
}
