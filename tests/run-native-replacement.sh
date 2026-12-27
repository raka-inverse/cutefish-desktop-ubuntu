#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
root=build/patch-test
src=$root/cutefish-compositor/src/accelerators
candidate="$src"
work=$root/006e3d3c
mkdir -p "$work"
awk '/object.addMethod\("ReplacePortalShortcuts"/ {copy=1; n++}
 /object.addMethod\("UnregisterPortalShortcut"/ {if(copy) end++; copy=0}
 copy {print}
 END {if(n!=1 || end!=1) exit 1}' "$candidate/accelerator_service.cpp" > "$work/handler.inc"
cat > "$work/server.cpp" <<'CPP'
#include "base/dbus.h"
#include "base/event_loop.h"
#include "portal_shortcut_replacement.h"
#include "portal_shortcut_snapshot.h"
#include <cassert>
#include <functional>
#include <iostream>
using namespace cutefish;
using namespace cutefish::accelerators;
using Registry = PortalShortcutRegistry;
struct Fixture {
    Registry r;
    Fixture *m_controller = this;
    bool m_portalRegistrationEnabled = true;
    bool allow = true;
    bool authorized = true;
    unsigned releases = 0;
    Registry &portalShortcuts() { return r; }
    bool portalShortcutsAllowed() const { return allow; }
    bool authorizePortalCaller(const std::string &s) const {
        return authorized && !s.empty() && s.front()==':';
    }
    std::function<void(const Registry::Binding &)> m_portalDeactivated =
        [this](const auto &b) {
            assert(b.session=="s" && b.id=="mute" && b.keycode==50);
            ++releases;
        };
    std::string describePortalShortcut(uint32_t code,uint32_t mask,std::string &out) const {
        if (code==50 && mask==3) out="v1:M";
        else if (code==2 && mask==4) out="v1:1";
        else if (code==40 && mask==2) out="v1:X";
        else return {};
        return "test";
    }
    void install(base::dbus::Object &object,base::EventLoop &loop) {
        assert(r.add({"s","mute",50,3}));
        assert(r.add({"s","ptt",2,4}));
        assert(r.add({"other","reserved",40,2}));
        assert(r.press(50,3));
#include "handler.inc"
        using Call=base::dbus::MethodCall;
        object.addMethod("Mode","bbb","",[this](Call &c){
            assert(c.read(authorized,m_portalRegistrationEnabled,allow));
            c.reply();
        },{{"auth","enabled","allowed"},{}});
        object.addMethod("State","","s",[this](Call &c){
            auto copy=r;
            const bool active=copy.isActive(50);
            copy.releaseAll();
            auto a=copy.press(50,3);
            auto b=copy.press(2,4);
            auto x=copy.press(40,2);
            assert(a && b && x && x->session=="other");
            c.reply(a->id+"-"+b->id+"-"+std::to_string(active)+"-"+std::to_string(releases));
        },{{},{"state"}});
        object.addMethod("Quit","","",[&loop](Call &c){
            c.reply();
            loop.post([&loop]{loop.quit();});
        });
    }
};
int main(){
    base::EventLoop loop;
    auto *bus=base::dbus::Connection::session(&loop);
    if(!bus) return 1;
    Fixture f;
    base::dbus::Object obj(bus,"/org/cutefish/Shortcuts1","org.cutefish.Shortcuts1");
    f.install(obj,loop);
    if(!obj.publish() || !bus->requestName("org.cutefish.Shortcuts1")) return 1;
    return loop.run();
}
CPP
g++ -std=c++20 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I "$candidate" -I "$src" -I "$root/cutefish-toolkit/src" -I "$root/systemd-dev/root/usr/include" \
    "$work/server.cpp" -lcutefish-toolkit-base -l:libsystemd.so.0 -pthread -o "$work/server"
export work
dbus-run-session -- bash <<'INNER'
set -euo pipefail
export ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1
svc=org.cutefish.Shortcuts1
path=/org/cutefish/Shortcuts1
"$work/server" &
pid=$!
trap 'kill "$pid" 2>/dev/null || true' EXIT
for i in {1..50}; do
    if busctl --user --no-pager introspect "$svc" "$path" >/dev/null 2>&1; then break; fi
    sleep .1
done
invoke() { busctl --user --timeout=4s call "$svc" "$path" "$svc" "$@"; }
state() {
    local actual
    actual=$(invoke State)
    echo "$actual"
    [[ "$actual" == "s \"$1\"" ]]
}
replace() { invoke ReplacePortalShortcuts 'sa(suuuus)' "$@"; }
old=mute-ptt-1-0
new=ptt-mute-0-1
swap=(s 2 mute 50 3 2 4 v1:1 ptt 2 4 50 3 v1:M)
reject() {
    local result
    result=$(replace "$@")
    [[ "$result" == 'b false' ]]
    state "$old"
}
state "$old"
invoke Mode bbb false true true
if gdbus call --session \
    --dest "$svc" \
    --object-path "$path" \
    --method "$svc.ReplacePortalShortcuts" \
    "s" \
    "[('mute', uint32 50, uint32 3, uint32 2, uint32 4, 'v1:1'), ('ptt', uint32 2, uint32 4, uint32 50, uint32 3, 'v1:M')]" \
    > "$work/denied.log" 2>&1; then

    echo "FAIL: unauthorized replacement accepted"
    exit 1
fi

cat "$work/denied.log"

grep -Fq 'org.freedesktop.DBus.Error.AccessDenied' \
    "$work/denied.log"

grep -Fq 'Unauthorized portal backend' \
    "$work/denied.log"

echo "PASS: unauthorized replacement rejected"
state "$old"
invoke Mode bbb true false true
reject "${swap[@]}"
invoke Mode bbb true true false
reject "${swap[@]}"
invoke Mode bbb true true true
echo 'PASS: simulated authorization, registration and processing gates'
reject s 0
reject s 2 mute 50 3 2 4 v1:1 ptt 2 4 50 3 stale
reject s 2 mute 50 3 2 4 v1:1 ptt 2 4 40 2 v1:X
reject s 2 mute 50 3 2 4 v1:1 ptt 2 4 2 4 v1:1
echo 'PASS: empty, stale snapshot, other session conflict and duplicate'
[[ $(replace "${swap[@]}") == 'b true' ]]
state "$new"
[[ $(replace "${swap[@]}") == 'b false' ]]
state "$new"
echo 'PASS: swap, one deactivation and stale retry'
invoke Quit
wait "$pid"
trap - EXIT
echo 'ALL NATIVE REPLACEMENT HANDLER TESTS PASSED'
INNER
