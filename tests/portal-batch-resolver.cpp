#include "shortcutbatchresolver.h"

#include <cassert>
#include <iostream>

using Batch = ShortcutBatchResolver;
using Status = Batch::Status;
using Connection = cutefish::base::dbus::Connection;
using Reply = cutefish::base::dbus::Reply;

int main()
{
    Connection bus;

    bool authorized = true;

    Batch resolver(&bus, [&](const std::string &owner) {
        return authorized && owner == ":1.42";
    });

    Batch::Entries entries{
        {"mute", "Toggle Mute", "CTRL+SHIFT+m"},
        {"ptt", "Push to Talk", "CTRL+space"}
    };

    int completed = 0;
    int failed = 0;
    int configuration = 0;

    auto callback = [&](Status status, auto result) {
        if (status == Status::Success) {
            assert(result);
            assert(result->sealed());
            assert(result->size() == 2);
            assert(result->item(0)->entry.id == "mute");
            assert(result->item(1)->entry.id == "ptt");
            ++completed;
        } else {
            assert(!result);

            if (status == Status::NeedsConfiguration)
                ++configuration;
            else
                ++failed;
        }
    };

    assert(!resolver.start(":1.42", {}, callback));

    std::cout << "PASS: empty batch rejected\n";

    assert(!resolver.start(":1.99", entries, callback));

    std::cout << "PASS: unauthorized compositor rejected\n";

    assert(resolver.start(":1.42", entries, callback));
    assert(resolver.busy());

    assert(!resolver.start(":1.42", entries, callback));

    std::cout << "PASS: concurrent batch rejected\n";

    auto first = bus.pending;
    first(Reply{});

    assert(resolver.busy());
    assert(completed == 0);

    std::cout << "PASS: sequential resolution\n";

    Reply ptt;
    ptt.resultCode = 57;
    ptt.resultModifiers = 2;
    ptt.resultLabel = "Ctrl + Space";
    ptt.resultSnapshot = "v1:57:2:32:pc:Ctrl + Space";

    auto second = bus.pending;
    second(ptt);

    assert(!resolver.busy());
    assert(completed == 1);

    std::cout << "PASS: complete batch sealed\n";

    second(ptt);
    assert(completed == 1);

    std::cout << "PASS: duplicate completion suppressed\n";

    assert(resolver.start(":1.42", entries, callback));

    auto duplicateA = bus.pending;
    duplicateA(Reply{});

    auto duplicateB = bus.pending;
    duplicateB(Reply{});

    assert(failed == 1);
    assert(!resolver.busy());

    std::cout << "PASS: duplicate combination rejected\n";

    assert(resolver.start(":1.42", entries, callback));

    auto cancelled = bus.pending;

    resolver.cancel();
    cancelled(Reply{});

    assert(completed == 1);
    assert(failed == 1);
    assert(!resolver.busy());

    std::cout << "PASS: cancelled batch ignored\n";

    assert(resolver.start(":1.42", entries, callback));

    authorized = false;

    auto revoked = bus.pending;
    revoked(Reply{});

    assert(failed == 2);
    assert(!resolver.busy());

    authorized = true;

    std::cout << "PASS: ownership loss aborts batch\n";

    auto missing = entries;
    missing[0].preferredTrigger.reset();

    assert(resolver.start(":1.42", missing, callback));

    assert(configuration == 1);
    assert(!resolver.busy());

    std::cout << "PASS: missing trigger requests configuration\n";

    bus.failImmediately = true;

    assert(resolver.start(":1.42", entries, callback));

    assert(failed == 3);
    assert(!resolver.busy());

    bus.failImmediately = false;

    std::cout << "PASS: immediate send failure handled\n";

    assert(resolver.start(":1.42", entries, callback));

    auto partial = bus.pending;
    partial(Reply{});

    Reply error;
    error.error = true;

    auto broken = bus.pending;
    broken(error);

    assert(failed == 4);
    assert(completed == 1);
    assert(!resolver.busy());

    std::cout << "PASS: partial batch discarded\n";

    std::cout << "All batch resolver tests passed\n";
}
