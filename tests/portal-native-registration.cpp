#include "shortcutregistrationclient.h"
#include "base/event_loop.h"

#include <cassert>
#include <iostream>
#include <string>

using namespace cutefish;

using Client = ShortcutRegistrationClient;
using Result = Client::Result;
using Item = Client::Item;

int main(int argc, char **argv)
{
    if (argc != 3)
        return 1;

    const std::string owner = argv[1];
    const std::string operation = argv[2];

    base::EventLoop loop;

    auto *bus = base::dbus::Connection::session(&loop);

    if (!bus)
        return 1;

    Client client(bus);

    const std::string session =
        "/org/freedesktop/portal/desktop/session/1_42/test";

    Item item{
        {"mute", "Toggle Mute", "Ctrl + Shift + M", 50, 3},
        "v1:50:3:109:pc:Ctrl + Shift + M"
    };

    bool completed = false;

    if (operation == "cleanup") {
        const bool queued = client.closeSession(
            owner, session,
            [&](bool success) {
                assert(success);
                assert(!client.busy());

                completed = true;

                std::cout << "PASS: cleanup acknowledged"
                          << std::endl;

                loop.quit();
            });

        assert(queued);
    } else {
        Result expected = Result::Registered;

        if (operation == "duplicate") {
            expected = Result::Rejected;
        } else if (operation == "conflict") {
            item.entry.id = "other";
            expected = Result::Rejected;
        } else if (operation == "timeout") {
            item.entry.id = "timeout";
            expected = Result::Failed;
        } else if (operation != "register") {
            return 1;
        }

        const bool queued = client.registerShortcut(
            owner, session, item,
            [&, expected](Result result) {
                assert(result == expected);
                assert(!client.busy());

                completed = true;

                std::cout << "PASS: " << operation
                          << std::endl;

                loop.quit();
            });

        assert(queued);
        assert(client.busy());
    }

    const int result = loop.run();

    assert(completed);

    return result;
}
