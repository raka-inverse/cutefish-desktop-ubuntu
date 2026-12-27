#include "portal_shortcut_registry.h"

#include <cassert>
#include <iostream>

using namespace cutefish::accelerators;

int main()
{
    PortalShortcutRegistry registry;
    PortalShortcutRegistry::Binding released{};

    assert(registry.add({"discord", "ptt", 57, 2}));
    assert(registry.add({"discord", "mute", 50, 2}));
    assert(registry.add({"other", "action", 57, 4}));

    std::cout << "PASS: multiple bindings\n";

    assert(!registry.remove("other", "ptt"));

    std::cout << "PASS: cross-session removal rejected\n";

    assert(registry.press(57, 2));
    assert(registry.remove("discord", "ptt", &released));

    assert(released.session == "discord");
    assert(released.id == "ptt");
    assert(!registry.isActive(57));

    std::cout << "PASS: active shortcut removal\n";

    assert(!registry.remove("discord", "ptt"));
    assert(!registry.press(57, 2));

    std::cout << "PASS: removed binding unavailable\n";

    assert(registry.press(50, 2));
    assert(registry.release(50, released));

    std::cout << "PASS: unrelated binding preserved\n";

    assert(registry.press(57, 4));
    assert(registry.add({"discord", "ptt", 57, 2}));
    assert(registry.remove("discord", "ptt", &released));

    assert(released.id.empty());
    assert(registry.isActive(57));

    std::cout << "PASS: same physical key isolation\n";

    assert(registry.release(57, released));
    assert(released.session == "other");

    std::cout << "PASS: original active binding preserved\n";

    std::cout << "All removal tests passed\n";
}
