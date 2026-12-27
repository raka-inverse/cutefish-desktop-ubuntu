#!/usr/bin/env bash
set -euo pipefail
cd "$HOME/Documents/cutefish-desktop-ubuntu"
root=build/patch-test
p=$root/xdg-desktop-portal-cutefish/src
j=$root/006e3d3j
w=$root/006e3d3k
mkdir -p "$w"
inc=$(mktemp -d "$w/overlay.XXXXXX")
trap 'rm -rf -- "$inc"' EXIT
cp "$p/"*.h "$inc/"
# Private test bus only. Each simulated service must still own its name.
for name in frontend compositor services; do
    file="$inc/${name}owner.h"
    grep -q 'ownsName(' "$file" || { cat "$file"; exit 1; }
    sed -i -E 's/[A-Za-z]+Authorization::verifyIdentity\(/ownsName(/g' "$file"
    if grep -q '::verifyIdentity' "$file"; then echo "Inspect $file"; cat "$file"; exit 1; fi
done
sed -i '/^    std::map<std::string, std::string> m_activeOwners;/i protected:' "$inc/globalshortcutsregistrationportal.h"
sed -i '/^    Operation m_edit;/i protected:' "$inc/globalshortcutsconfigureportal.h"
cat > "$w/server.cpp" <<'CPP'
#include "globalshortcutsconfigureportal.h"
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
class Portal final : public GlobalShortcutsConfigurePortal {
public:
    using GlobalShortcutsConfigurePortal::GlobalShortcutsConfigurePortal;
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
        m_activeOwners.emplace(sessionPath,call.message().sender());
        call.reply();
    }
    void status(MethodCall &call) {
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
    assert(portal.publish());
    using Call=Portal::MethodCall;
    base::dbus::Object ctl(bus,"/test","org.cutefish.Control");
    ctl.addMethod("Seed","","",[&](Call &c){portal.seed(c);},{{},{}});
    ctl.addMethod("Status","","bu",[&](Call &c){portal.status(c);},{{},{"busy","key"}});
    ctl.addMethod("Quit","","",[&](Call &c){c.reply();loop.post([&loop]{loop.quit();});},{{},{}});
    assert(ctl.publish() && bus->requestName("org.cutefish.TestPortal"));
    return loop.run();
}
CPP
cat > "$w/client.cpp" <<'CPP'
#include <systemd/sd-bus.h>
#include <cassert>
#include <iostream>
#include <string>
#include <unistd.h>
constexpr auto svc="org.cutefish.TestPortal";
constexpr auto ctl="org.cutefish.Control";
constexpr auto api="org.freedesktop.impl.portal.GlobalShortcuts";
constexpr auto path="/org/freedesktop/portal/desktop";
constexpr auto session="/org/freedesktop/portal/desktop/session/1_42/edit";
std::string mode, dest;
int prompts=0,writes=0,signals=0;
static int handle(sd_bus_message *m,void *,sd_bus_error *) {
    if(sd_bus_message_is_method_call(m,"org.cutefish.Services.Permissions","Prompt")>0) {
        assert(++prompts==1);
        const char *token,*kind,*app,*parent;
        assert(sd_bus_message_read(m,"ssss",&token,&kind,&app,&parent)>0);
        assert(std::string(kind)=="global-shortcuts" && std::string(app)=="org.example.Test");
        assert(sd_bus_message_enter_container(m,'a',"{sv}")>0);
        const char *key,*summary;
        assert(sd_bus_message_read(m,"{sv}",&key,"s",&summary)>0);
        assert(std::string(key)=="shortcut_summary");
        assert(std::string(summary).find("Ctrl + Space")!=std::string::npos);
        return sd_bus_reply_method_return(m,"ua{sv}",mode=="deny"?1u:0u,0);
    }
    if(sd_bus_message_is_method_call(m,"org.cutefish.Shortcuts1","ReplacePortalShortcuts")>0) {
        assert(++writes==1 && prompts==1);
        const char *s,*id,*snap;
        unsigned a,b,c,d;
        assert(sd_bus_message_read(m,"s",&s)>0 && std::string(s)==session);
        assert(sd_bus_message_enter_container(m,'a',"(suuuus)")>0);
        for(int i=0;i<2;++i) {
            assert(sd_bus_message_read(m,"(suuuus)",&id,&a,&b,&c,&d,&snap)>0);
            if(i) assert(std::string(id)=="ptt" && a==2 && b==4 && c==57 && d==2 &&
                         std::string(snap)=="v1:57:2:32:pc:Ctrl + Space");
            else assert(std::string(id)=="mute" && a==50 && c==50 && b==3 && d==3);
        }
        assert(sd_bus_message_exit_container(m)>=0);
        return sd_bus_reply_method_return(m,"b",int(mode=="commit"));
    }
    if(sd_bus_message_is_signal(m,api,"ShortcutsChanged")>0) {
        assert(sd_bus_message_get_destination(m) && dest==sd_bus_message_get_destination(m));
        assert(sd_bus_message_has_signature(m,"oa(sa{sv})")>0);
        const char *s;
        assert(sd_bus_message_read(m,"o",&s)>0 && std::string(s)==session);
        assert(++signals==1 && mode=="commit" && writes==1);
        return 1;
    }
    return 0;
}
int main(int argc,char **argv) {
    assert(argc==2);
    mode=argv[1];
    sd_bus *bus=nullptr;
    assert(sd_bus_open_user(&bus)>=0);
    const char *n;
    assert(sd_bus_get_unique_name(bus,&n)>=0);
    dest=n;
    for(auto name:{"org.freedesktop.portal.Desktop","org.cutefish.Services","org.cutefish.Shortcuts1"})
        assert(sd_bus_request_name(bus,name,0)>0);
    assert(sd_bus_add_filter(bus,nullptr,handle,nullptr)>=0);
    assert(sd_bus_call_method(bus,svc,path,api,"CreateSession",nullptr,nullptr,"oosa{sv}",
        "/org/freedesktop/portal/desktop/request/1_42/edit",session,"org.example.Test",0)>=0);
    assert(sd_bus_call_method(bus,svc,"/test",ctl,"Seed",nullptr,nullptr,"")>=0);
    assert(sd_bus_call_method(bus,svc,path,api,"ConfigureShortcuts",nullptr,nullptr,
        "osa{sv}",session,"",0)>=0);
    int busy=1;
    unsigned key=0;
    auto drain=[&] {
        int r;
        while((r=sd_bus_process(bus,nullptr))>0) {}
        assert(r==0);
    };
    for(int i=0;i<300 && busy;++i) {
        drain();
        sd_bus_message *reply=nullptr;
        assert(sd_bus_call_method(bus,svc,"/test",ctl,"Status",nullptr,&reply,"")>=0);
        assert(sd_bus_message_read(reply,"bu",&busy,&key)>0);
        sd_bus_message_unref(reply);
        if(busy) usleep(10000);
    }
    drain();
    assert(!busy && key==(mode=="commit"?57u:2u));
    assert(prompts==int(mode!="cancel" && mode!="noop"));
    assert(writes==int(mode=="commit" || mode=="reject"));
    assert(signals==int(mode=="commit"));
    std::cout<<"PASS: "<<mode<<" key="<<key<<" prompts="<<prompts
             <<" writes="<<writes<<" signals="<<signals<<std::endl;
    assert(sd_bus_call_method(bus,svc,"/test",ctl,"Quit",nullptr,nullptr,"")>=0);
    sd_bus_flush_close_unref(bus);
}
CPP
flags=(-std=c++20 -Wall -Wextra -Werror -O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer -I "$inc" -I "$p" -I "$root/cutefish-toolkit/src" -I "$root/systemd-dev/root/usr/include")
g++ "${flags[@]}" "$w/server.cpp" "$p/requestobject.cpp" -lcutefish-toolkit-base -l:libsystemd.so.0 -pthread -o "$w/server"
g++ "${flags[@]}" "$w/client.cpp" -l:libsystemd.so.0 -pthread -o "$w/client"
export w ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1
for mode in cancel noop deny reject commit; do
    echo "Testing $mode"
    timeout 20s dbus-run-session -- bash -s -- "$mode" <<'INNER'
set -euo pipefail
"$w/server" "$1" &
pid=$!
trap 'kill "$pid" 2>/dev/null || true' EXIT
for i in {1..50}; do
    if busctl --user --no-pager introspect org.cutefish.TestPortal /test >/dev/null 2>&1; then break; fi
    sleep .1
done
"$w/client" "$1"
wait "$pid"
trap - EXIT
INNER
done
echo 'ALL CONFIGURE FLOW TESTS PASSED (isolated fixtures only)'
