#include "shortcutregistrationclient.h"
#include "base/event_loop.h"
#include <cassert>
#include <iostream>
using C=ShortcutRegistrationClient;
using O=C::Observed;
int main(int argc,char **argv) {
    assert(argc==3);
    const std::string owner=argv[1], mode=argv[2];
    cutefish::base::EventLoop loop;
    auto *bus=cutefish::base::dbus::Connection::session(&loop);
    assert(bus);
    C client(bus);
    ShortcutApprovalBatch a,b;
    assert(a.add({"mute","Mute","M",50,3},"v1:M"));
    assert(a.add({"ptt","Talk","1",2,4},"v1:1"));
    assert(a.seal());
    assert(b.add({"mute","Mute","1",2,4},"v1:1"));
    assert(b.add({"ptt","Talk","M",50,3},mode=="before"?"v1:bad":"v1:M"));
    assert(b.seal());
    int queries=0, writes=0;
    auto query=[&] {
        const O expected=mode=="before"?O::Before:mode=="after"?O::After:
            mode=="both"?O::Both:mode=="denied"?O::Unknown:O::Diverged;
        assert(client.queryReplacement(owner,mode=="missing"?"missing":"s",a,
            mode=="both"?a:b,[&,expected](O result){
                assert(!client.busy() && result==expected);
                ++queries;
                loop.quit();
            }));
    };
    const bool write=mode=="before" || mode=="after";
    if(write) {
        assert(client.replaceShortcuts(owner,"s",a,b,[&](C::Replacement result){
            assert(result==C::Replacement::Uncertain);
            ++writes;
            std::cout<<"PASS: timeout; querying same owner and connection"<<std::endl;
            query();
        }));
    } else query();
    const int rc=loop.run();
    assert(rc==0 && queries==1 && writes==int(write));
    std::cout<<"PASS: "<<mode<<std::endl;
}
