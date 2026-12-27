#include "portal_shortcut_registry.h"

#include <cassert>
#include <iostream>

using namespace cutefish::accelerators;

int main()
{
    PortalShortcutRegistry registry;
    PortalShortcutRegistry::Binding released;

    assert(registry.add({"session1", "ptt", 57, 2}));
    assert(!registry.add({"session2", "mute", 57, 2}));
    assert(!registry.add({"session1", "ptt", 58, 2}));

    std::cout << "PASS: registration and conflicts\n";

    assert(!registry.press(57, 0));
    assert(registry.press(57, 2));
    assert(!registry.press(57, 2));
    assert(registry.isActive(57));

    std::cout << "PASS: press and repeat suppression\n";

    assert(registry.release(57, released));
    assert(released.id == "ptt");
    assert(!registry.release(57, released));

    std::cout << "PASS: modifier-independent release\n";

    assert(registry.press(57, 2));
    assert(registry.releaseAll().size() == 1);
    assert(!registry.isActive(57));

    std::cout << "PASS: release all\n";

    assert(registry.press(57, 2));
    assert(registry.removeSession("session1").size() == 1);
    assert(!registry.press(57, 2));

    std::cout << "PASS: session cleanup\n";

    assert(registry.add({"session2", "mute", 57, 2}));

    std::cout << "PASS: shortcut reuse\n";
    std::cout << "All tests passed\n";
}
