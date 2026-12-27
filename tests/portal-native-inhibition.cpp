#include "shortcutinhibitionbus.h"

#include <cassert>
#include <iostream>
#include <string>

using Bus = ShortcutInhibitionBus;
using Guard = ShortcutInhibition;
using Result = Guard::Result;

int main(int argc, char **argv)
{
    if (argc != 2)
        return 1;

    const std::string operation = argv[1];

    Bus first;
    Bus second;

    assert(first.connect());
    assert(second.connect());

    const auto owner = first.compositorOwner();

    assert(!owner.empty());
    assert(second.compositorOwner() == owner);

    auto transport = [&first](
            const std::string &destination,
            bool enable) {
        return first.request(destination, enable);
    };

    Guard guard(transport);

    if (operation == "normal") {
        assert(guard.acquire(owner));
        assert(guard.active());

        std::cout << "PASS: native acquisition\n";

        assert(second.request(owner, true)
               == Result::Rejected);

        std::cout << "PASS: competing recorder rejected\n";

        assert(second.request(owner, false)
               == Result::Rejected);

        std::cout << "PASS: foreign release rejected\n";

        assert(guard.release());
        assert(!guard.active());

        std::cout << "PASS: native release\n";

        assert(second.request(owner, true)
               == Result::Success);

        assert(second.request(owner, false)
               == Result::Success);

        std::cout << "PASS: inhibition reuse\n";

    } else if (operation == "timeout") {
        assert(!guard.acquire(owner));

        assert(!guard.active());
        assert(!guard.cleanupPending());

        std::cout << "PASS: timeout rollback acknowledged\n";

    } else if (operation == "disconnect") {
        assert(guard.acquire(owner));

        first.disconnect();

        guard.ownerDisconnected(owner);

        assert(!guard.active());

        std::cout << "PASS: recorder disconnected\n";

    } else if (operation == "destructor") {
        {
            Guard temporary(transport);

            assert(temporary.acquire(owner));
        }

        assert(second.request(owner, true)
               == Result::Success);

        assert(second.request(owner, false)
               == Result::Success);

        std::cout << "PASS: destructor released inhibition\n";

    } else {
        return 1;
    }

    std::cout << "PASS: " << operation << std::endl;
}
