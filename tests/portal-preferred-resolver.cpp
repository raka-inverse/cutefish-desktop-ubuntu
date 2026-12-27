#include "shortcutpreferredresolver.h"

#include <cassert>
#include <iostream>
#include <type_traits>

using Resolver = ShortcutPreferredResolver;
using Draft = Resolver::Draft;

static_assert(!std::is_copy_constructible_v<Resolver>);
static_assert(!std::is_copy_assignable_v<Resolver>);

int main()
{
    bool authorized = true;

    Resolver resolver(
        nullptr,
        [&](const std::string &owner) {
            return authorized && owner == ":1.42";
        });

    const Draft::Entries manual{
        {"mute", "Toggle Mute", std::nullopt},
        {"ptt", "Push to Talk", std::nullopt},
        {"deafen", "Toggle Deafen", std::nullopt}
    };

    int completed = 0;

    assert(!resolver.busy());

    assert(!resolver.start(
        "", manual, [](auto) {}));

    assert(!resolver.start(
        "org.cutefish.Shortcuts1",
        manual, [](auto) {}));

    std::cout << "PASS: invalid owner rejected\n";

    assert(!resolver.start(
        ":1.99", manual, [](auto) {}));

    std::cout << "PASS: unauthorized owner rejected\n";

    assert(!resolver.start(
        ":1.42", {}, [](auto) {}));

    std::cout << "PASS: empty configuration rejected\n";

    assert(!resolver.start(
        ":1.42", manual, {}));

    std::cout << "PASS: missing callback rejected\n";

    assert(resolver.start(
        ":1.42",
        manual,
        [&](auto draft) {
            assert(draft);
            assert(draft->active());
            assert(draft->size() == 3);
            assert(!draft->complete());
            assert(draft->nextUnassigned() == 0);
            assert(!draft->assignment(0));
            assert(!draft->assignment(1));
            assert(!draft->assignment(2));
            assert(!resolver.busy());

            ++completed;
        }));

    assert(completed == 1);

    std::cout << "PASS: manual-only configuration preserved\n";

    assert(resolver.start(
        ":1.42",
        {
            {"mute", "Toggle Mute",
             std::string("CTRL+SHIFT+m")},
            {"ptt", "Push to Talk", std::nullopt}
        },
        [&](auto draft) {
            assert(!draft);
            ++completed;
        }));

    assert(completed == 2);
    assert(!resolver.busy());

    std::cout << "PASS: missing transport handled\n";

    authorized = false;

    assert(!resolver.start(
        ":1.42", manual, [](auto) {}));

    authorized = true;

    std::cout << "PASS: revoked authorization rejected\n";

    resolver.cancel();
    resolver.cancel();

    assert(!resolver.busy());

    std::cout << "PASS: repeated cancellation\n";

    for (int i = 0; i < 10000; ++i) {
        assert(resolver.start(
            ":1.42",
            manual,
            [&](auto draft) {
                assert(draft);
                assert(draft->size() == 3);
                ++completed;
            }));

        assert(!resolver.busy());
    }

    assert(completed == 10002);

    std::cout << "PASS: 10000 resolver cycles\n";

    std::cout << "ALL PREFERRED RESOLVER TESTS PASSED\n";
}
