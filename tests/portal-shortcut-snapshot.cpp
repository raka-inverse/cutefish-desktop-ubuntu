#include "portal_shortcut_snapshot.h"

#include <cassert>
#include <iostream>

using namespace cutefish::accelerators;

int main()
{
    using Snapshot = PortalShortcutSnapshot;

    const auto original =
            Snapshot::create(50, 8, 109, true, "Command + M");

    assert(!original.empty());

    std::cout << "PASS: snapshot created\n";

    assert(Snapshot::matches(
        original,
        Snapshot::create(50, 8, 109, true, "Command + M")));

    std::cout << "PASS: unchanged shortcut accepted\n";

    assert(!Snapshot::matches(
        original,
        Snapshot::create(51, 8, 109, true, "Command + M")));

    std::cout << "PASS: changed keycode rejected\n";

    assert(!Snapshot::matches(
        original,
        Snapshot::create(50, 4, 109, true, "Command + M")));

    std::cout << "PASS: changed modifier rejected\n";

    assert(!Snapshot::matches(
        original,
        Snapshot::create(50, 8, 110, true, "Command + M")));

    std::cout << "PASS: changed keysym rejected\n";

    assert(!Snapshot::matches(
        original,
        Snapshot::create(50, 8, 109, false, "Command + M")));

    std::cout << "PASS: changed convention rejected\n";

    assert(!Snapshot::matches(
        original,
        Snapshot::create(50, 8, 109, true, "Command + N")));

    std::cout << "PASS: changed label rejected\n";

    assert(!Snapshot::matches("", ""));
    assert(!Snapshot::matches(original, ""));
    assert(!Snapshot::matches("", original));

    std::cout << "PASS: empty snapshots rejected\n";

    assert(Snapshot::create(0, 8, 109, true, "M").empty());
    assert(Snapshot::create(768, 8, 109, true, "M").empty());
    assert(Snapshot::create(50, 16, 109, true, "M").empty());
    assert(Snapshot::create(50, 8, 0, true, "M").empty());

    std::cout << "PASS: invalid input rejected\n";

    assert(Snapshot::create(50, 8, 109, true, "").empty());
    assert(Snapshot::create(50, 8, 109, true, "M\nN").empty());

    assert(Snapshot::create(
        50, 8, 109, true, std::string(65, 'A')).empty());

    std::cout << "PASS: invalid labels rejected\n";

    std::cout << "Snapshot: " << original << '\n';
    std::cout << "All shortcut snapshot tests passed\n";
}
