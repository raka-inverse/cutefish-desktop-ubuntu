#include "shortcuttransaction.h"
#include "base/event_loop.h"

#include <cassert>
#include <iostream>
#include <memory>
#include <string>

using namespace cutefish;

using Transaction = ShortcutTransaction;
using Outcome = Transaction::Outcome;

int main(int argc, char **argv)
{
    if (argc != 3)
        return 1;

    const std::string owner = argv[1];
    const std::string mode = argv[2];

    if (mode != "success" &&
        mode != "timeout" &&
        mode != "revoke" &&
        mode != "cancel")
        return 1;

    base::EventLoop loop;

    auto *bus = base::dbus::Connection::session(&loop);

    if (!bus)
        return 1;

    ShortcutApprovalBatch batch;

    assert(batch.add({
        "mute",
        "Toggle Mute",
        "Ctrl + Shift + M",
        50,
        3
    }, "v1:50:3:109:pc:Ctrl + Shift + M"));

    const std::string secondId =
            mode == "timeout" ? "timeout" : "ptt";

    assert(batch.add({
        secondId,
        "Push to Talk",
        "Ctrl + Space",
        57,
        2
    }, "v1:57:2:32:pc:Ctrl + Space"));

    assert(batch.seal());

    int checks = 0;
    int completed = 0;

    auto transaction = std::make_shared<Transaction>(
        bus,
        [owner, mode, &checks](const std::string &candidate) {
            ++checks;

            if (mode == "revoke" && checks >= 3)
                return false;

            return candidate == owner;
        });

    const std::string session =
        "/org/freedesktop/portal/desktop/session/1_42/test";

    const bool started = transaction->start(
        owner,
        session,
        std::move(batch),
        [&](Outcome outcome) {
            ++completed;

            assert(transaction->finished());

            if (mode == "success") {
                assert(outcome == Outcome::Committed);
                assert(transaction->batch().size() == 2);

                std::cout
                    << "PASS: transaction committed"
                    << std::endl;
            } else {
                assert(outcome == Outcome::RolledBack);

                std::cout
                    << "PASS: automatic rollback for "
                    << mode << std::endl;
            }

            loop.quit();
        });

    assert(started);

    if (mode == "cancel") {
        transaction->cancel();
        transaction->cancel();
    }

    const int result = loop.run();

    assert(completed == 1);
    assert(transaction->finished());

    std::cout << "PASS: completion delivered once"
              << std::endl;

    return result;
}
