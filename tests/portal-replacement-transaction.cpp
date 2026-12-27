#include "shortcutreplacementtransaction.h"
#include "base/event_loop.h"
#include <cassert>
#include <iostream>
using T = ShortcutReplacementTransaction;
using O = T::Outcome;
int main(int argc, char **argv)
{
    assert(argc == 3);
    const std::string owner = argv[1], mode = argv[2];
    cutefish::base::EventLoop loop;
    auto *bus = T::Client::Connection::session(&loop);
    assert(bus);
    T::Client client(bus);
    int closed = 0, calls = 0;
    T::Session s(bus,":1.42","app","s",[&](auto *) { ++closed; });
    T::Batch a,b;
    assert(a.add({"mute","Mute","M",50,3},"v1:M"));
    assert(a.add({"ptt","Talk","1",2,4},"v1:1"));
    assert(a.seal());
    assert(b.add({"mute","Mute","1",2,4},"v1:1"));
    const bool keep = mode == "reject" || mode == "before";
    assert(b.add({"ptt","Talk","M",50,3},keep ? "v1:bad" : "v1:M"));
    assert(b.seal());
    assert(s.state().beginPermission());
    const auto g = s.state().generation();
    assert(s.state().permissionResult(g,true) && s.commitBindings(g,a));
    auto ticket = s.beginEdit();
    auto lookup = [&] { return &s; };
    const auto expected = mode == "unknown" ? O::Unresolved : keep ? O::Keep : O::Commit;
    auto done = [&](O result) {
        assert(++calls == 1 && result == expected && !client.busy());
        assert(!s.replacing() && !s.editing(ticket));
        if (result == O::Unresolved) {
            assert(closed == 1 && !s.state().active());
        } else {
            assert(!closed && s.state().active());
            assert(s.bindings().item(0)->entry.keycode == (keep ? 50u : 2u));
            assert(s.bindings().item(1)->entry.keycode == (keep ? 2u : 50u));
        }
        loop.quit();
    };
    T::Client offline(nullptr);
    assert(!T::start(offline,owner,ticket,b,lookup,done));
    assert(!calls && !s.replacing() && s.bindings().item(0)->entry.keycode == 50);
    ticket = s.beginEdit();
    assert(T::start(client,owner,ticket,b,lookup,done));
    assert(!T::start(client,owner,ticket,b,lookup,done));
    assert(s.replacing() && !s.cancelEdit(ticket));
    assert(loop.run() == 0 && calls == 1);
    std::cout << "PASS: " << mode << std::endl;
}
