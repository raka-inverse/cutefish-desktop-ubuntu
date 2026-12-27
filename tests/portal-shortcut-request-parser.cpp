#include "shortcutrequestparser.h"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>

using Parser = ShortcutRequestParser;
using Variant = cutefish::base::dbus::Variant;
using VariantMap = cutefish::base::dbus::VariantMap;

static Parser::WireEntry shortcut(
        const std::string &id,
        const std::string &description,
        const std::string &trigger = {})
{
    VariantMap properties{
        {"description", Variant(description)}
    };

    if (!trigger.empty())
        properties["preferred_trigger"] = Variant(trigger);

    return {id, properties};
}

int main()
{
    using WireList = Parser::WireList;
    using WireType = cutefish::base::dbus::Type<WireList>;

    assert(WireType::signature() == "a(sa{sv})");

    std::cout << "PASS: D-Bus signature\n";

    const WireList valid{
        shortcut("ptt", "Push to Talk", "CTRL+space"),
        shortcut("mute", "Toggle Mute", "CTRL+SHIFT+m")
    };

    const auto parsed = Parser::parse(valid);

    assert(parsed);
    assert(parsed->size() == 2);
    assert(parsed->at(0).id == "ptt");
    assert(parsed->at(0).description == "Push to Talk");
    assert(parsed->at(0).preferredTrigger == "CTRL+space");

    std::cout << "PASS: multiple shortcuts parsed\n";

    const auto optional = Parser::parse({
        shortcut("custom", "Custom action")
    });

    assert(optional);
    assert(!optional->at(0).preferredTrigger);

    std::cout << "PASS: optional trigger accepted\n";

    assert(!Parser::parse({}));

    std::cout << "PASS: empty list rejected\n";

    assert(!Parser::parse({
        shortcut("", "Missing ID")
    }));

    std::cout << "PASS: empty ID rejected\n";

    assert(!Parser::parse({
        shortcut("ptt", "Push to Talk"),
        shortcut("ptt", "Duplicate")
    }));

    std::cout << "PASS: duplicate ID rejected\n";

    assert(!Parser::parse({
        {"missing", VariantMap{}}
    }));

    std::cout << "PASS: missing description rejected\n";

    assert(!Parser::parse({
        shortcut("invalid", "   ")
    }));

    std::cout << "PASS: blank description rejected\n";

    assert(!Parser::parse({
        shortcut("invalid", "Fake\nShortcut")
    }));

    std::cout << "PASS: multiline description rejected\n";

    assert(!Parser::parse({
        shortcut("invalid", std::string(97, 'A'))
    }));

    std::cout << "PASS: oversized description rejected\n";

    assert(!Parser::parse({
        shortcut("invalid", "Action", std::string(129, 'A'))
    }));

    std::cout << "PASS: oversized trigger rejected\n";

    assert(!Parser::parse({
        {"invalid", VariantMap{
            {"description", Variant(uint32_t(42))}
        }}
    }));

    std::cout << "PASS: invalid description type rejected\n";

    assert(!Parser::parse({
        {"invalid", VariantMap{
            {"description", Variant(std::string("Action"))},
            {"preferred_trigger", Variant(true)}
        }}
    }));

    std::cout << "PASS: invalid trigger type rejected\n";

    WireList overflow;

    for (unsigned i = 0; i < 9; ++i)
        overflow.push_back(shortcut(
            "id" + std::to_string(i), "Action"));

    assert(!Parser::parse(overflow));

    std::cout << "PASS: shortcut count limit enforced\n";

    const auto encoded = WireType::toVariant(valid);

    WireList decoded;

    assert(WireType::fromVariant(encoded, decoded));

    const auto roundtrip = Parser::parse(decoded);

    assert(roundtrip);
    assert(roundtrip->size() == 2);
    assert(roundtrip->at(1).preferredTrigger == "CTRL+SHIFT+m");

    std::cout << "PASS: D-Bus variant roundtrip\n";

    std::cout << "All shortcut request parser tests passed\n";
}
