// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "base/process.h"
#include "base/file.h"
#include "ui/drag.h"
#include "ui/path.h"
#include "ui/theme.h"
#include <sstream>
#include "ui/painter.h"
#include "ui/label.h"
#include <ctime>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <array>
#include <sys/statvfs.h>
namespace fm {
class DesktopTile final: public ui::View {
    int number;
    std::string id,file,type;
    ui::PointF origin,press;
    bool held=false,dragged=false;
    ui::Label *title,*value,*detail;
    std::unique_ptr<ui::Menu> menu;
    std::time_t retry=0;
    int span=1;
    bool analog=false,monoStyle=false;
    std::array<ui::Label*,50> labels{};
    ui::Label* part(int i,const std::string& t,double x,double y,double w,double h,double size){
        if(!labels[i]){
            labels[i]=addChild<ui::Label>();
            labels[i]->setTextAlignment(ui::Label::TextAlignment::Center);
            labels[i]->setColor(ui::Color{255,255,255,255});
        }
        auto *l=labels[i];l->setTextAlignment(ui::Label::TextAlignment::Center);l->setWeight(400);l->setText(t);l->setFontSize(size);double lh=l->sizeHint().height;l->setGeometry({x,y+std::round((h-lh)/2),w,lh});l->setVisible(true);return l;
    }
    ui::RectF highlight{};
    int gauge=-1;
    // Native widget cells are 178 logical pixels with a 16 pixel gutter.
    bool place(double x,double y){
        const auto area=parent()->localRect();
        const double w=span>1?372:178,h=span==3?372:178;
        double best=-1;
        ui::RectF next{};
        for(double row=52;row+h<=area.height-72;row+=194)
            for(double col=24;col+w<=area.width-12;col+=194){
                const auto distance=std::hypot(col-x,row-y);
                if(best>=0 && distance>=best)continue;
                ui::RectF candidate{col,row,w,h};
                if(blocked && blocked(candidate))continue;
                best=distance;
                next=candidate;
            }
        if(best<0)return false;
        if(next.x!=geometry().x||next.y!=geometry().y||w!=geometry().width||h!=geometry().height)
            setGeometry(next);
        return true;
    }
    bool night=false;
    std::string sky;
    std::array<std::string,6> hourly{};
    std::array<bool,6> darkHour{};
    static int minutes(const std::string& time){
        int h,m;
        if(std::sscanf(time.c_str(),"%d:%d",&h,&m)!=2||h<0||h>23||m<0||m>59)return -1;
        return h*60+m;
    }
    static bool daylight(int minute,int rise,int sunset){
        if(rise<0||sunset<0){rise=360;sunset=1080;}
        return rise<=sunset ? minute>=rise && minute<sunset : minute>=rise || minute<sunset;
    }
    void symbol(ui::Painter &p,double cx,double cy,double scale,const std::string& state,bool dark,double phase){
        if(state.empty())return;
        const ui::Color white{248,252,255,250};
        const ui::Color gold=monoStyle?white:ui::Color{255,213,96,255};
        auto pt=[&](double x,double y){return ui::PointF{cx+x*scale,cy+y*scale};};
        auto dot=[&](double x,double y,double r,ui::Color color){
            p.fillRoundedRect({cx+(x-r)*scale,cy+(y-r)*scale,2*r*scale,2*r*scale},r*scale,color);
        };
        auto line=[&](double x,double y,double a,double b,ui::Color color,double width){
            p.drawLine(pt(x,y),pt(a,b),color,width*scale);
        };
        const bool clear=state=="Clear",cloud=state=="Cloudy";
        const bool rain=state=="Rain"||state=="Drizzle"||state=="Thunderstorm";
        const double drift=1.3*std::sin(phase);
        if(clear||cloud){
            double x=clear?0:5,y=clear?0:-5;
            if(dark){
                // Crescent made from horizontal chords, leaving the background visible.
                for(int i=-7;i<=7;++i){
                    double half=std::sqrt(56.25-i*i);
                    double edge=std::min(half,4.8-std::sqrt(std::max(0.,49.-(i+3.)*(i+3.))));
                    if(edge>-half)line(x-half,y+i,x+edge,y+i,white,1.15);
                }
                dot(x+5,y-5,1+.4*std::sin(phase),white);
                dot(x+9,y-1,.8,white);
            }else{
                dot(x,y,4.6,gold);
                for(int i=0;i<8;++i){
                    double a=i*.785398163+.12*std::sin(phase);
                    line(x+6*std::cos(a),y+6*std::sin(a),x+9*std::cos(a),y+9*std::sin(a),gold,1.35);
                }
            }
        }
        if(clear)return;
        double y=cloud?3:-1;
        dot(drift-6,y,4,white);dot(drift-1,y-3,6,white);dot(drift+5,y-1,5,white);
        line(drift-6,y+1,drift+5,y+1,white,5);
        if(state=="Fog"){
            for(int i=0;i<2;++i)line(-7+drift,6+3*i,7+drift,6+3*i,white,1.25);
        }
        if(state=="Thunderstorm"){
            line(1,3,-2,7,gold,2);line(-2,7,2,7,gold,2);line(2,7,-1,11,gold,2);
        }
        if(rain||state=="Snow")for(int i=-1;i<=1;++i){
            if(!i&&state=="Thunderstorm")continue;
            double d=std::fmod(phase*2/3.14159265+2.+i*.33,1.);
            double x=i*5.,v=5+4*d;
            if(rain)line(x,v,x-1,v+2,monoStyle?white:ui::Color{139,226,255,250},1.35);
            else dot(x+drift,v,.95,white);
        }
    }
    void open(){
        if(type=="Weather")base::Process::startDetached("cutefish-weather",{std::ifstream(file+".follow")?"home":id});
        else if(type=="Calendar")base::Process::startDetached("cutefish-calendar");
        else if(type=="Clock")base::Process::startDetached("cutefish-clock");
        else if(type=="Battery")base::Process::startDetached("cutefish-settings",{"-m","battery"});
        else if(type=="Storage")base::Process::startDetached("cutefish-disk-utility");
        else base::Process::startDetached("cutefish-system-monitor");
    }
public:
    std::function<bool(ui::RectF)> blocked;
    std::function<void()> changed;
    explicit DesktopTile(int n):number(n),id(std::to_string(n)),file(homePath()+"/.config/cutefish/rc2/widget-"+id){
        title=addChild<ui::Label>();value=addChild<ui::Label>();detail=addChild<ui::Label>();
        for(auto *l:{title,value,detail})l->setColor(ui::Color{248,250,255,255});
        title->setWeight(600);value->setFontSize(26);value->setWeight(600);
        setVisible(false);
    }
    bool configured() const {return !type.empty();}
    bool animated() const {return isVisible()&&type=="Weather"&&!sky.empty();}
    void restore(){
        if(held||type.empty())return;
        auto r=parent()->localRect();
        int cols=std::max(1,int((r.width-30)/194));
        double x=24+194*(number%cols),y=52+194*(number/cols);
        if(number==2 && span>1){x=24;y=246;}
        double a,b;
        if(std::ifstream(file+".xy")>>a>>b && std::isfinite(a) && std::isfinite(b)){x=a;y=b;}
        setVisible(place(x,y));
    }
    void sync(){
        std::ifstream f(file);
        std::string t,a,b,c;
        if(!std::getline(f,t)||t.empty()){setVisible(false);type.clear();return;}
        int next=1;std::ifstream(file+".size")>>next;next=std::clamp(next,1,3);
        if(t!=type||span!=next||!isVisible()){type=t;span=next;restore();}
        if(!isVisible())return;
        bool follow=t=="Weather" && bool(std::ifstream(file+".follow"));
        if(follow){f.close();f.open(homePath()+"/.config/cutefish/rc2/widget-home");std::string discard;std::getline(f,discard);}
        std::array<std::string,6> hours{};std::string range;gauge=-1;
        auto now=std::time(nullptr);
        a=t;
        if(t=="Weather"){
            if(!std::getline(f,a))a="Weather";
            if(!std::getline(f,b))b="Set city";
            std::getline(f,c);
            std::string skip;std::getline(f,skip);std::getline(f,skip);
            long long stamp=0;
            bool has=bool(f>>stamp);
            sky.clear();hourly.fill({});night=false;
            if(has){
                std::getline(f,skip);
                std::string local,sun,rise,set;
                std::getline(f,local);std::getline(f,skip);std::getline(f,sun);
                std::istringstream solar(sun);
                solar>>skip>>rise>>skip>>set;
                int start=minutes(rise),end=minutes(set);
                int current=local.size()>=16?minutes(local.substr(11,5)):-1;
                if(stamp>0&&current>=0){
                    sky=c;
                    auto elapsed=std::max(0LL,static_cast<long long>(now)-stamp)/60;
                    night=!daylight(int((current+elapsed)%1440),start,end);
                }
                for(int i=10;i<20;++i)std::getline(f,skip);
                for(auto &hour:hours)std::getline(f,hour);
                std::getline(f,range);
                for(int i=0;i<6;++i){
                    std::string at,deg;
                    std::istringstream line(hours[i]);
                    line>>at>>deg>>hourly[i];
                    darkHour[i]=!daylight(minutes(at),start,end);
                }
            }
            if(has && stamp<now-1800){
                c+=" · saved";
                if(now>=retry){retry=now+1800;base::Process::startDetached("cutefish-weather",{follow?"home":id,"--refresh"});}
            }
        }else if(t=="Clock"||t=="Calendar"){
            auto tm=*std::localtime(&now);
            char buf[128]={};
            std::strftime(buf,sizeof buf,t=="Clock"?"%H:%M":"%d %b",&tm);b=buf;
            std::strftime(buf,sizeof buf,t=="Clock"?"%a, %d %B":"%A · %Y",&tm);c=buf;
        }else if(t=="Battery"){
            b="—";
            for(auto bat:{"BAT0","BAT1","BAT2"}){
                std::string dir=std::string("/sys/class/power_supply/")+bat;
                int v;
                if(std::ifstream(dir+"/capacity")>>v){gauge=v;b=std::to_string(v)+"%";std::getline(std::ifstream(dir+"/status"),c);break;}
            }
        }else if(t=="Memory"){
            std::ifstream mem("/proc/meminfo");std::string key,unit;long long amount,total=0;
            while(mem>>key>>amount>>unit){
                if(key=="MemTotal:")total=amount;
                if(key=="MemAvailable:" && total){gauge=int(100-amount*100/total);b=std::to_string(gauge)+"%";c="RAM in use";break;}
            }
        }else if(t=="Storage"){
            struct statvfs st{};
            if(!statvfs(homePath().c_str(),&st)){if(st.f_blocks)gauge=int(100-100*st.f_bavail/st.f_blocks);b=std::to_string((st.f_bavail*st.f_frsize)>>30)+" GiB";c="Home · available";}
        }else{setVisible(false);return;}
        auto tm=*std::localtime(&now);double w=geometry().width,h=geometry().height;
        monoStyle=bool(std::ifstream(file+".mono"));
        analog=t=="Clock"&&!std::ifstream(file+".digital");
        bool calendar=t=="Calendar";
        for(auto *l:{title,value,detail})l->setVisible(!calendar&&!analog);
        int used=0;
        if(calendar){
            char month[64]={};std::strftime(month,sizeof month,"%B %Y",&tm);
            part(used++,month,8,6,w-16,h*.16,h*.081)->setWeight(650);
            const char *days[]={"M","T","W","T","F","S","S"};
            double cw=(w-18)/7,ch=(h-11)*.81/7,y=h*.19;
            for(int j=0;j<7;++j)part(used++,days[j],9+j*cw,y,cw,ch,ch*.55);
            int day=tm.tm_mday;
            tm.tm_mday=1;tm.tm_isdst=-1;std::mktime(&tm);int offset=(tm.tm_wday+6)%7;
            tm.tm_mon++;tm.tm_mday=0;tm.tm_isdst=-1;std::mktime(&tm);
            for(int n=1;n<=tm.tm_mday;++n){
                int k=n-1+offset;double x=9+(k%7)*cw,dy=y+(1+k/7)*ch;
                part(used++,std::to_string(n),x,dy,cw,ch,ch*.60);
                if(n==day)highlight={x+(cw-ch)/2,dy,ch,ch};
            }
        }else if(analog){
            double radius=std::min(w,h)*.31;
            for(int i=1;i<=12;++i){
                auto angle=i*3.14159265/6;
                part(used++,std::to_string(i),w/2+radius*std::sin(angle)-21,h/2-radius*std::cos(angle)-14,42,28,radius*.215);
            }
        }else if(t=="Weather"&&span>1){
            part(used++,range,w-154,38,138,22,13)->setTextAlignment(ui::Label::TextAlignment::Right);
            for(int i=0;i<6;++i){
                std::istringstream in(hours[i]);std::string clock,deg,state;in>>clock>>deg>>state;
                if(clock.empty())continue;
                double x=12+i*58;
                part(used++,clock,x,h-101,58,20,12);

                part(used++,deg,x,h-51,58,20,13);
            }
        }
        for(;used<int(labels.size());++used)if(labels[used])labels[used]->setVisible(false);
        title->setText(a);value->setText(b);detail->setText(c);
        value->setFontSize(t=="Weather"?34:26);value->setWeight(t=="Weather"?400:600);
        detail->setTextAlignment(t=="Weather"&&span>1?ui::Label::TextAlignment::Right:ui::Label::TextAlignment::Left);
        setOpacity(window()&&!window()->isActive()?.90:1.);
        requestLayout();requestPaint();
    }
    bool acceptsPointer() const override{return true;}
    void layout() override{
        double w=geometry().width,h=geometry().height;
        bool wide=type=="Weather"&&span>1;
        title->setGeometry({16,14,wide?w/2-42:w-32,24});
        value->setGeometry({16,32,wide?w/2-42:w-32,54});
        detail->setGeometry(type=="Weather"&&span>1 ? ui::RectF{w-151,14,135,24}:ui::RectF{16,h-47,w-32,28});
    }
    void paint(ui::Painter& p) override{
        auto r=localRect();double w=r.width,h=r.height;
        const ui::Color white{255,255,255,245};
        bool mono=monoStyle;
        auto top=mono?ui::Color{95,100,109,118}:type=="Weather"?(night?ui::Color{19,53,109,216}:ui::Color{20,99,173,196}):ui::Color{53,87,119,140};
        auto bottom=mono?ui::Color{27,30,34,164}:type=="Weather"?(night?ui::Color{9,28,65,215}:ui::Color{16,54,101,169}):ui::Color{16,39,71,166};
        p.fillRoundedRect(r,24,ui::LinearGradient::vertical(r,top,bottom));
        p.drawRoundedRect(r,{24},{0,0,0,0},1,ui::Color{255,255,255,112});
        if(animated()){
            double phase=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count()*1.6;
            if(span==1)symbol(p,w-37,94,2.25,sky,night,phase);
            else{
                symbol(p,w/2,span==3?143:39,span==3?4.3:1.45,sky,night,phase);
                for(int i=0;i<6;++i)symbol(p,41+i*58,h-65,.84,hourly[i],darkHour[i],phase);
            }
        }
        if(type=="Calendar")p.fillRoundedRect(highlight,highlight.height/2,monoStyle?ui::Color{105,112,125,255}:ui::Color{246,78,76,255});
        if(gauge>=0){
            p.fillRoundedRect({16,105,w-32,7},3.5,ui::Color{255,255,255,70});
            p.fillRoundedRect({16,105,(w-32)*std::clamp(gauge,0,100)/100.,7},3.5,white);
        }
        if(analog){
            double x=w/2,y=h/2,radius=std::min(w,h)*.425;

            auto point=[&](double n,double len){double a=n*3.14159265/30;return ui::PointF{x+std::sin(a)*radius*len,y-std::cos(a)*radius*len};};
            for(int i=0;i<60;++i)p.drawLine(point(i,i%5?.94:.90),point(i,.97),white,i%5?0.7:1.7);
            auto now=std::time(nullptr);auto tm=*std::localtime(&now);
            p.drawLine({x,y},point(tm.tm_hour*5+tm.tm_min/12.,.49),white,4);
            p.drawLine({x,y},point(tm.tm_min,.70),white,2.5);
            p.fillRoundedRect({x-3,y-3,6,6},3,ui::Color{255,155,47,255});
        }
    }
    void pointerPress(const ui::PointerEvent& e) override{
        press=mapToWindow(e.position);origin={geometry().x,geometry().y};
        held=e.button==ui::MouseButton::Left;dragged=false;
        if(e.button!=ui::MouseButton::Right)return;
        menu=std::make_unique<ui::Menu>();
        if(type=="Weather"){
            menu->addItem("Edit Weather…",[this]{base::Process::startDetached("cutefish-weather",{id});});
            menu->addItem("Follow Weather",[this]{base::file::writeAtomically(file+".follow","1");sync();});
        }
        if(type=="Clock")menu->addItem(analog?"Digital":"Analog",[this]{
            if(analog)base::file::writeAtomically(file+".digital","1");else std::remove((file+".digital").c_str());sync();
        });
        menu->addItem(monoStyle?"Full Color":"Monochrome",[this]{
            if(monoStyle)std::remove((file+".mono").c_str());else base::file::writeAtomically(file+".mono","1");
            sync();
        });
        for(int i=1;i<=3;++i)menu->addItem(i==1?"Small":i==2?"Medium":"Large",[this,i]{base::file::writeAtomically(file+".size",std::to_string(i));sync();});
        menu->addItem("Edit Widgets…",[]{base::Process::startDetached("cutefish-widgets");});
        menu->addItem("Remove Widget",[this]{std::remove(file.c_str());sync();});
        menu->popup(window(),press);
    }
    void pointerMove(const ui::PointerEvent& e) override{
        if(!held)return;
        auto pt=mapToWindow(e.position);
        double x=pt.x-press.x,y=pt.y-press.y;
        if(!dragged && std::hypot(x,y)<6)return;
        dragged=true;place(origin.x+x,origin.y+y);if(changed)changed();
    }
    void pointerRelease(const ui::PointerEvent&) override{
        if(!held)return;
        held=false;
        if(!dragged){open();return;}
        place(geometry().x,geometry().y);
        base::file::writeAtomically(file+".xy",std::to_string(geometry().x)+" "+std::to_string(geometry().y));
        if(changed)changed();
    }
};
}
