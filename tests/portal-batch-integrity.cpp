// SPDX-License-Identifier: BSD-3-Clause

#include "shortcutbatchintegrity.h"

#include <cassert>
#include <iostream>
#include <optional>
#include <string>

using Integrity = ShortcutBatchIntegrity;
using Batch = Integrity::Batch;
using Entries = Integrity::Entries;

int main()
{
    const Entries requested{
        {"mute", "Toggle Mute",
         std::string("CTRL+SHIFT+m")},
        {"ptt", "Push to Talk", std::nullopt}
    };

    const Batch::Entry mute{
        "mute", "Toggle Mute",
        "Ctrl + Shift + M", 50, 3
    };

    const Batch::Entry ptt{
        "ptt", "Push to Talk",
        "Alt + 1", 2, 4
    };

    const std::string muteSnapshot =
        "v1:50:3:109:pc:Ctrl + Shift + M";

    const std::string pttSnapshot =
        "v1:2:4:49:pc:Alt + 1";

    Batch valid;

    assert(valid.add(mute, muteSnapshot));
    assert(valid.add(ptt, pttSnapshot));

    assert(!Integrity::matches(requested, valid));

    std::cout << "PASS: unsealed batch rejected\n";

    assert(valid.seal());
    assert(Integrity::matches(requested, valid));

    std::cout << "PASS: original request accepted\n";

    assert(!Integrity::matches({}, valid));

    std::cout << "PASS: empty request rejected\n";

    {
        Batch batch;

        assert(batch.add(
            {"mute", "Toggle Mute", "Alt + M", 50, 4},
            "v1:50:4:109:pc:Alt + M"));

        assert(batch.add(ptt, pttSnapshot));
        assert(batch.seal());

        assert(Integrity::matches(requested, batch));

        std::cout << "PASS: user shortcut change accepted\n";
    }

    {
        Batch batch;

        assert(batch.add(
            {"replacement", "Toggle Mute",
             "Ctrl + Shift + M", 50, 3},
            muteSnapshot));

        assert(batch.add(ptt, pttSnapshot));
        assert(batch.seal());

        assert(!Integrity::matches(requested, batch));

        std::cout << "PASS: modified ID rejected\n";
    }

    {
        Batch batch;

        assert(batch.add(
            {"mute", "Different Action",
             "Ctrl + Shift + M", 50, 3},
            muteSnapshot));

        assert(batch.add(ptt, pttSnapshot));
        assert(batch.seal());

        assert(!Integrity::matches(requested, batch));

        std::cout << "PASS: modified description rejected\n";
    }

    {
        Batch batch;

        assert(batch.add(ptt, pttSnapshot));
        assert(batch.add(mute, muteSnapshot));
        assert(batch.seal());

        assert(!Integrity::matches(requested, batch));

        std::cout << "PASS: reordered actions rejected\n";
    }

    {
        Batch batch;

        assert(batch.add(mute, muteSnapshot));
        assert(batch.seal());

        assert(!Integrity::matches(requested, batch));

        std::cout << "PASS: missing action rejected\n";
    }

    {
        Batch batch;

        assert(batch.add(mute, muteSnapshot));
        assert(batch.add(ptt, pttSnapshot));

        assert(batch.add(
            {"camera", "Toggle Camera",
             "Ctrl + Shift + N", 49, 3},
            "v1:49:3:110:pc:Ctrl + Shift + N"));

        assert(batch.seal());

        assert(!Integrity::matches(requested, batch));

        std::cout << "PASS: additional action rejected\n";
    }

    for (int i = 0; i < 10000; ++i)
        assert(Integrity::matches(requested, valid));

    std::cout << "PASS: 10000 integrity checks\n";
    std::cout << "ALL BATCH INTEGRITY TESTS PASSED\n";
}
