#include "shortcutpresentation.h"

#include <cassert>
#include <iostream>

int main()
{
    ShortcutPresentation presentation;

    assert(presentation.empty());

    assert(presentation.add({
        "ptt", "Push to Talk", "Ctrl + Space", 57, 2
    }));

    assert(presentation.add({
        "mute", "Toggle Mute", "Ctrl + Shift + M", 50, 3
    }));

    std::cout << "PASS: valid shortcuts\n";

    assert(!presentation.add({
        "ptt", "Duplicate ID", "Ctrl + A", 30, 2
    }));

    std::cout << "PASS: duplicate ID rejected\n";

    assert(!presentation.add({
        "duplicate", "Duplicate binding", "Ctrl + Space", 57, 2
    }));

    std::cout << "PASS: duplicate binding rejected\n";

    assert(!presentation.add({
        "invalid", "Invalid\nDescription", "Ctrl + B", 48, 2
    }));

    std::cout << "PASS: newline rejected\n";

    assert(!presentation.add({
        "spoof", "Fake \xe2\x80\xae text", "Ctrl + C", 46, 2
    }));

    std::cout << "PASS: directional override rejected\n";

    assert(!presentation.add({
        "empty", "", "Ctrl + D", 32, 2
    }));

    std::cout << "PASS: empty description rejected\n";

    assert(!presentation.add({
        "oversize", std::string(200, 'A'), "Ctrl + E", 18, 2
    }));

    std::cout << "PASS: oversized description rejected\n";

    assert(!presentation.add({
        "invalid-key", "Invalid key", "Unknown", 0, 2
    }));

    std::cout << "PASS: invalid keycode rejected\n";

    assert(!presentation.add({
        "invalid-mod", "Invalid modifier", "Unknown", 20, 128
    }));

    std::cout << "PASS: invalid modifier rejected\n";

    assert(presentation.entries().size() == 2);

    std::cout << "\nPermission preview:\n";
    std::cout << presentation.summary() << '\n';

    std::cout << "\nAll presentation tests passed\n";
}
