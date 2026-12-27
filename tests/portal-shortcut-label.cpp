#include "portal_shortcut_label.h"

#include <cassert>
#include <iostream>

using namespace cutefish::accelerators;

int main()
{
    using Label = PortalShortcutLabel;

    assert(Label::format(MetaDown, "space", true)
           == "Command + Space");

    std::cout << "PASS: Command mapping\n";

    assert(Label::format(AltDown, "space", true)
           == "Option + Space");

    std::cout << "PASS: Option mapping\n";

    assert(Label::format(ControlDown, "space", true)
           == "Control + Space");

    std::cout << "PASS: Control mapping\n";

    assert(Label::format(ControlDown, "space", false)
           == "Ctrl + Space");

    std::cout << "PASS: PC Control mapping\n";

    assert(Label::format(AltDown, "1", false)
           == "Alt + 1");

    std::cout << "PASS: PC Alt mapping\n";

    assert(Label::format(MetaDown | ShiftDown, "M", true)
           == "Shift + Command + M");

    std::cout << "PASS: combined Command modifiers\n";

    assert(Label::format(ControlDown | ShiftDown, "M", false)
           == "Ctrl + Shift + M");

    std::cout << "PASS: combined PC modifiers\n";

    assert(Label::format(0, "F12", true) == "F12");

    std::cout << "PASS: function key\n";

    assert(Label::format(AltGrDown, "A", true).empty());

    std::cout << "PASS: unsupported modifier rejected\n";

    assert(Label::format(MetaDown, "", true).empty());

    std::cout << "PASS: empty key rejected\n";

    assert(Label::format(MetaDown, "A\nB", true).empty());

    std::cout << "PASS: invalid key text rejected\n";

    std::cout << "\nCommand mode preview:\n";

    std::cout << Label::format(MetaDown, "space", true)
              << '\n';

    std::cout << Label::format(MetaDown | ShiftDown, "M", true)
              << '\n';

    std::cout << Label::format(MetaDown, "1", true)
              << '\n';

    std::cout << "\nAll shortcut label tests passed\n";
}
