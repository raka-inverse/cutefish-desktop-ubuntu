#include "recordedshortcutvalidator.h"
#include "portal_shortcut_snapshot.h"

#include <cassert>
#include <iostream>
#include <type_traits>

using Validator = RecordedShortcutValidator;
using Result = Validator::Result;

using Snapshot =
    cutefish::accelerators::PortalShortcutSnapshot;

static_assert(!std::is_copy_constructible_v<Validator>);
static_assert(!std::is_copy_assignable_v<Validator>);

int main()
{
    Result valid{
        50,
        3,
        "Ctrl + Shift + M",
        Snapshot::create(
            50, 3, 109, false, "Ctrl + Shift + M")
    };

    assert(Validator::validResult(valid));

    std::cout << "PASS: valid PC shortcut\n";

    Result command{
        50,
        8,
        "Command + M",
        Snapshot::create(
            50, 8, 109, true, "Command + M")
    };

    assert(Validator::validResult(command));

    std::cout << "PASS: valid Command shortcut\n";

    Result digit{
        2,
        4,
        "Alt + 1",
        Snapshot::create(
            2, 4, 49, false, "Alt + 1")
    };

    assert(Validator::validResult(digit));

    std::cout << "PASS: digit shortcut\n";

    auto invalid = valid;

    invalid.keycode = 0;
    assert(!Validator::validResult(invalid));

    invalid = valid;
    invalid.keycode = 768;
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: invalid keycodes rejected\n";

    invalid = valid;
    invalid.modifiers = 16;
    assert(!Validator::validResult(invalid));

    invalid = valid;
    invalid.modifiers = 0xffffffff;
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: unsupported modifiers rejected\n";

    invalid = valid;
    invalid.label.clear();
    assert(!Validator::validResult(invalid));

    invalid = valid;
    invalid.label = std::string(65, 'A');
    assert(!Validator::validResult(invalid));

    invalid = valid;
    invalid.label = "Ctrl\nM";
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: invalid labels rejected\n";

    invalid = valid;
    invalid.snapshot.clear();
    assert(!Validator::validResult(invalid));

    invalid = valid;
    invalid.snapshot = "v2:50:3:109:pc:M";
    assert(!Validator::validResult(invalid));

    invalid = valid;
    invalid.snapshot = std::string(257, 'A');
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: invalid snapshot format rejected\n";

    invalid = valid;
    invalid.snapshot = "v1:51:3:109:pc:Ctrl + Shift + M";
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: mismatched keycode rejected\n";

    invalid = valid;
    invalid.snapshot = "v1:50:8:109:pc:Ctrl + Shift + M";
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: mismatched modifier rejected\n";

    invalid = valid;
    invalid.snapshot = "v1:50:3:109:pc:Ctrl + Shift + N";
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: mismatched label rejected\n";

    invalid = valid;
    invalid.snapshot = "v1:50:3:0:pc:Ctrl + Shift + M";
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: zero keysym rejected\n";

    invalid = valid;
    invalid.snapshot = "v1:50:3:abc:pc:Ctrl + Shift + M";
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: malformed keysym rejected\n";

    invalid = valid;
    invalid.snapshot = "v1:50:3:4294967296:pc:Ctrl + Shift + M";
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: keysym overflow rejected\n";

    invalid = valid;
    invalid.snapshot = "v1:50:3:109:unknown:Ctrl + Shift + M";
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: unknown convention rejected\n";

    invalid = valid;
    invalid.snapshot = "v1:";
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: truncated snapshot rejected\n";

    invalid = valid;
    invalid.snapshot = "v1:50:3:0109:pc:Ctrl + Shift + M";
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: noncanonical number rejected\n";

    invalid = valid;
    invalid.snapshot = "v1:50:3:109:pc:Ctrl + Shift + M:extra";
    assert(!Validator::validResult(invalid));

    std::cout << "PASS: unexpected snapshot suffix rejected\n";


    Validator validator(nullptr);

    assert(!validator.busy());

    assert(!validator.validate(
        ":1.42", 50, 3,
        [](auto) {
            assert(false);
        }));

    std::cout << "PASS: missing connection rejected\n";

    validator.cancel();
    validator.cancel();

    assert(!validator.busy());

    std::cout << "PASS: repeated cancellation\n";

    std::cout << "ALL RECORDED VALIDATOR TESTS PASSED\n";
}
