#include "shortcutinhibitionbus.h"

#include <cassert>
#include <iostream>
#include <type_traits>

using Bus = ShortcutInhibitionBus;
using Result = Bus::Result;

static_assert(!std::is_copy_constructible_v<Bus>);
static_assert(!std::is_copy_assignable_v<Bus>);

int main()
{
    Bus bus;

    assert(!bus.connected());
    assert(bus.compositorOwner().empty());

    std::cout << "PASS: disconnected initial state\n";

    assert(bus.request(":1.42", true)
           == Result::Rejected);

    std::cout << "PASS: disconnected request rejected\n";

    if (!bus.connect()) {
        std::cerr << "FAIL: session bus connection\n";
        return 1;
    }

    assert(bus.connected());

    std::cout << "PASS: dedicated session bus connected\n";

    assert(bus.connect());

    std::cout << "PASS: duplicate connection handled\n";

    assert(bus.request("", true)
           == Result::Rejected);

    assert(bus.request(
        "org.cutefish.Shortcuts1", true)
        == Result::Rejected);

    std::cout << "PASS: invalid destinations rejected\n";

    const auto owner = bus.compositorOwner();

    if (owner.empty()) {
        std::cerr << "FAIL: compositor authorization\n";
        return 1;
    }

    std::cout << "Compositor owner: "
              << owner << '\n';

    assert(owner.front() == ':');

    std::cout << "PASS: compositor identity verified\n";

    assert(bus.compositorOwner() == owner);

    std::cout << "PASS: compositor owner stable\n";

    bus.disconnect();

    assert(!bus.connected());

    std::cout << "PASS: dedicated bus disconnected\n";

    bus.disconnect();

    std::cout << "PASS: repeated disconnect handled\n";

    assert(bus.connect());
    assert(bus.compositorOwner() == owner);

    std::cout << "PASS: reconnection successful\n";

    bus.disconnect();

    std::cout << "ALL INHIBITION BUS TESTS PASSED\n";
}
