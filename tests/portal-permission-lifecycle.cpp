#include "shortcutpermissionclient.h"

#include <cassert>
#include <iostream>
#include <memory>

using Client = ShortcutPermissionClient;
using Decision = Client::Decision;
using Connection = cutefish::base::dbus::Connection;
using Reply = cutefish::base::dbus::Reply;

int main()
{
    Connection bus;
    Client client(&bus);

    ShortcutApprovalBatch batch;

    assert(batch.add({
        "ptt",
        "Push to Talk",
        "Ctrl + Space",
        57,
        2
    }, "v1:57:2:32:pc:Ctrl + Space"));

    assert(batch.seal());

    const std::string owner = ":1.18";
    const std::string app = "com.discordapp.Discord";
    const std::string token =
        "/org/freedesktop/portal/desktop/request/1_42/test";

    int allowed = 0;
    int denied = 0;
    int failed = 0;

    auto callback = [&](Decision decision) {
        switch (decision) {
        case Decision::Allowed:
            ++allowed;
            break;
        case Decision::Denied:
            ++denied;
            break;
        case Decision::Failed:
            ++failed;
            break;
        }
    };

    auto start = [&] {
        return client.prompt(
            owner, token, app, "", batch, callback);
    };

    assert(!client.prompt(
        ":1.99", token, app, "", batch, callback));

    assert(bus.prompts == 0);

    std::cout << "PASS: unauthorized service rejected\n";

    bus.failImmediately = true;

    assert(!start());
    assert(!client.busy());
    assert(failed == 0);

    bus.failImmediately = false;

    std::cout << "PASS: synchronous failure handled\n";

    assert(start());

    assert(client.busy());
    assert(bus.lastPrompt.method == "Prompt");
    assert(bus.lastPrompt.destination == owner);
    assert(bus.lastPrompt.kind == "global-shortcuts");
    assert(bus.lastPrompt.token == token);
    assert(bus.lastPrompt.appId == app);

    std::cout << "PASS: permission request constructed\n";

    assert(bus.lastPrompt.options.size() == 1);

    assert(bus.lastPrompt.options.at(
        "shortcut_summary").text == batch.summary());

    std::cout << "PASS: trusted summary forwarded\n";

    assert(!start());

    std::cout << "PASS: concurrent prompt rejected\n";

    auto approve = bus.pending;
    approve(Reply{});

    assert(allowed == 1);
    assert(!client.busy());

    std::cout << "PASS: permission granted\n";

    approve(Reply{});

    assert(allowed == 1);

    std::cout << "PASS: duplicate approval ignored\n";

    assert(start());

    Reply reject;
    reject.response = 1;

    auto deny = bus.pending;
    deny(reject);

    assert(denied == 1);
    assert(allowed == 1);

    std::cout << "PASS: permission denied\n";

    assert(start());

    auto cancelled = bus.pending;

    client.cancel();

    assert(!client.busy());
    assert(bus.dismissals == 1);
    assert(bus.lastDismiss.token == token);
    assert(bus.lastDismiss.destination == owner);

    std::cout << "PASS: cancellation dismisses prompt\n";

    cancelled(Reply{});

    assert(allowed == 1);

    std::cout << "PASS: late approval ignored\n";

    assert(start());

    Reply spoofed;
    spoofed.msg.source = ":1.99";

    auto wrongSender = bus.pending;
    wrongSender(spoofed);

    assert(failed == 1);
    assert(allowed == 1);

    std::cout << "PASS: wrong sender rejected\n";

    assert(start());

    bus.authorized = false;

    auto replaced = bus.pending;
    replaced(Reply{});

    assert(failed == 2);
    assert(allowed == 1);

    bus.authorized = true;

    std::cout << "PASS: ownership change rejected\n";

    assert(start());

    Reply malformed;
    malformed.readable = false;

    auto invalid = bus.pending;
    invalid(malformed);

    assert(failed == 3);

    std::cout << "PASS: malformed reply rejected\n";

    assert(start());

    Reply timeout;
    timeout.error = true;

    auto expired = bus.pending;
    expired(timeout);

    assert(failed == 4);
    assert(!client.busy());

    std::cout << "PASS: D-Bus error handled\n";

    assert(start());

    Reply unknown;
    unknown.response = 999;

    auto unexpected = bus.pending;
    unexpected(unknown);

    assert(failed == 5);
    assert(allowed == 1);

    std::cout << "PASS: unknown response rejected\n";

    {
        auto temporary = std::make_unique<Client>(&bus);

        assert(temporary->prompt(
            owner, token, app, "", batch, callback));

        auto late = bus.pending;
        const int before = bus.dismissals;

        temporary.reset();

        assert(bus.dismissals == before + 1);

        late(Reply{});

        assert(allowed == 1);
    }

    std::cout << "PASS: destructor cleanup\n";

    {
        auto temporary = std::make_unique<Client>(&bus);

        assert(temporary->prompt(
            owner, token, app, "", batch,
            [&](Decision decision) {
                assert(decision == Decision::Allowed);
                temporary.reset();
            }));

        auto destroy = bus.pending;
        destroy(Reply{});

        assert(!temporary);
    }

    std::cout << "PASS: destruction inside callback\n";

    client.cancel();
    const int previous = bus.dismissals;
    client.cancel();

    assert(bus.dismissals == previous);

    std::cout << "PASS: repeated cancellation safe\n";

    std::cout << "All permission lifecycle tests passed\n";
}
