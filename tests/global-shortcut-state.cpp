#include "globalshortcutstate.h"

#include <cassert>
#include <iostream>

int main()
{
    using State = GlobalShortcutState::State;

    GlobalShortcutState session(
        ":1.100",
        "com.discordapp.Discord",
        "/org/freedesktop/portal/desktop/session/1_100/test");

    assert(session.state() == State::Created);
    assert(!session.active());

    std::cout << "PASS: initial session state\n";

    assert(session.belongsTo(":1.100"));
    assert(!session.belongsTo(":1.101"));

    std::cout << "PASS: sender isolation\n";

    assert(!session.registrationResult(0, true));

    std::cout << "PASS: registration before permission rejected\n";

    assert(session.beginPermission());
    assert(!session.beginPermission());

    const auto first = session.generation();

    assert(session.permissionResult(first, false));
    assert(!session.active());

    std::cout << "PASS: permission denied\n";

    assert(session.beginPermission());

    const auto second = session.generation();

    assert(!session.permissionResult(first, true));
    assert(session.permissionResult(second, true));

    std::cout << "PASS: stale permission rejected\n";

    assert(session.state() == State::Registering);
    assert(!session.active());

    assert(session.registrationResult(second, false));
    assert(session.state() == State::Created);

    std::cout << "PASS: failed registration recovery\n";

    assert(session.beginPermission());

    const auto third = session.generation();

    assert(session.cancelPending());
    assert(!session.permissionResult(third, true));

    std::cout << "PASS: cancelled request rejected\n";

    assert(session.beginPermission());

    const auto fourth = session.generation();

    assert(session.permissionResult(fourth, true));
    assert(session.registrationResult(fourth, true));
    assert(session.active());

    std::cout << "PASS: authorized activation\n";

    assert(!session.beginPermission());

    std::cout << "PASS: duplicate binding rejected\n";

    assert(session.close());
    assert(!session.active());
    assert(!session.belongsTo(":1.100"));
    assert(!session.close());
    assert(!session.beginPermission());

    std::cout << "PASS: session cleanup\n";

    assert(!session.registrationResult(fourth, true));

    std::cout << "PASS: closed session cannot reactivate\n";

    std::cout << "All session lifecycle tests passed\n";
}
