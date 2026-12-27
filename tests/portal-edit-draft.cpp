#include "shortcuteditdraft.h"
#include "globalshortcutssession.h"
#include <cassert>
#include <iostream>
using Edit = ShortcutEditDraft;
using Batch = Edit::Batch;
using Session = GlobalShortcutsSession;

static Batch bindings(std::string id="mute", std::string description="Toggle Mute")
{
    Batch b;
    assert(b.add({id,description,"Ctrl + Shift + M",50,3},
                 "v1:50:3:109:pc:Ctrl + Shift + M"));
    assert(b.add({"ptt","Push to Talk","Alt + 1",2,4},"v1:2:4:49:pc:Alt + 1"));
    assert(b.seal());
    return b;
}

struct Provider final : ShortcutConfigurationProvider {
    bool accept = false;
    Completion pending;
    bool show(const std::string &owner, const std::string &app, Draft d,
              Completion cb) override {
        assert(owner == ":1.8" && app == "app" && d.complete());
        assert(!d.entry(0)->preferredTrigger && !d.entry(1)->preferredTrigger);
        assert(d.assignment(1)->label == "Alt + 1");
        assert(!d.assign(1,*d.assignment(0)));
        assert(d.assignment(1)->keycode == 2);
        assert(d.assign(1,{57,2,"Ctrl + Space","v1:57:2:32:pc:Ctrl + Space"}));
        if (accept)
            cb(d.build());
        else
            pending = std::move(cb);
        return true;
    }
    void cancel() override {
        auto cb = std::move(pending);
        if (cb) cb(std::nullopt);
    }
};

int main()
{
    assert(!Edit::restore(Batch{}));
    auto initial = bindings();
    auto d = Edit::restore(initial);
    assert(d && d->complete());
    auto copy = d->build();
    assert(copy && copy->summary() == initial.summary());
    for (unsigned i=0;i<2;++i)
        assert(copy->item(i)->snapshot == initial.item(i)->snapshot);
    assert(!Edit::changed(initial,*copy));
    std::cout << "PASS: restored bindings and snapshots, no-op rejected\n";
    Session s(nullptr,":1.2","app","s",[](auto *){});
    assert(s.state().beginPermission());
    const auto g = s.state().generation();
    assert(s.state().permissionResult(g,true) && s.commitBindings(g,initial));
    for (bool apply : {false,true}) {
        Provider provider;
        provider.accept = apply;
        auto ticket = s.beginEdit();
        assert(ticket);
        auto draft = Edit::restore(s.bindings());
        assert(draft);
        int calls = 0;
        assert(provider.show(":1.8",s.appId(),std::move(*draft),
            [&](std::optional<Batch> b) {
                ++calls;
                assert(bool(b) == apply);
                if (!b) {
                    assert(s.cancelEdit(ticket));
                    return;
                }
                assert(Edit::changed(s.bindings(),*b));
                assert(!Edit::changed(bindings("other"),*b));
                assert(!Edit::changed(bindings("mute","Different"),*b));
                assert(s.stageEdit(ticket,*b));
                assert(s.bindings().item(1)->entry.keycode == 2);
                assert(s.finishEdit(ticket,Session::Outcome::Commit));
            }));
        provider.cancel();
        provider.cancel();
        assert(calls == 1 && !s.replacing() && !s.editing(ticket));
        assert(s.bindings().item(1)->entry.keycode == (apply ? 57u : 2u));
        assert(s.bindings().item(0)->snapshot == initial.item(0)->snapshot);
        std::cout << (apply ? "PASS: edited PTT, preserved mute and action identity\n"
                            : "PASS: cancellation preserved old bindings\n");
    }
}
