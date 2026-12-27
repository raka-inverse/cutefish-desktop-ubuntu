#include "shortcutregistrationclient.h"
#include "base/event_loop.h"
#include <cassert>
#include <iostream>
using C = ShortcutRegistrationClient;
using R = C::Replacement;
using B = ShortcutApprovalBatch;
int main(int argc,char **argv) {
    assert(argc==3);
    const std::string owner=argv[1], mode=argv[2];
    cutefish::base::EventLoop loop;
    auto *bus=cutefish::base::dbus::Connection::session(&loop);
    assert(bus);
    C client(bus);
    B a,b,bad;
    assert(a.add({"mute","Mute","M",50,3},"v1:M"));
    assert(a.add({"ptt","Talk","1",2,4},"v1:1"));
    assert(a.seal());
    assert(b.add({"mute","Mute","1",2,4},"v1:1"));
    assert(b.add({"ptt","Talk","M",50,3},mode=="invalid"?"v1:wrong":"v1:M"));
    assert(b.seal());
    assert(bad.add({"mute","Modified","1",2,4},"v1:1"));
    assert(bad.add({"ptt","Talk","M",50,3},"v1:M"));
    assert(bad.seal());
    auto unexpected=[](R){assert(false);};
    assert(!client.replaceShortcuts(owner,"s",a,bad,unexpected));
    assert(!client.replaceShortcuts(owner,"s",a,B{},unexpected));
    assert(!client.replaceShortcuts("org.cutefish.Shortcuts1","s",a,b,unexpected));
    int calls=0;
    const R expected=mode=="commit"?R::Committed:
        mode=="timeout"?R::Uncertain:R::Rejected;
    assert(client.replaceShortcuts(owner,"s",a,b,[&](R r){
        assert(!client.busy() && ++calls==1 && r==expected);
        loop.quit();
    }));
    assert(client.busy());
    assert(!client.replaceShortcuts(owner,"s",a,b,unexpected));
    const int result=loop.run();
    assert(result==0 && calls==1);
    std::cout<<"PASS: "<<mode<<" and client lifecycle\n";
}
