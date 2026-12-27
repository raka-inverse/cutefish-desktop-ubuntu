#include "shortcutchangedsignal.h"
#include "fixture.h"
#include "base/event_loop.h"
#include <cassert>
#include <iostream>
#include <map>
using Real = ShortcutChangedSignal;
using Test = FixtureChangedSignal;
using API = Real::API;
using Front = Real::Frontend;
static const std::string path = "/org/freedesktop/portal/desktop/session/1_42/test";
struct Watch { std::string sender, dest; int count = 0; };

static int receive(sd_bus_message *m, void *data, sd_bus_error *)
{
    auto &w = *static_cast<Watch *>(data);
    assert(sd_bus_message_get_destination(m) && w.dest == sd_bus_message_get_destination(m));
    assert(w.sender == sd_bus_message_get_sender(m));
    assert(sd_bus_message_has_signature(m,"oa(sa{sv})") > 0);
    const char *value = nullptr;
    assert(sd_bus_message_read(m,"o",&value) > 0 && path == value);
    assert(sd_bus_message_enter_container(m,'a',"(sa{sv})") > 0);
    for (int i=0; i<2; ++i) {
        assert(sd_bus_message_enter_container(m,'r',"sa{sv}") > 0);
        assert(sd_bus_message_read(m,"s",&value) > 0);
        assert(std::string(value) == (i ? "ptt" : "mute"));
        assert(sd_bus_message_enter_container(m,'a',"{sv}") > 0);
        std::map<std::string,std::string> props;
        for (int j=0; j<2; ++j) {
            const char *key = nullptr;
            assert(sd_bus_message_enter_container(m,'e',"sv") > 0);
            assert(sd_bus_message_read(m,"sv",&key,"s",&value) > 0);
            assert(props.emplace(key,value).second);
            assert(sd_bus_message_exit_container(m) >= 0);
        }
        assert(props.at("description") == (i ? "Push to Talk" : "Toggle Mute"));
        assert(props.at("trigger_description") == (i ? "Ctrl + Space" : "Ctrl + Shift + M"));
        assert(sd_bus_message_exit_container(m) >= 0);
        assert(sd_bus_message_exit_container(m) >= 0);
    }
    assert(sd_bus_message_exit_container(m) >= 0);
    assert(sd_bus_message_at_end(m,1) > 0);
    ++w.count;
    return 0;
}
static std::string uniqueName(sd_bus *b)
{
    const char *n = nullptr;
    assert(sd_bus_get_unique_name(b,&n) >= 0 && n);
    return n;
}
static void barrier(sd_bus *b)
{
    sd_bus_message *reply = nullptr;
    assert(sd_bus_call_method(b,"org.freedesktop.DBus","/org/freedesktop/DBus",
        "org.freedesktop.DBus","GetId",nullptr,&reply,"") >= 0);
    sd_bus_message_unref(reply);
    int r;
    while ((r = sd_bus_process(b,nullptr)) > 0) {}
    assert(r == 0);
}
int main()
{
    cutefish::base::EventLoop loop;
    auto *bus = Real::Connection::session(&loop);
    assert(bus && bus->bus());
    sd_bus *receiver = nullptr, *observer = nullptr;
    assert(sd_bus_open_user(&receiver) >= 0 && sd_bus_open_user(&observer) >= 0);
    assert(sd_bus_request_name(receiver,Front::service,0) > 0);
    const auto owner = uniqueName(receiver);
    Watch target{uniqueName(bus->bus()),owner}, other{target.sender,uniqueName(observer)};
    assert(sd_bus_match_signal(receiver,nullptr,nullptr,API::path,API::interface,
        "ShortcutsChanged",receive,&target) >= 0);
    assert(sd_bus_match_signal(observer,nullptr,nullptr,API::path,API::interface,
        "ShortcutsChanged",receive,&other) >= 0);
    ShortcutApprovalBatch b;
    assert(b.add({"mute","Toggle Mute","Ctrl + Shift + M",50,3},"v1:50:3:109:pc:Ctrl + Shift + M"));
    assert(b.add({"ptt","Push to Talk","Ctrl + Space",57,2},"v1:57:2:32:pc:Ctrl + Space"));
    assert(!Test::send(bus,owner,path,b));
    assert(b.seal());
    assert(!Test::send(nullptr,owner,path,b));
    assert(!Test::send(bus,owner,"/invalid",b));
    assert(!Test::send(bus,Front::service,path,b));
    assert(!Test::send(bus,other.dest,path,b));
    assert(Front::ownsName(bus->bus(),owner));
    assert(!Real::send(bus,owner,path,b));
    std::cout << "PASS: invalid inputs and simulated frontend rejected by production helper" << std::endl;
    assert(Test::send(bus,owner,path,b));
    barrier(bus->bus()); barrier(receiver); barrier(observer);
    assert(target.count == 1 && other.count == 0);
    std::cout << "PASS: directed signal, exact payload, observer received nothing" << std::endl;
    assert(sd_bus_release_name(receiver,Front::service) >= 0);
    assert(sd_bus_request_name(observer,Front::service,0) > 0);
    assert(Front::ownsName(bus->bus(),other.dest));
    assert(!Test::send(bus,owner,path,b));
    barrier(bus->bus()); barrier(receiver); barrier(observer);
    assert(target.count == 1 && other.count == 0);
    std::cout << "PASS: stale frontend rejected, no rerouting" << std::endl;
    sd_bus_flush_close_unref(receiver);
    sd_bus_flush_close_unref(observer);
}
