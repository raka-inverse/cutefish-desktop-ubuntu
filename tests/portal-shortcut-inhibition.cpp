#include "shortcutinhibition.h"

#include <cassert>
#include <iostream>
#include <string>
#include <type_traits>
#include <vector>

using Inhibition = ShortcutInhibition;
using Result = Inhibition::Result;

static_assert(!std::is_copy_constructible_v<Inhibition>);
static_assert(!std::is_copy_assignable_v<Inhibition>);

int main()
{
    std::vector<std::string> calls;

    Result acquireResult = Result::Success;
    Result releaseResult = Result::Success;

    auto transport = [&](const std::string &owner, bool enable) {
        calls.push_back(owner + (enable ? ":on" : ":off"));

        return enable ? acquireResult : releaseResult;
    };

    Inhibition guard(transport);

    assert(!guard.active());
    assert(!guard.cleanupPending());
    assert(guard.owner().empty());

    std::cout << "PASS: initial state\n";

    assert(!guard.acquire(""));
    assert(!guard.acquire("org.cutefish.Shortcuts1"));
    assert(calls.empty());

    std::cout << "PASS: invalid owner rejected\n";

    assert(guard.acquire(":1.42"));
    assert(guard.active());
    assert(guard.owner() == ":1.42");
    assert(calls.size() == 1);

    std::cout << "PASS: inhibition acquired\n";

    assert(!guard.acquire(":1.42"));
    assert(!guard.acquire(":1.99"));
    assert(calls.size() == 1);

    std::cout << "PASS: duplicate acquisition rejected\n";

    assert(guard.release());
    assert(!guard.active());
    assert(guard.owner().empty());
    assert(calls.back() == ":1.42:off");

    std::cout << "PASS: inhibition released\n";

    assert(guard.release());
    assert(calls.size() == 2);

    std::cout << "PASS: idempotent release\n";

    acquireResult = Result::Rejected;

    assert(!guard.acquire(":1.42"));
    assert(!guard.active());
    assert(!guard.cleanupPending());
    assert(guard.owner().empty());

    std::cout << "PASS: rejected acquisition\n";

    acquireResult = Result::Uncertain;
    releaseResult = Result::Success;

    assert(!guard.acquire(":1.42"));
    assert(!guard.active());
    assert(!guard.cleanupPending());
    assert(calls.back() == ":1.42:off");

    std::cout << "PASS: uncertain acquisition rollback\n";

    acquireResult = Result::Success;

    assert(guard.acquire(":1.42"));

    releaseResult = Result::Uncertain;

    assert(!guard.release());
    assert(guard.cleanupPending());
    assert(!guard.active());

    assert(!guard.acquire(":1.99"));

    std::cout << "PASS: failed release blocks reacquisition\n";

    releaseResult = Result::Success;

    assert(guard.release());
    assert(!guard.cleanupPending());

    std::cout << "PASS: cleanup retry\n";

    assert(guard.acquire(":1.42"));

    guard.ownerDisconnected(":1.99");

    assert(guard.active());

    guard.ownerDisconnected(":1.42");

    assert(!guard.active());
    assert(guard.owner().empty());

    std::cout << "PASS: owner disconnect isolation\n";

    assert(guard.acquire(":1.55"));
    assert(guard.release());
    assert(calls.back() == ":1.55:off");

    std::cout << "PASS: replacement owner\n";

    {
        Inhibition temporary(transport);
        assert(temporary.acquire(":1.77"));
    }

    assert(calls.back() == ":1.77:off");

    std::cout << "PASS: destructor cleanup\n";

    for (int i = 0; i < 10000; ++i) {
        assert(guard.acquire(":1.42"));
        assert(guard.release());
    }

    assert(!guard.active());
    assert(!guard.cleanupPending());

    std::cout << "PASS: 10000 inhibition cycles\n";
    std::cout << "ALL INHIBITION TESTS PASSED\n";
}
