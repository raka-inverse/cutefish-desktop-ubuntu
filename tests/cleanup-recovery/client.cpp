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
int edges=0; std::string backend;
static int handle(sd_bus_message *m,void *,sd_bus_error *) {
    if(sd_bus_message_is_signal(m,api,"Activated")>0 || sd_bus_message_is_signal(m,api,"Deactivated")>0) {
        assert(sd_bus_message_has_signature(m,"osta{sv}")>0);
        assert(backend==sd_bus_message_get_sender(m) && sd_bus_message_get_destination(m) && dest==sd_bus_message_get_destination(m));
        const char *s,*id; uint64_t time=0;
        assert(sd_bus_message_read(m,"ost",&s,&id,&time)>0);
        assert(std::string(s)==session && std::string(id)=="ptt");
        assert(edges<2 && (edges ? time>=10u : time==10u));
        assert(sd_bus_message_is_signal(m,api,edges?"Deactivated":"Activated")>0);
        ++edges;
        return 1;
    }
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
    sd_bus *comp=nullptr,*services=nullptr;
    assert(sd_bus_open_user(&comp)>=0 && sd_bus_open_user(&services)>=0);
    assert(sd_bus_request_name(bus,"org.freedesktop.portal.Desktop",0)>0);
    assert(sd_bus_request_name(comp,"org.cutefish.Shortcuts1",0)>0);
    assert(sd_bus_request_name(services,"org.cutefish.Services",0)>0);
    for(auto *conn:{bus,comp,services}) {
        const char *name=nullptr;
        assert(sd_bus_get_unique_name(conn,&name)>=0);
        std::cout<<"owner "<<name<<std::endl;
    }
    assert(sd_bus_add_filter(bus,nullptr,handle,nullptr)>=0);
    assert(sd_bus_call_method(bus,svc,path,api,"CreateSession",nullptr,nullptr,"oosa{sv}",
        "/org/freedesktop/portal/desktop/request/1_42/edit",session,"org.example.Test",0)>=0);
    assert(sd_bus_call_method(bus,svc,"/test",ctl,"Seed",nullptr,nullptr,"")>=0);
    sd_bus_message *reply=nullptr;
    assert(sd_bus_call_method(bus,"org.freedesktop.DBus","/org/freedesktop/DBus",
        "org.freedesktop.DBus","GetNameOwner",nullptr,&reply,"s",svc)>=0);
    const char *owner=nullptr;
    assert(sd_bus_message_read(reply,"s",&owner)>0);
    backend=owner;
    sd_bus_message_unref(reply);
    sd_bus *fake=nullptr;
    assert(sd_bus_open_user(&fake)>=0);
    auto emit=[&](sd_bus *b,bool down,const char *id,uint64_t t,bool directed=true){
        sd_bus_message *m=nullptr;
        assert(sd_bus_message_new_signal(b,&m,"/org/cutefish/Shortcuts1/Portal",
            "org.cutefish.Shortcuts1.Portal",down?"Activated":"Deactivated")>=0);
        if(directed) assert(sd_bus_message_set_destination(m,backend.c_str())>=0);
        assert(sd_bus_message_append(m,"sst",session,id,t)>=0);
        assert(sd_bus_send(b,m,nullptr)>=0);
        sd_bus_message_unref(m);
        assert(sd_bus_flush(b)>=0);
        assert(sd_bus_call_method(b,svc,"/test","org.freedesktop.DBus.Peer","Ping",nullptr,nullptr,"")>=0);
    };
    emit(fake,true,"ptt",4);
    emit(comp,false,"ptt",1);
    emit(comp,true,"unknown",2);
    emit(comp,true,"ptt",3,false);
    emit(comp,true,"ptt",10);
    emit(comp,true,"ptt",11);
    emit(comp,false,"ptt",9);
    auto drain=[&] {
        int rc;
        while((rc=sd_bus_process(bus,nullptr))>0) {}
        assert(rc==0);
    };
    auto status=[&]() {
        sd_bus_message *msg=nullptr;
        assert(sd_bus_call_method(bus,svc,"/test",ctl,"Status",nullptr,&msg,"")>=0);
        unsigned key=0;
        int busy=0;
        assert(sd_bus_message_read(msg,"bu",&busy,&key)>0);
        sd_bus_message_unref(msg);
        drain();
        return key;
    };
    assert(status()==2 && edges==1);
    std::cout<<"PASS: PTT held before disconnect"<<std::endl;
    sd_bus_flush_close_unref(comp);
    for(int i=0;i<100 && edges<2;++i) {
        assert(sd_bus_wait(bus,20000)>=0);
        drain();
    }
    for(int i=0;i<200 && status()!=0;++i) usleep(10000);
    assert(status()==0 && edges==2);
    std::cout<<"PASS: no pending cleanup, transaction or active registration"<<std::endl;
    std::cout<<"PASS: synthetic release and local session close"<<std::endl;
    assert(sd_bus_request_name(fake,"org.cutefish.Shortcuts1",0)>0);
    emit(fake,true,"ptt",22);
    assert(status()==0 && edges==2);
    std::cout<<"PASS: replacement owner cannot reuse closed session"<<std::endl;
    assert(sd_bus_call_method(bus,svc,"/test",ctl,"Quit",nullptr,nullptr,"")>=0);
    sd_bus_flush_close_unref(fake);
    sd_bus_flush_close_unref(services);
    sd_bus_flush_close_unref(bus);
}
