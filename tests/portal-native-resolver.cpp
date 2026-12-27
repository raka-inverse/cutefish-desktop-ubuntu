#include "shortcutresolver.h"

#include "base/dbus.h"
#include "base/event_loop.h"

#include <cassert>
#include <iostream>
#include <string>

using namespace cutefish;

int main(int argc, char **argv)
{
    if (argc != 2)
        return 1;

    const std::string owner = argv[1];

    base::EventLoop loop;

    auto *bus = base::dbus::Connection::session(&loop);

    if (!bus)
        return 1;

    ShortcutResolver resolver(bus);

    int completed = 0;

    const bool queued = resolver.resolve(
        owner,
        "CTRL+SHIFT+m",
        [&](auto result) {
            assert(result);

            assert(result->keycode == 50);
            assert(result->modifiers == 3);

            assert(result->label == "Ctrl + Shift + M");

            assert(result->snapshot ==
                "v1:50:3:109:pc:Ctrl + Shift + M");

            ++completed;

            std::cout
                << "PASS: native asynchronous resolution"
                << std::endl;

            assert(!resolver.busy());

            std::cout
                << "PASS: resolver released busy state"
                << std::endl;

            const bool next = resolver.resolve(
                owner,
                "INVALID",
                [&](auto invalid) {
                    assert(!invalid);

                    ++completed;

                    std::cout
                        << "PASS: native rejection handled"
                        << std::endl;

                    assert(!resolver.busy());

                    loop.quit();
                });

            assert(next);

            std::cout
                << "PASS: reentrant native request queued"
                << std::endl;
        });

    assert(queued);
    assert(resolver.busy());

    std::cout << "PASS: initial request queued" << std::endl;

    assert(!resolver.resolve(
        owner,
        "CTRL+n",
        [](auto) {}));

    std::cout << "PASS: concurrent request rejected"
              << std::endl;

    const int result = loop.run();

    assert(completed == 2);

    std::cout
        << "ALL NATIVE RESOLVER TESTS PASSED"
        << std::endl;

    return result;
}
