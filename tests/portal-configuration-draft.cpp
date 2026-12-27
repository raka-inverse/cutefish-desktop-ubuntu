#include "shortcutconfigurationdraft.h"

#include <cassert>
#include <iostream>
#include <string>

using Draft = ShortcutConfigurationDraft;
using Result = Draft::Result;

int main()
{
    Draft draft;

    const Draft::Entries entries{
        {"mute", "Toggle Mute", std::string("CTRL+SHIFT+m")},
        {"ptt", "Push to Talk", std::nullopt},
        {"deafen", "Toggle Deafen", std::nullopt}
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

    const Result deafen{
        32, 3,
        "Ctrl + Shift + D",
        "v1:32:3:100:pc:Ctrl + Shift + D"
    };

    const Result replacement{
        49, 3,
        "Ctrl + Shift + N",
        "v1:49:3:110:pc:Ctrl + Shift + N"
    };

    assert(!draft.active());
    assert(!draft.complete());
    assert(!draft.build());

    std::cout << "PASS: initial state\n";

    assert(!draft.begin({}));

    Draft::Entries oversized;

    for (int i = 0; i < 9; ++i) {
        oversized.push_back({
            "shortcut" + std::to_string(i),
            "Example",
            std::nullopt
        });
    }

    assert(!draft.begin(oversized));

    std::cout << "PASS: entry count limits\n";

    assert(!draft.begin({
        {"mute", "Mute", std::nullopt},
        {"mute", "Duplicate", std::nullopt}
    }));

    std::cout << "PASS: duplicate IDs rejected\n";

    assert(!draft.begin({
        {"mute", "Invalid\nDescription", std::nullopt}
    }));

    std::cout << "PASS: invalid description rejected\n";

    assert(draft.begin(entries));
    assert(draft.active());
    assert(draft.size() == 3);
    assert(!draft.begin(entries));

    std::cout << "PASS: configuration started\n";

    assert(draft.entry(0));
    assert(draft.entry(0)->preferredTrigger);
    assert(!draft.entry(1)->preferredTrigger);

    std::cout << "PASS: mixed preferred and manual triggers\n";

    assert(draft.nextUnassigned() == 0);

    assert(draft.assign(0, mute));
    assert(draft.nextUnassigned() == 1);

    assert(!draft.build());

    std::cout << "PASS: incomplete batch rejected\n";

    assert(!draft.assign(1, mute));
    assert(!draft.assignment(1));

    std::cout << "PASS: duplicate combination rejected\n";

    assert(!draft.assign(99, ptt));
    assert(!draft.entry(99));
    assert(!draft.assignment(99));

    std::cout << "PASS: invalid index rejected\n";

    auto malformed = ptt;
    malformed.snapshot =
        "v1:50:2:32:pc:Ctrl + Space";

    assert(!draft.assign(1, malformed));

    std::cout << "PASS: inconsistent snapshot rejected\n";

    assert(draft.assign(2, deafen));
    assert(draft.nextUnassigned() == 1);

    assert(draft.assign(1, ptt));
    assert(draft.complete());

    std::cout << "PASS: out-of-order assignment\n";

    auto batch = draft.build();

    assert(batch);
    assert(batch->sealed());
    assert(batch->size() == 3);

    assert(batch->item(0)->entry.id == "mute");
    assert(batch->item(1)->entry.id == "ptt");
    assert(batch->item(2)->entry.id == "deafen");

    std::cout << "PASS: original request order preserved\n";

    assert(!draft.assign(0, ptt));
    assert(draft.assignment(0)->keycode == 50);

    std::cout << "PASS: conflicting replacement preserves old value\n";

    assert(draft.assign(0, replacement));
    assert(draft.assignment(0)->keycode == 49);

    auto updated = draft.build();

    assert(updated);
    assert(updated->item(0)->entry.keycode == 49);
    assert(batch->item(0)->entry.keycode == 50);

    std::cout << "PASS: independent approval batches\n";

    assert(draft.clearAssignment(1));
    assert(!draft.complete());
    assert(!draft.build());

    assert(draft.assign(1, ptt));

    std::cout << "PASS: clear and reassign\n";

    draft.cancel();

    assert(!draft.active());
    assert(!draft.complete());
    assert(!draft.build());
    assert(draft.size() == 0);

    assert(batch->sealed());
    assert(batch->size() == 3);

    std::cout << "PASS: cancellation preserves previous batch\n";

    assert(!draft.assign(0, mute));

    draft.cancel();

    std::cout << "PASS: repeated cancellation\n";

    for (int i = 0; i < 10000; ++i) {
        assert(draft.begin(entries));
        assert(draft.assign(0, mute));
        assert(draft.assign(1, ptt));
        assert(draft.assign(2, deafen));
        assert(draft.build());
        draft.cancel();
    }

    std::cout << "PASS: 10000 configuration cycles\n";

    std::cout << "\nApproval preview:\n";
    std::cout << batch->summary() << '\n';

    std::cout << "\nALL CONFIGURATION DRAFT TESTS PASSED\n";
}
