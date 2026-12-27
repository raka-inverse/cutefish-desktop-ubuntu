#include "shortcutresolver.h"

#include <cassert>
#include <iostream>
#include <type_traits>

using Resolver = ShortcutResolver;
using Result = Resolver::Result;

int main()
{
    static_assert(!std::is_copy_constructible_v<Resolver>);
    static_assert(!std::is_copy_assignable_v<Resolver>);

    std::cout << "PASS: resolver ownership constraints\n";

    const Result valid{
        50, 3,
        "Ctrl + Shift + M",
        "v1:50:3:109:pc:Ctrl + Shift + M"
    };

    assert(Resolver::validResult(valid));

    std::cout << "PASS: valid compositor response\n";

    auto value = valid;
    value.keycode = 0;

    assert(!Resolver::validResult(value));

    std::cout << "PASS: zero keycode rejected\n";

    value = valid;
    value.keycode = 768;

    assert(!Resolver::validResult(value));

    std::cout << "PASS: oversized keycode rejected\n";

    value = valid;
    value.modifiers = 16;

    assert(!Resolver::validResult(value));

    std::cout << "PASS: invalid modifiers rejected\n";

    value = valid;
    value.label.clear();

    assert(!Resolver::validResult(value));

    std::cout << "PASS: empty label rejected\n";

    value = valid;
    value.label = std::string(65, 'A');

    assert(!Resolver::validResult(value));

    std::cout << "PASS: oversized label rejected\n";

    value = valid;
    value.label = "Ctrl + M\nFake";

    assert(!Resolver::validResult(value));

    std::cout << "PASS: multiline label rejected\n";

    value = valid;
    value.snapshot.clear();

    assert(!Resolver::validResult(value));

    std::cout << "PASS: empty snapshot rejected\n";

    value = valid;
    value.snapshot = "v2:unsupported";

    assert(!Resolver::validResult(value));

    std::cout << "PASS: unsupported snapshot version rejected\n";

    value = valid;
    value.snapshot = "v1:" + std::string(254, 'X');

    assert(!Resolver::validResult(value));

    std::cout << "PASS: oversized snapshot rejected\n";

    assert(!Resolver::validResult(Result{}));

    std::cout << "PASS: rejected compositor response handled\n";

    std::cout << "All resolver response tests passed\n";
}
