#include "shortcutregistrationclient.h"

#include <cassert>
#include <iostream>
#include <type_traits>

using Client = ShortcutRegistrationClient;
using Item = Client::Item;

int main()
{
    static_assert(!std::is_copy_constructible_v<Client>);
    static_assert(!std::is_copy_assignable_v<Client>);

    std::cout << "PASS: ownership constraints\n";

    const std::string session =
        "/org/freedesktop/portal/desktop/session/1_42/test";

    assert(Client::validDestination(":1.42", session));

    std::cout << "PASS: valid destination\n";

    assert(!Client::validDestination("", session));

    assert(!Client::validDestination(
        "org.cutefish.Shortcuts1", session));

    std::cout << "PASS: non-unique destination rejected\n";

    assert(!Client::validDestination(":1.42", ""));

    assert(!Client::validDestination(
        ":1.42", std::string(513, 'a')));

    std::cout << "PASS: invalid session rejected\n";

    const Item valid{
        {"mute", "Toggle Mute", "Ctrl + Shift + M", 50, 3},
        "v1:50:3:109:pc:Ctrl + Shift + M"
    };

    assert(Client::validItem(valid));

    std::cout << "PASS: valid registration item\n";

    auto item = valid;

    item.entry.id.clear();

    assert(!Client::validItem(item));

    std::cout << "PASS: empty shortcut ID rejected\n";

    item = valid;
    item.entry.keycode = 0;

    assert(!Client::validItem(item));

    item.entry.keycode = 768;

    assert(!Client::validItem(item));

    std::cout << "PASS: invalid keycode rejected\n";

    item = valid;
    item.entry.modifiers = 16;

    assert(!Client::validItem(item));

    std::cout << "PASS: unsupported modifier rejected\n";

    item = valid;
    item.entry.keyLabel.clear();

    assert(!Client::validItem(item));

    std::cout << "PASS: empty label rejected\n";

    item = valid;
    item.snapshot.clear();

    assert(!Client::validItem(item));

    std::cout << "PASS: missing snapshot rejected\n";

    item = valid;
    item.snapshot = "v2:invalid";

    assert(!Client::validItem(item));

    std::cout << "PASS: unknown snapshot version rejected\n";

    item = valid;
    item.snapshot = "v1:" + std::string(254, 'A');

    assert(!Client::validItem(item));

    std::cout << "PASS: oversized snapshot rejected\n";

    Client client(nullptr);

    assert(!client.busy());

    assert(!client.registerShortcut(
        ":1.42", session, valid,
        [](Client::Result) {}));

    assert(!client.closeSession(
        ":1.42", session, [](bool) {}));

    assert(!client.sendCleanup(":1.42", session));

    std::cout << "PASS: missing bus rejected\n";

    client.cancel();
    client.cancel();

    assert(!client.busy());

    std::cout << "PASS: repeated cancellation safe\n";

    std::cout << "All registration client tests passed\n";
}
