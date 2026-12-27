#include "portal_shortcut_replacement.h"
#include <cassert>
#include <iostream>
#ifdef CHECK_TOOLKIT
#include "base/dbus_types.h"
#endif
int main() {
    using R = cutefish::accelerators::PortalShortcutReplacement;
    R::Registry registry;
    assert(registry.add({"s","mute",50,3}));
    assert(registry.add({"s","ptt",2,4}));
    assert(registry.press(50,3));
    R::Rows rows{{"mute",50,3,2,4,"v1:a"},{"ptt",2,4,50,3,"v1:b"}};
#ifdef CHECK_TOOLKIT
    using Type = cutefish::base::dbus::Type<R::Rows>;
    assert(Type::signature()=="a(suuuus)");
    R::Rows decoded;
    assert(Type::fromVariant(Type::toVariant(rows),decoded));
    assert(decoded==rows);
    std::cout<<"PASS: Toolkit tuple round trip\n";
#endif
    R::Bindings released;
    auto check=[](uint32_t c,uint32_t m,const std::string &s) {
        return (c==2 && m==4 && s=="v1:a") || (c==50 && m==3 && s=="v1:b");
    };
    auto bad=rows;
    std::get<5>(bad.back())="stale";
    assert(!R::apply(registry,"s",bad,check,released));
    assert(registry.isActive(50) && released.empty());
    assert(!R::apply(registry,"s",{},check,released));
    assert(!R::apply(registry,"s",R::Rows(9,rows[0]),check,released));
    assert(!R::apply(registry,"wrong",rows,check,released));
    assert(R::apply(registry,"s",rows,check,released));
    assert(released.size()==1 && released[0].id=="mute");
    assert(!registry.isActive(50));
    assert(!R::apply(registry,"s",rows,check,released));
    assert(registry.press(50,3)->id=="ptt");
    std::cout<<"PASS: rejected snapshot, size, session, key swap, release and stale retry\n";
}
