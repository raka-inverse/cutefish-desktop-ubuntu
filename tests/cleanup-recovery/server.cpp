#include "shortcuteventbridge.h"
#include "globalshortcutseventportal.h"
#include "base/event_loop.h"
#include <cassert>
#include <iostream>
using namespace cutefish;
const std::string sessionPath="/org/freedesktop/portal/desktop/session/1_42/edit";
struct Dialog final : ShortcutConfigurationProvider {
    std::string mode;
    explicit Dialog(std::string m):mode(std::move(m)) {}
    bool show(const std::string &,const std::string &app,Draft draft,Completion cb) override {
        assert(app=="org.example.Test" && draft.complete());
        assert(draft.assignment(0)->keycode==50 && draft.assignment(1)->keycode==2);
        if(mode=="cancel") { cb(std::nullopt); return true; }
        if(mode!="noop")
            assert(draft.assign(1,{57,2,"Ctrl + Space","v1:57:2:32:pc:Ctrl + Space"}));
        cb(draft.build());
        return true;
    }
    void cancel() override {}
};
class Portal final : public GlobalShortcutsEventPortal {
public:
    using GlobalShortcutsEventPortal::GlobalShortcutsEventPortal;
    std::string mode;
    std::shared_ptr<ShortcutConfigurationProvider> createConfigurationProvider() override {
        return std::make_shared<Dialog>(mode);
    }
    void seed(MethodCall &call) {
        auto *s=findSession(sessionPath,call.message().sender());
        assert(s);
        Batch b;
        assert(b.add({"mute","Toggle Mute","Ctrl + Shift + M",50,3},"v1:50:3:109:pc:Ctrl + Shift + M"));
        assert(b.add({"ptt","Push to Talk","Alt + 1",2,4},"v1:2:4:49:pc:Alt + 1"));
        assert(b.seal() && s->state().beginPermission());
        auto g=s->state().generation();
        assert(s->state().permissionResult(g,true) && s->commitBindings(g,b));
        auto comp=lookupOwner(m_bus,Compositor::service);
        assert(!comp.empty() && comp!=call.message().sender());
        m_activeOwners.emplace(sessionPath,comp);
        call.reply();
    }
    void status(MethodCall &call) {
        if (!findSession(sessionPath,call.message().sender())) {call.reply(false,uint32_t(pendingCleanup()+activeRegistrations()+pendingTransactions()));return;}
        auto *s=findSession(sessionPath,call.message().sender());
        assert(s && s->state().active());
        call.reply(bool(m_edit),uint32_t(s->bindings().item(1)->entry.keycode));
    }
};
int main(int argc,char **argv) {
    assert(argc==2);
    base::EventLoop loop;
    auto *bus=base::dbus::Connection::session(&loop);
    assert(bus);
    Portal portal(bus);
    portal.mode=argv[1];
    assert(portal.startEvents() && portal.publish());
    using Call=Portal::MethodCall;
    base::dbus::Object ctl(bus,"/test","org.cutefish.Control");
    ctl.addMethod("Seed","","",[&](Call &c){portal.seed(c);},{{},{}});
    ctl.addMethod("Status","","bu",[&](Call &c){portal.status(c);},{{},{"busy","key"}});
    ctl.addMethod("Quit","","",[&](Call &c){c.reply();loop.post([&loop]{loop.quit();});},{{},{}});
    assert(ctl.publish() && bus->requestName("org.cutefish.TestPortal"));
    return loop.run();
}
