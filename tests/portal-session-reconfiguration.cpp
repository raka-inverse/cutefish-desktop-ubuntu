#include "globalshortcutssession.h"
#include <cassert>
#include <iostream>
using S = GlobalShortcutsSession;
using O = S::Outcome;
using B = ShortcutApprovalBatch;
static B batch(unsigned code, std::string id = "mute", std::string desc = "Mute")
{
    B b;
    assert(b.add({id,desc,code == 50 ? "M" : "N",code,3},code == 50 ? "v1:M" : "v1:N"));
    assert(b.seal());
    return b;
}
static void activate(S &s)
{
    assert(!s.beginEdit());
    auto &state = s.state();
    assert(state.beginPermission());
    auto g = state.generation();
    assert(state.permissionResult(g,true));
    assert(s.commitBindings(g,batch(50)));
}
int main()
{
    int closed = 0;
    auto cleanup = [&](S *s) {
        assert(!s->replacing() && !s->beginEdit());
        ++closed;
    };
    S s(nullptr,":1.1","app","/session",cleanup);
    activate(s);
    auto old = s.beginEdit();
    assert(old && !s.beginEdit());
    assert(!s.stageEdit(old,B{}));
    assert(!s.stageEdit(old,batch(49,"other")));
    assert(!s.stageEdit(old,batch(49,"mute","Other")));
    assert(!s.stageEdit(old,batch(50)));
    assert(s.cancelEdit(old));
    assert(!s.cancelEdit(old));
    std::cout << "PASS: cancellation, identity and no-op checks\n";
    auto t = s.beginEdit();
    assert(!s.stageEdit(old,batch(49)));
    assert(s.stageEdit(t,batch(49)));
    assert(s.replacing() && !s.cancelEdit(t) && !s.beginEdit());
    assert(!s.stageEdit(t,batch(49)));
    assert(!s.finishEdit(old,O::Commit));
    assert(s.bindings().item(0)->entry.keycode == 50);
    assert(s.finishEdit(t,O::Keep));
    assert(s.bindings().item(0)->entry.keycode == 50);
    t = s.beginEdit();
    assert(s.stageEdit(t,batch(49)));
    assert(s.finishEdit(t,O::Commit));
    assert(!s.finishEdit(t,O::Keep));
    assert(s.bindings().item(0)->entry.keycode == 49);
    std::cout << "PASS: keep, commit and stale completion\n";
    t = s.beginEdit();
    assert(s.stageEdit(t,batch(50)));
    assert(s.finishEdit(t,O::Unresolved));
    assert(closed == 1 && !s.close() && !s.finishEdit(t,O::Commit));
    S next(nullptr,":1.1","app","/session",cleanup);
    activate(next);
    auto fresh = next.beginEdit();
    assert(next.stageEdit(fresh,batch(49)));
    assert(!next.finishEdit(t,O::Commit));
    assert(next.close() && !next.finishEdit(fresh,O::Commit));
    assert(closed == 2);
    std::cout << "PASS: unresolved close, path reuse and late reply\n";
}
