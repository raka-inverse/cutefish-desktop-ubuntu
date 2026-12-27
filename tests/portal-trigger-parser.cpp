#include "portal_trigger_parser.h"

#include <cassert>
#include <iostream>
#include <string>

using namespace cutefish::accelerators;

int main()
{
    using Parser = PortalTriggerParser;

    {
        const auto value = Parser::parse("CTRL+space");
        assert(value);
        assert(value->keysym == XKB_KEY_space);
        assert(value->modifiers == ControlDown);
    }

    std::cout << "PASS: CTRL+space\n";

    {
        const auto value = Parser::parse("CTRL+SHIFT+m");
        assert(value);
        assert(value->keysym == XKB_KEY_m);
        assert(value->modifiers == (ControlDown | ShiftDown));
    }

    std::cout << "PASS: CTRL+SHIFT+m\n";

    {
        const auto value = Parser::parse("LOGO+1");
        assert(value);
        assert(value->keysym == XKB_KEY_1);
        assert(value->modifiers == MetaDown);
    }

    std::cout << "PASS: LOGO+1\n";

    {
        const auto value = Parser::parse("ALT+Return");
        assert(value);
        assert(value->keysym == XKB_KEY_Return);
        assert(value->modifiers == AltDown);
    }

    std::cout << "PASS: ALT+Return\n";

    {
        const auto value = Parser::parse("F12");
        assert(value);
        assert(value->keysym == XKB_KEY_F12);
        assert(value->modifiers == NoModifier);
    }

    std::cout << "PASS: function key\n";

    {
        const auto value = Parser::parse("CTRL+SHIFT+M");
        assert(value);
        assert(value->keysym == XKB_KEY_m);
    }

    std::cout << "PASS: uppercase normalization\n";

    {
        const auto value = Parser::parse("CTRL+ALT+SHIFT+LOGO+a");
        assert(value);
        assert(value->modifiers ==
               (ControlDown | AltDown | ShiftDown | MetaDown));
    }

    std::cout << "PASS: combined modifiers\n";

    {
        const auto value = Parser::parse("CTRL+grave");
        assert(value);
        assert(value->keysym == XKB_KEY_grave);
    }

    std::cout << "PASS: punctuation keysym\n";

    assert(!Parser::parse(""));

    std::cout << "PASS: empty trigger rejected\n";

    assert(!Parser::parse("CTRL+CTRL+m"));

    std::cout << "PASS: duplicate modifier rejected\n";

    assert(!Parser::parse("CTRL++m"));

    std::cout << "PASS: empty modifier rejected\n";

    assert(!Parser::parse("CTRL+"));

    std::cout << "PASS: missing key rejected\n";

    assert(!Parser::parse("UNKNOWN+m"));

    std::cout << "PASS: unknown modifier rejected\n";

    assert(!Parser::parse("NUM+m"));

    std::cout << "PASS: unsupported NUM rejected\n";

    assert(!Parser::parse("CTRL+NonexistentCutefishKey"));

    std::cout << "PASS: unknown keysym rejected\n";

    assert(!Parser::parse("CTRL+m\n"));

    std::cout << "PASS: control character rejected\n";

    assert(!Parser::parse("CTRL+ m"));

    std::cout << "PASS: whitespace rejected\n";

    assert(!Parser::parse(std::string(129, 'A')));

    std::cout << "PASS: oversized trigger rejected\n";

    std::cout << "All trigger parser tests passed\n";
}
