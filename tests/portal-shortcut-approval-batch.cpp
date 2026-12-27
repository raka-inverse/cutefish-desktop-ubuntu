#include "shortcutapprovalbatch.h"

#include <cassert>
#include <iostream>
#include <string>

int main()
{
    using Batch = ShortcutApprovalBatch;

    Batch batch;

    const Batch::Entry ptt{
        "ptt", "Push to Talk", "Command + Space", 57, 8
    };

    const Batch::Entry mute{
        "mute", "Toggle Mute", "Command + M", 50, 8
    };

    const std::string pttSnapshot =
            "v1:57:8:32:command:Command + Space";

    const std::string muteSnapshot =
            "v1:50:8:109:command:Command + M";

    assert(batch.empty());
    assert(!batch.seal());
    assert(!batch.sealed());

    std::cout << "PASS: empty batch rejected\n";

    assert(!batch.add(ptt, ""));
    assert(!batch.add(ptt, "invalid"));
    assert(!batch.add(ptt, "v1:bad\nsnapshot"));

    assert(!batch.add(
        ptt, "v1:" + std::string(254, 'A')));

    std::cout << "PASS: invalid snapshot rejected\n";

    assert(batch.add(ptt, pttSnapshot));
    assert(batch.add(mute, muteSnapshot));
    assert(batch.size() == 2);

    std::cout << "PASS: multiple shortcuts added\n";

    assert(!batch.add(ptt, pttSnapshot));

    std::cout << "PASS: duplicate shortcut rejected\n";

    assert(!batch.add(
        {"other", "Other action", "Command + Space", 57, 8},
        pttSnapshot));

    std::cout << "PASS: duplicate combination rejected\n";

    assert(batch.item(0) == nullptr);

    std::cout << "PASS: unsealed batch inaccessible\n";

    assert(batch.summary().find("Push to Talk") != std::string::npos);
    assert(batch.summary().find("Toggle Mute") != std::string::npos);
    assert(batch.summary().find("Command + Space") != std::string::npos);
    assert(batch.summary().find("v1:") == std::string::npos);

    std::cout << "PASS: summary excludes snapshots\n";

    assert(batch.seal());
    assert(batch.sealed());
    assert(!batch.seal());

    std::cout << "PASS: batch sealed once\n";

    assert(!batch.add(
        {"new", "New shortcut", "Command + N", 49, 8},
        "v1:49:8:110:command:Command + N"));

    assert(batch.size() == 2);

    std::cout << "PASS: changes after seal rejected\n";

    assert(batch.item(0));
    assert(batch.item(1));

    assert(batch.item(0)->entry.id == "ptt");
    assert(batch.item(0)->snapshot == pttSnapshot);

    assert(batch.item(1)->entry.id == "mute");
    assert(batch.item(1)->snapshot == muteSnapshot);

    std::cout << "PASS: shortcut snapshot pairing preserved\n";

    assert(batch.item(2) == nullptr);
    assert(batch.item(999) == nullptr);

    std::cout << "PASS: invalid index rejected\n";

    Batch limited;

    for (unsigned i = 0; i < 8; ++i) {
        assert(limited.add(
            {"id" + std::to_string(i),
             "Action " + std::to_string(i),
             "Ctrl + F" + std::to_string(i + 1),
             59 + i,
             2},
            "v1:test:" + std::to_string(i)));
    }

    assert(!limited.add(
        {"overflow", "Extra action", "Ctrl + F9", 67, 2},
        "v1:test:overflow"));

    assert(limited.size() == 8);

    std::cout << "PASS: eight shortcut limit enforced\n";

    std::cout << "\nPermission dialog preview:\n";
    std::cout << batch.summary() << '\n';

    std::cout << "\nAll approval batch tests passed\n";
}
