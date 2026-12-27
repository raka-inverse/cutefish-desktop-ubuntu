#include <fontconfig/fontconfig.h>
#include "shortcutconfigurationlist.h"

#include "ui/application.h"

#include <cassert>
#include <iostream>
#include <string>
#include <type_traits>

using List = ShortcutConfigurationList;
using Draft = ShortcutConfigurationDraft;

static_assert(std::is_base_of_v<
    cutefish::ui::ScrollView, List>);

static_assert(!std::is_abstract_v<List>);

static int runTest(int argc, char **argv)
{
    cutefish::ui::Application application(
        argc, argv,
        cutefish::ui::Application::Platform::Headless);

    const List::Text text{
        "Record",
        "Change",
        "Not assigned"
    };

    assert(List::preferredHeight(1) == 60);
    assert(List::preferredHeight(2) == 120);
    assert(List::preferredHeight(3) == 180);
    assert(List::preferredHeight(4) == 240);
    assert(List::preferredHeight(8) == 240);

    std::cout << "PASS: adaptive list height\n";

    {
        Draft empty;
        List list;

        assert(!list.initialized());
        assert(!list.initialize(empty, text));
        assert(list.count() == 0);

        std::cout << "PASS: empty draft rejected\n";
    }

    for (std::size_t count = 1; count <= 8; ++count) {
        Draft draft;
        Draft::Entries entries;

        for (std::size_t i = 0; i < count; ++i) {
            entries.push_back({
                "action" + std::to_string(i),
                "Keyboard action " + std::to_string(i),
                std::nullopt
            });
        }

        assert(draft.begin(entries));

        List list;

        assert(list.initialize(draft, text));
        assert(list.initialized());
        assert(list.count() == count);

        assert(!list.initialize(draft, text));

        assert(list.refresh(draft, true));
        assert(list.recording());

        assert(list.refresh(draft, false));
        assert(!list.recording());

        assert(draft.assign(0, {
            50, 3,
            "Ctrl + Shift + M",
            "v1:50:3:109:pc:Ctrl + Shift + M"
        }));

        assert(list.refresh(draft, false));

        std::cout << "PASS: " << count
                  << " shortcut rows\n";
    }

    {
        Draft first;
        Draft second;

        assert(first.begin({
            {"mute", "Toggle Mute", std::nullopt}
        }));

        assert(second.begin({
            {"camera", "Toggle Camera", std::nullopt}
        }));

        List list;

        assert(list.initialize(first, text));
        assert(!list.refresh(second, false));

        std::cout << "PASS: mismatched draft rejected\n";

        first.cancel();

        assert(!list.refresh(first, false));

        std::cout << "PASS: cancelled draft rejected\n";
    }

    {
        Draft draft;

        assert(draft.begin({
            {"mute", "Toggle Mute", std::nullopt}
        }));

        List list;

        assert(!list.initialize(
            draft, {"", "Change", "Not assigned"}));

        assert(!list.initialize(
            draft, {"Record", "", "Not assigned"}));

        assert(!list.initialize(
            draft, {"Record", "Change", ""}));

        std::cout << "PASS: incomplete UI text rejected\n";
    }

    std::cout << "ALL CONFIGURATION LIST TESTS PASSED\n";
    return 0;
}

int main(int argc, char **argv)
{
    const int result = runTest(argc, argv);

    FcFini();

    std::cout << "PASS: Fontconfig cleanup completed"
              << std::endl;

    return result;
}
