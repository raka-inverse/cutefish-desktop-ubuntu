#include "portal_shortcut_registry.h"
#include <cassert>
#include <iostream>
using R = cutefish::accelerators::PortalShortcutRegistry;
using B = R::Binding;
using V = std::vector<B>;
int main()
{
    R r;
    const V original{{"a","mute",50,3},{"a","ptt",2,4},{"a","cam",49,3}};
    for (const auto &b : original) assert(r.add(b));
    assert(r.add({"b","other",50,4}));
    assert(r.add({"b","reserved",40,2}));
    assert(r.press(50,3));
    assert(r.press(49,3));
    V swapped{{"a","mute",2,4},{"a","ptt",50,3},{"a","cam",49,3}};
    V out{{"marker","marker",1,0}};
    const auto reject = [&](V before, V after) {
        assert(!r.replaceSession("a",before,after,out));
        assert(out.size()==1 && out.front().session=="marker");
        assert(r.isActive(50) && r.isActive(49));
        B b;
        assert(r.press(2,4) && r.release(2,b) && b.id=="ptt");
    };
    auto bad = swapped;
    bad[1].keycode=40; bad[1].modifiers=2; reject(original,bad);
    bad=swapped; bad[1]=bad[0]; reject(original,bad);
    bad=swapped; bad[1].id="mute"; reject(original,bad);
    bad=swapped; bad[1].id="extra"; reject(original,bad);
    bad=swapped; bad[0].session="b"; reject(original,bad);
    bad=swapped; bad[0].keycode=0; reject(original,bad);
    bad=swapped; bad[0].modifiers=16; reject(original,bad);
    bad=swapped; bad.pop_back(); reject(original,bad);
    reject(swapped,original);
    std::cout<<"PASS: conflicts, invalid requests and stale state rejected\n";
    assert(r.replaceSession("a",original,swapped,out));
    assert(out.size()==1 && out[0].id=="mute" && out[0].keycode==50);
    assert(!r.isActive(50) && r.isActive(49));
    B b;
    assert(!r.release(50,b));
    assert(r.release(49,b) && b.id=="cam");
    assert(r.press(50,3) && r.release(50,b) && b.id=="ptt");
    assert(r.press(2,4) && r.release(2,b) && b.id=="mute");
    std::cout<<"PASS: atomic key swap and selective release\n";
    assert(r.press(50,4));
    assert(r.replaceSession("a",swapped,original,out) && out.empty());
    assert(r.release(50,b) && b.session=="b");
    assert(r.press(40,2) && r.release(40,b) && b.id=="reserved");
    assert(r.press(50,3));
    assert(r.replaceSession("a",original,original,out) && out.empty());
    assert(r.release(50,b) && b.id=="mute");
    std::cout<<"PASS: other sessions and unchanged keys preserved\n";
    for (int i=0;i<5000;++i) {
        assert(r.replaceSession("a",original,swapped,out));
        assert(r.replaceSession("a",swapped,original,out));
    }
    std::cout<<"PASS: 10000 replacements\n";
}
