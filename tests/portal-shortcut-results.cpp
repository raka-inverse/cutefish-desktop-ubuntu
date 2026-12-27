#include "shortcutresults.h"

#include <cassert>
#include <iostream>
#include <string>
#include <tuple>

using Results = ShortcutResults;
using Batch = ShortcutApprovalBatch;
using WireList = Results::WireList;
using WireType = cutefish::base::dbus::Type<WireList>;

int main()
{
    Batch batch;

    assert(WireType::signature() == "a(sa{sv})");

    std::cout << "PASS: shortcut result signature\n";

    assert(Results::shortcuts(batch).empty());

    std::cout << "PASS: empty batch produces empty result\n";

    assert(batch.add({
        "mute",
        "Toggle Mute",
        "Ctrl + Shift + M",
        50,
        3
    }, "v1:50:3:109:pc:Ctrl + Shift + M"));

    assert(batch.add({
        "ptt",
        "Push to Talk",
        "Ctrl + Space",
        57,
        2
    }, "v1:57:2:32:pc:Ctrl + Space"));

    assert(Results::shortcuts(batch).empty());

    std::cout << "PASS: unsealed batch hidden\n";

    assert(batch.seal());

    const auto shortcuts = Results::shortcuts(batch);

    assert(shortcuts.size() == 2);

    std::cout << "PASS: two shortcuts serialized\n";

    const auto &[firstId, firstProperties] = shortcuts.at(0);
    const auto &[secondId, secondProperties] = shortcuts.at(1);

    assert(firstId == "mute");
    assert(secondId == "ptt");

    std::cout << "PASS: shortcut IDs preserved\n";

    assert(firstProperties.at("description")
        .get<std::string>() == "Toggle Mute");

    assert(secondProperties.at("description")
        .get<std::string>() == "Push to Talk");

    std::cout << "PASS: descriptions preserved\n";

    assert(firstProperties.at("trigger_description")
        .get<std::string>() == "Ctrl + Shift + M");

    assert(secondProperties.at("trigger_description")
        .get<std::string>() == "Ctrl + Space");

    std::cout << "PASS: trigger descriptions preserved\n";

    assert(firstProperties.size() == 2);
    assert(secondProperties.size() == 2);

    assert(!firstProperties.contains("snapshot"));
    assert(!firstProperties.contains("keycode"));
    assert(!firstProperties.contains("modifiers"));

    std::cout << "PASS: private fields excluded\n";

    const auto response = Results::response(batch);

    assert(response.size() == 1);
    assert(response.contains("shortcuts"));

    std::cout << "PASS: response dictionary constructed\n";

    WireList decoded;

    assert(WireType::fromVariant(
        response.at("shortcuts"), decoded));

    assert(decoded.size() == 2);

    std::cout << "PASS: D-Bus roundtrip\n";

    assert(std::get<0>(decoded.at(0)) == "mute");
    assert(std::get<0>(decoded.at(1)) == "ptt");

    std::cout << "PASS: roundtrip order preserved\n";

    Batch empty;

    const auto emptyResponse = Results::response(empty);

    WireList emptyDecoded;

    assert(WireType::fromVariant(
        emptyResponse.at("shortcuts"), emptyDecoded));

    assert(emptyDecoded.empty());

    std::cout << "PASS: typed empty shortcut array\n";

    std::cout << "All shortcut result tests passed\n";
}
