#include "portal_owner.h"

#include <cassert>
#include <iostream>

using namespace cutefish::accelerators;

int main()
{
    PortalOwner owner;

    assert(!owner.accepts(""));
    assert(!owner.accepts(":1.42"));

    std::cout << "PASS: deny by default\n";

    assert(owner.update(":1.42"));
    const auto first = owner.generation();

    assert(!owner.verified());
    assert(!owner.accepts(":1.42"));

    std::cout << "PASS: unverified owner rejected\n";

    assert(owner.verify(":1.42", first));
    assert(owner.accepts(":1.42"));
    assert(!owner.accepts(":1.99"));

    std::cout << "PASS: verified sender matching\n";

    assert(!owner.update(":1.42"));
    assert(owner.accepts(":1.42"));

    std::cout << "PASS: duplicate owner notification\n";

    assert(owner.update(":1.55"));
    assert(!owner.accepts(":1.42"));
    assert(!owner.accepts(":1.55"));

    std::cout << "PASS: owner replacement\n";

    assert(!owner.verify(":1.42", first));
    assert(!owner.verify(":1.55", first));

    std::cout << "PASS: stale verification rejected\n";

    assert(owner.verify(":1.55", owner.generation()));
    assert(owner.accepts(":1.55"));

    owner.revoke();

    assert(!owner.accepts(":1.55"));

    std::cout << "PASS: explicit revocation\n";

    assert(owner.update(""));
    assert(!owner.verified());
    assert(owner.owner().empty());

    std::cout << "PASS: backend disconnect\n";

    assert(!owner.update("org.example.Fake"));
    assert(!owner.accepts("org.example.Fake"));

    std::cout << "PASS: well-known name rejected\n";

    std::cout << "All portal owner tests passed\n";
}
