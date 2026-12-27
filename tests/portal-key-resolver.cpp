#include "portal_key_resolver.h"

#include <cassert>
#include <iostream>
#include <memory>

using cutefish::accelerators::PortalKeyResolver;

using Context = std::unique_ptr<
    xkb_context, decltype(&xkb_context_unref)>;

using Keymap = std::unique_ptr<
    xkb_keymap, decltype(&xkb_keymap_unref)>;

static Keymap makeKeymap(xkb_context *context,
                         const char *layout)
{
    xkb_rule_names names{};
    names.layout = layout;

    return Keymap(
        xkb_keymap_new_from_names(
            context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS),
        xkb_keymap_unref);
}

static auto lookup(xkb_keymap *keymap)
{
    return [keymap](uint32_t code) -> uint32_t {
        const xkb_keysym_t *symbols = nullptr;
        const auto xkbCode = code + 8;

        if (xkbCode < xkb_keymap_min_keycode(keymap) ||
            xkbCode > xkb_keymap_max_keycode(keymap))
            return XKB_KEY_NoSymbol;

        const int count = xkb_keymap_key_get_syms_by_level(
            keymap, xkbCode, 0, 0, &symbols);

        if (count != 1 || !symbols)
            return XKB_KEY_NoSymbol;

        return symbols[0];
    };
}

int main()
{
    Context context(
        xkb_context_new(XKB_CONTEXT_NO_FLAGS),
        xkb_context_unref);

    assert(context);

    auto us = makeKeymap(context.get(), "us");
    auto de = makeKeymap(context.get(), "de");

    assert(us);
    assert(de);

    std::cout << "PASS: US and German keymaps loaded\n";

    const auto usLookup = lookup(us.get());
    const auto deLookup = lookup(de.get());

    using Resolver = PortalKeyResolver;

    assert(Resolver::resolve(XKB_KEY_m, usLookup) == KEY_M);

    std::cout << "PASS: US letter resolution\n";

    assert(Resolver::resolve(XKB_KEY_M, usLookup) == KEY_M);

    std::cout << "PASS: uppercase normalization\n";

    assert(Resolver::resolve(XKB_KEY_space, usLookup) == KEY_SPACE);

    std::cout << "PASS: space resolution\n";

    assert(Resolver::resolve(XKB_KEY_1, usLookup) == KEY_1);

    std::cout << "PASS: numeric key resolution\n";

    assert(Resolver::resolve(XKB_KEY_F5, usLookup) == KEY_F5);

    std::cout << "PASS: function key resolution\n";

    assert(Resolver::resolve(XKB_KEY_y, usLookup) == KEY_Y);

    std::cout << "PASS: US QWERTY mapping\n";

    assert(Resolver::resolve(XKB_KEY_y, deLookup) == KEY_Z);

    std::cout << "PASS: German QWERTZ mapping\n";

    assert(Resolver::resolve(XKB_KEY_z, deLookup) == KEY_Y);

    std::cout << "PASS: layout-dependent reverse mapping\n";

    assert(!Resolver::resolve(XKB_KEY_NoSymbol, usLookup));

    std::cout << "PASS: empty keysym rejected\n";

    const auto missing = [](uint32_t) -> uint32_t {
        return XKB_KEY_NoSymbol;
    };

    assert(!Resolver::resolve(XKB_KEY_m, missing));

    std::cout << "PASS: unavailable keysym rejected\n";

    const auto ambiguous = [](uint32_t code) -> uint32_t {
        if (code == KEY_A || code == KEY_B)
            return XKB_KEY_m;

        return XKB_KEY_NoSymbol;
    };

    assert(!Resolver::resolve(XKB_KEY_m, ambiguous));

    std::cout << "PASS: ambiguous mapping rejected\n";

    std::cout << "All key resolver tests passed\n";
}
