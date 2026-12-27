#include "shortcuteventstate.h"
#include <cassert>
#include <iostream>
int main()
{
    ShortcutEventState a,b;
    assert(!a.accepts("",true,1));
    assert(!a.accepts(std::string(257,'x'),true,1));
    assert(!a.accepts(std::string("a\0b",3),true,1));
    assert(!a.delivered("ptt",false,10));
    assert(a.accepts("ptt",true,10) && !a.active("ptt"));
    assert(a.delivered("ptt",true,10));
    for (int i=0;i<10000;++i)
        assert(!a.delivered("ptt",true,10+i));
    assert(a.active("ptt") && !b.active("ptt"));
    assert(b.delivered("ptt",true,10));
    assert(a.delivered("mute",true,11));
    assert(!a.delivered("ptt",false,9));
    assert(a.accepts("ptt",false,10010) && a.active("ptt"));
    assert(a.delivered("ptt",false,10010));
    assert(!a.delivered("ptt",false,10011));
    assert(!a.delivered("ptt",true,10009));
    assert(!a.active("ptt") && b.active("ptt") && a.active("mute"));
    std::cout<<"PASS: repeat suppression, stale events and session isolation\n";
    assert(a.delivered("ptt",true,10010));
    assert(a.delivered("ptt",false,10010));
    assert(b.delivered("ptt",false,10));
    ShortcutEventState fresh;
    assert(!fresh.delivered("ptt",false,10011));
    assert(fresh.delivered("ptt",true,0));
    for(int i=0;i<7;++i)
        assert(fresh.delivered(std::to_string(i),true,1));
    assert(!fresh.delivered("extra",true,1));
    assert(fresh.delivered("ptt",false,1));
    std::cout<<"PASS: same-ms transitions, fresh state and eight-action limit\n";
}
