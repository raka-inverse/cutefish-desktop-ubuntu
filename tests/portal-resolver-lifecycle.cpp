#include "shortcutresolver.h"

#include <cassert>
#include <iostream>
#include <memory>

using Resolver = ShortcutResolver;
using Connection = cutefish::base::dbus::Connection;
using Reply = cutefish::base::dbus::Reply;

int main()
{
    Connection bus;
    Resolver resolver(&bus);

    int calls = 0;

    auto callback = [&](auto result) {
        assert(result);
        ++calls;
    };

    bus.failImmediately = true;

    assert(!resolver.resolve(":1.42", "CTRL+m", callback));
    assert(calls == 0);
    assert(!resolver.busy());

    std::cout << "PASS: synchronous failure suppressed\n";

    bus.failImmediately = false;

    assert(resolver.resolve(":1.42", "CTRL+m", callback));
    assert(resolver.busy());

    assert(!resolver.resolve(":1.42", "CTRL+n", callback));

    std::cout << "PASS: concurrent request rejected\n";

    auto first = bus.pending;
    first(Reply{});

    assert(calls == 1);
    assert(!resolver.busy());

    std::cout << "PASS: normal completion\n";

    first(Reply{});
    assert(calls == 1);

    std::cout << "PASS: duplicate callback suppressed\n";

    assert(resolver.resolve(":1.42", "CTRL+m", callback));

    auto cancelled = bus.pending;

    resolver.cancel();

    assert(!resolver.busy());

    cancelled(Reply{});
    assert(calls == 1);

    std::cout << "PASS: cancelled callback ignored\n";

    assert(resolver.resolve(":1.42", "CTRL+m", callback));

    cancelled(Reply{});

    assert(resolver.busy());
    assert(calls == 1);

    auto active = bus.pending;
    active(Reply{});

    assert(calls == 2);

    std::cout << "PASS: stale generation rejected\n";

    int failures = 0;

    assert(resolver.resolve(
        ":1.42", "CTRL+m",
        [&](auto result) {
            assert(!result);
            ++failures;
        }));

    Reply wrongSender;
    wrongSender.msg.source = ":1.99";

    auto wrong = bus.pending;
    wrong(wrongSender);

    assert(failures == 1);

    std::cout << "PASS: wrong sender rejected\n";

    assert(resolver.resolve(
        ":1.42", "CTRL+m",
        [&](auto result) {
            assert(!result);
            ++failures;
        }));

    Reply timeout;
    timeout.error = true;

    auto timedOut = bus.pending;
    timedOut(timeout);

    assert(failures == 2);
    assert(!resolver.busy());

    std::cout << "PASS: asynchronous error handled\n";

    {
        auto temporary = std::make_unique<Resolver>(&bus);

        assert(temporary->resolve(
            ":1.42", "CTRL+m", callback));

        auto late = bus.pending;

        temporary.reset();
        late(Reply{});

        assert(calls == 2);
    }

    std::cout << "PASS: callback after destruction ignored\n";

    {
        auto temporary = std::make_unique<Resolver>(&bus);

        assert(temporary->resolve(
            ":1.42", "CTRL+m",
            [&](auto result) {
                assert(result);
                temporary.reset();
            }));

        auto destroy = bus.pending;
        destroy(Reply{});

        assert(!temporary);
    }

    std::cout << "PASS: destruction inside callback\n";

    assert(resolver.resolve(
        ":1.42", "CTRL+m",
        [&](auto result) {
            assert(result);
            assert(resolver.resolve(
                ":1.42", "CTRL+n", callback));
        }));

    auto reentrant = bus.pending;
    reentrant(Reply{});

    assert(resolver.busy());

    auto next = bus.pending;
    next(Reply{});

    assert(calls == 3);
    assert(!resolver.busy());

    std::cout << "PASS: reentrant request preserved\n";

    std::cout << "All resolver lifecycle tests passed\n";
}
