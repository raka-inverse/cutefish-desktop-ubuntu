#include "shortcutpermissionclient.h"

#include <cassert>
#include <iostream>

using Client = ShortcutPermissionClient;
using Decision = Client::Decision;

int main()
{
    assert(Client::decode(0) == Decision::Allowed);

    std::cout << "PASS: allow response\n";

    assert(Client::decode(1) == Decision::Denied);

    std::cout << "PASS: deny response\n";

    assert(Client::decode(2) == Decision::Failed);

    std::cout << "PASS: error response\n";

    assert(Client::decode(999) == Decision::Failed);

    std::cout << "PASS: unknown response rejected\n";

    ShortcutApprovalBatch batch;

    const std::string token =
        "/org/freedesktop/portal/desktop/request/1_42/test";

    const std::string appId = "com.discordapp.Discord";

    assert(!Client::validRequest(token, appId, batch));

    std::cout << "PASS: empty batch rejected\n";

    assert(batch.add(
        {"ptt", "Push to Talk", "Ctrl + Space", 57, 2},
        "v1:57:2:32:pc:Ctrl + Space"));

    assert(!Client::validRequest(token, appId, batch));

    std::cout << "PASS: unsealed batch rejected\n";

    assert(batch.seal());

    assert(Client::validRequest(token, appId, batch));

    std::cout << "PASS: sealed batch accepted\n";

    assert(!Client::validRequest("", appId, batch));

    std::cout << "PASS: empty token rejected\n";

    assert(!Client::validRequest(token, "", batch));

    std::cout << "PASS: empty application ID rejected\n";

    assert(!Client::validRequest(
        token, std::string(256, 'A'), batch));

    std::cout << "PASS: oversized application ID rejected\n";

    assert(!Client::validRequest(
        std::string(513, 'A'), appId, batch));

    std::cout << "PASS: oversized token rejected\n";

    assert(!Client::validRequest(
        token, "Discord\nFake", batch));

    std::cout << "PASS: multiline application ID rejected\n";

    std::cout << "All permission validation tests passed\n";
}
