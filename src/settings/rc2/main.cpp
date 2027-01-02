// SPDX-License-Identifier: BSD-3-Clause
#include "base/file.h"
#include "base/file_watcher.h"
#include "base/json.h"
#include "base/paths.h"
#include "base/process.h"
#include "base/thread_pool.h"
#include "ui/application.h"
#include "ui/drag.h"
#include "ui/button.h"
#include "ui/icon.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/path.h"
#include "ui/text_field.h"
#include "ui/theme.h"
#include "ui/window.h"
#include "ui/window_header.h"
#include <curl/curl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>
using namespace cutefish;
using std::string;
using std::to_string;
using Lines=std::vector<string>;
using Json=base::json::Value;
namespace fs=std::filesystem;
static string root(){return base::paths::home()+"/.config/cutefish/rc2/";}
static string path(const string& id){return root()+"widget-"+id;}
static Lines readLines(const string& id){
    std::ifstream in(path(id));Lines lines;
    for(string s;std::getline(in,s);)lines.push_back(s);
    return lines;
}
static bool save(const string &id,const Lines &lines){
    string data;
    for(auto s:lines){
        for(char &c:s)if(c=='\n'||c=='\r')c=' ';
        data+=s+"\n";
    }
    return base::file::writeAtomically(path(id),data);
}
struct Guard{
    int fd;
    explicit Guard(string id):fd(::open((path(id)+".lock").c_str(),O_CREAT|O_RDWR|O_CLOEXEC,0600)){
        if(fd>=0 && flock(fd,LOCK_EX)!=0){::close(fd);fd=-1;}
    }
    ~Guard(){if(fd>=0)::close(fd);}
};
static bool persist(const string& id,const Lines& d){
    if(d.size()<6)return false;
    Guard lock(id);if(lock.fd<0)return false;
    auto old=readLines(id);
    if(id!="home" && (old.empty()||old[0]!="Weather"))return false;
    if(old.size()>=8 && old[4]==d[4] && old[5]==d[5])return true;
    return save(id,{"Weather",d[1],"—","Forecast pending",d[4],d[5],"0","Offline"});
}
static bool commitForecast(const string& id,const Lines& original,const Lines& updated){
    Guard lock(id);
    return lock.fd>=0 && readLines(id)==original && save(id,updated);
}
static string esc(const string &s){
    string result;const char* hex="0123456789ABCDEF";
    for(unsigned char c:s){
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9'))result+=char(c);
        else{result+='%';result+=hex[c>>4];result+=hex[c&15];}
    }
    return result;
}
static size_t collect(char *data,size_t n,size_t count,void *ptr){
    auto &s=*static_cast<string*>(ptr);
    if(s.size()+n*count>1024*1024)return 0;
    s.append(data,n*count);return n*count;
}
static Json get(const string &url){
    auto *h=curl_easy_init();if(!h)return {};
    string body;
    curl_easy_setopt(h,CURLOPT_URL,url.c_str());
    curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,collect);
    curl_easy_setopt(h,CURLOPT_WRITEDATA,&body);
    curl_easy_setopt(h,CURLOPT_USERAGENT,"CutefishWeather/3.1");
    curl_easy_setopt(h,CURLOPT_TIMEOUT,12L);
    curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(h,CURLOPT_FAILONERROR,1L);
    auto result=curl_easy_perform(h);
    curl_easy_cleanup(h);
    if(result!=CURLE_OK)return {};
    return Json::parse(body).value_or(Json{});
}
static string condition(int c){
    if(c==0)return "Clear";
    if(c<=3)return "Cloudy";
    if(c<50)return "Fog";
    if(c<60)return "Drizzle";
    if(c<70 || (c>=80&&c<=82))return "Rain";
    return c<95?"Snow":"Thunderstorm";
}
static Lines forecast(const Lines& d,bool force=false){
    if(d.size()<6)return {};
    auto cache="forecast-"+esc(d[4])+"_"+esc(d[5]);
    Guard lock(cache);
    auto cached=readLines(cache);
    auto age=cached.size()==27 ? std::difftime(std::time(nullptr),std::strtoll(cached[6].c_str(),nullptr,10)) : -1;
    if(!force && age>=0 && age<1800){
        cached[1]=d[1];return cached;
    }
    auto j=get("https://api.open-meteo.com/v1/forecast?latitude="+esc(d[4])+"&longitude="+esc(d[5])+
        "&timezone=auto&hourly=temperature_2m,weather_code&current=temperature_2m,relative_humidity_2m,wind_speed_10m,weather_code&daily=temperature_2m_min,temperature_2m_max,weather_code,sunrise,sunset&forecast_days=10");
    const auto &c=j["current"],&a=j["daily"];
    if(!c["temperature_2m"].isNumber()||a["time"].toArray().size()!=10)return {};
    auto degrees=[](const Json& v){return to_string(std::lround(v.toDouble()))+"°";};
    auto time=c["time"].toString();std::replace(time.begin(),time.end(),'T',' ');
    Lines out={"Weather",d[1],degrees(c["temperature_2m"])+"C",condition(int(c["weather_code"].toInt())),
               d[4],d[5],to_string(std::time(nullptr)),time+" "+j["timezone"].toString()};
    out.push_back("Humidity "+to_string(c["relative_humidity_2m"].toInt())+"%     Wind "+to_string(std::lround(c["wind_speed_10m"].toDouble()))+" km/h");
    auto hh=[](string s){return s.size()>11?s.substr(11):"—";};
    out.push_back("Sunrise "+hh(a["sunrise"][size_t(0)].toString())+"     Sunset "+hh(a["sunset"][size_t(0)].toString()));
    for(size_t i=0;i<10;++i){
        auto day=a["time"][i].toString();
        out.push_back((i==0?"Today":day.size()==10?day.substr(5):day)+"      "+condition(int(a["weather_code"][i].toInt()))+"      "+
                      degrees(a["temperature_2m_min"][i])+"   /   "+degrees(a["temperature_2m_max"][i]));
    }
    auto &hour=j["hourly"];
    const auto hourCount=hour["time"].toArray().size();
    for(size_t i=0;i<hourCount&&out.size()<26;++i){
        auto stamp=hour["time"][i].toString();
        if(stamp.size()<16 || stamp<c["time"].toString())continue;
        out.push_back(stamp.substr(11,5)+" "+degrees(hour["temperature_2m"][i])+" "+condition(int(hour["weather_code"][i].toInt())));
    }
    out.push_back("H "+degrees(a["temperature_2m_max"][size_t(0)])+"   L "+degrees(a["temperature_2m_min"][size_t(0)]));
    if(out.size()!=27)return {};
    if(lock.fd>=0)save(cache,out);
    return out;
}
static string favId(const Lines &d){return "city-"+esc(d[4])+"_"+esc(d[5]);}
static bool dark(){return ui::Theme::current().darkMode;}
static ui::Color frost(){return dark()?ui::Color{255,255,255,24}:ui::Color{255,255,255,118};}
class Tile final:public ui::View{
public:
    ui::Label *name=addChild<ui::Label>(),*sub=addChild<ui::Label>();
    ui::ThemeIcon *icon=addChild<ui::ThemeIcon>("",26);
    std::function<void()> action;
    std::function<string()> dragType;
    ui::PointF pressed;
    bool armed=false;
    int clicks=0;
    void pointerPress(const ui::PointerEvent& e)override{armed=e.button==ui::MouseButton::Left;pressed=e.position;clicks=e.clickCount;}
    void pointerMove(const ui::PointerEvent& e)override{
        if(!armed||!dragType||std::hypot(e.position.x-pressed.x,e.position.y-pressed.y)<8)return;
        armed=false;ui::DragSource d;d.mimeTypes={dragType()};d.actions=ui::CopyAction;
        d.data=[](const string&){return string("add");};
        startDrag(std::move(d));
    }
    bool selected=false;
    Tile(){setTracksHover(true);name->setWeight(600);sub->setFontSize(11);}
    void set(string a,string b,string glyph,bool active=false){
        name->setText(a);sub->setText(b);icon->setIconName(glyph);selected=active;requestPaint();
    }
    void layout() override{
        double h=geometry().height,w=geometry().width;
        icon->setGeometry({12,(h-26)/2,26,26});
        name->setGeometry({48,h/2-20,w-55,21});sub->setGeometry({48,h/2+1,w-55,18});
    }
    void paint(ui::Painter &p) override{
        p.drawRoundedRect(localRect(),{14},selected?ui::Color{32,127,240,222}:isHovered()?ui::Color{90,150,240,88}:frost(),1,ui::Color{255,255,255,40});
        name->setColor(selected?ui::Color{255,255,255,255}:ui::Theme::current().text);
        sub->setColor(selected?ui::Color{255,255,255,220}:ui::Theme::current().text);
    }
    bool acceptsPointer()const override{return true;}
    void hoverMove(const ui::PointerEvent&) override{requestPaint();}
    void pointerLeave() override{requestPaint();}
    void pointerRelease(const ui::PointerEvent& e)override{
        if(armed&&e.button==ui::MouseButton::Left&&localRect().contains(e.position)&&action){auto fn=action;fn();}
    }
};
class PanelTitle final : public ui::View {
    ui::Label* text;
public:
    explicit PanelTitle(const string& name) : text(addChild<ui::Label>(name)) {
        text->setWeight(650);
    }
    ui::SizeF sizeHint() const override { return text->sizeHint(); }
    void layout() override {
        const double h = text->sizeHint().height;
        text->setGeometry({0, (geometry().height - h) / 2.0, geometry().width, h});
    }
};

class Panel:public ui::View{
public:
    ui::WindowHeader *header=addChild<ui::WindowHeader>();
    ui::Label* hint=addChild<ui::Label>();
    Panel(const string& name){
        header->setMaximizeEnabled(false);
        header->setContent<PanelTitle>(name);
        hint->setFontSize(12);
    }
    int lastMode=-1;
    void paint(ui::Painter& p) override{
        if(window() && lastMode!=int(dark())){
            lastMode=int(dark());
            ui::GlassMaterial material;material.blurSigma=12;material.tintAlpha=dark()?.42:.50;
            material.tintRed=material.tintGreen=material.tintBlue=dark()?.12:.95;
            window()->setBackgroundGlass(material);
        }
        auto rect=localRect();
        bool glass=window()&&window()->backgroundGlassAvailable();
        auto top=dark()?ui::Color{82,134,182,76}:ui::Color{143,206,253,115};
        if(!glass)p.fillRoundedRect(rect,18,ui::Theme::current().secondBackground);
        p.fillRoundedRect(rect,18,ui::LinearGradient::vertical(rect,top,{108,170,240,8}));
        p.drawRoundedRect(rect,{18},{0,0,0,0},1,ui::Color{255,255,255,77});
    }
    void layout() override{
        header->setGeometry({0,0,geometry().width,40});
        hint->setGeometry({22,geometry().height-36,geometry().width-44,25});
    }
};
#include "ui/menu.h"

#include <cstdlib>
static Lines loadCities(){
    Lines ids;std::error_code ec;
    for(fs::directory_iterator it(root(),ec),end;!ec&&it!=end;it.increment(ec)){
        auto s=it->path().filename().string();
        if(s.starts_with("widget-city-") && readLines(s.substr(7)).size()>=6)ids.push_back(s.substr(7));
    }
    std::sort(ids.begin(),ids.end());return ids;
}
static void importCities(){
    std::ifstream old(root()+"cities.ini");
    if(!old||fs::exists(root()+"imported-v1"))return;
    string line;bool ok=true;
    while(std::getline(old,line)){
        auto pos=line.find("=Weather, ");if(pos==string::npos)continue;
        Lines d;std::istringstream parts(line.substr(pos+1));string field;
        while(std::getline(parts,field,',')){if(field.starts_with(' '))field.erase(0,1);d.push_back(field);}
        if(d.size()!=6||d[4].empty()||d[5].empty())continue;
        if(!fs::exists(path(favId(d))))ok=save(favId(d),d)&&ok;
    }
    if(ok)base::file::writeAtomically(root()+"imported-v1","1");
}
static bool stale(const Lines& d){
    return d.size()>=8 && std::time(nullptr)-std::strtoll(d[6].c_str(),nullptr,10)>=1800;
}
class Weather final:public Panel {
    string id;
    ui::Label *hours=addChild<ui::Label>();
    ui::TextField *query=addChild<ui::TextField>();
    ui::Button *find=addChild<ui::Button>("Search"),*apply=addChild<ui::Button>("Save city"),
        *favorites=addChild<ui::Button>("Saved cities"),*star=addChild<ui::Button>("☆ Favorite"),
        *credit=addChild<ui::Button>("Open-Meteo · GeoNames");
    ui::Label *place=addChild<ui::Label>(),*temp=addChild<ui::Label>(),*info=addChild<ui::Label>();
    std::array<Tile*,10> cards{};
    std::vector<Lines> matches;
    int selected=-1;
    std::unique_ptr<ui::Menu> menu;
    base::Job work;
    void saved(){
        auto d=readLines(id);selected=-1;matches.clear();
        place->setText(d.size()>=8?d[1]:"Choose a location");
        temp->setText(d.size()>=8?d[2]:"—");
        info->setText(d.size()>=8?d[3]+"   ·   "+d[7]:"Search by city, then save your selection.");
        string strip;
        if(d.size()>=27)for(int i=20;i<26;++i)strip+=d[i].substr(0,d[i].find(' ',6))+"    ";
        hours->setText(strip);
        if(d.size()>=27)info->setText(d[3]+"   ·   "+d[26]+"   ·   "+d[7]);
        star->setEnabled(d.size()>=8);
        star->setText(d.size()>=8&&fs::exists(path(favId(d)))?"★ Remove":"☆ Favorite");
        apply->setText("Refresh");apply->setEnabled(d.size()>=8);
        for(int i=0;i<10;++i){
            bool exists=d.size()>size_t(10+i);
            cards[i]->setVisible(exists);
            if(exists){
                auto text=d[10+i];auto pos=text.find("      ");
                auto name=text.substr(0,pos),desc=pos==string::npos?string():text.substr(pos+6);
                string icon=desc.starts_with("Clear")?"weather-clear":desc.starts_with("Rain")?"weather-showers":desc.starts_with("Snow")?"weather-snow":"weather-overcast";
                cards[i]->set(name,desc,icon);
            }
        }
        hint->setText(d.size()>9?d[8]+"   ·   "+d[9]:"");
    }
    void refresh(bool force=false){
        auto d=readLines(id);if(d.size()<8)return;
        hint->setText("City saved   ·   Updating forecast…");
        work=base::ThreadPool::global().run([d,force]{return forecast(d,force);},[this,d](Lines out){
            if(out.empty()){
                saved();
                hint->setText(readLines(id).size()==27?"Offline   ·   Showing saved forecast":"City saved   ·   Forecast unavailable. Try Refresh.");
                return;
            }
            bool ok=commitForecast(id,d,out);saved();
            if(!ok)hint->setText("Location changed or write failed. Please check the saved city.");
        });
    }
    void use(Lines d){
        work.cancel();
        if(!persist(id,d)){hint->setText("Could not save. Check the widget and write permissions.");return;}
        std::remove((path(id)+".follow").c_str());
        query->setText("");saved();refresh();
    }
    void mark(int i){
        if(i<0||i>=int(matches.size()))return;
        selected=i;
        for(int k=0;k<int(matches.size());++k){
            auto &d=matches[k];cards[k]->set(d[1],d[2],"mark-location",i==k);
        }
        apply->setText(id=="home"?"Save city":"Done");apply->setEnabled(true);
        hint->setText("Selected   ·   "+matches[i][1]+", "+matches[i][2]);
    }
    void lookup(){
        string q=query->text();if(q.size()<2){hint->setText("Enter at least two letters.");return;}
        selected=-1;matches.clear();apply->setEnabled(false);
        for(auto *c:cards)c->setVisible(false);
        star->setEnabled(false);hint->setText("Searching for cities…");
        work=base::ThreadPool::global().run([q]{return get("https://geocoding-api.open-meteo.com/v1/search?count=10&name="+esc(q));},[this](Json j){
            for(const auto &v:j["results"].toArray()){
                if(matches.size()==10)break;
                if(!v["latitude"].isNumber()||!v["longitude"].isNumber())continue;
                string region=v["admin1"].toString();
                if(!region.empty())region+=", ";
                matches.push_back({"Weather",v["name"].toString(),region+v["country"].toString(),"",to_string(v["latitude"].toDouble()),to_string(v["longitude"].toDouble())});
                cards[matches.size()-1]->setVisible(true);
            }
            if(matches.empty()){saved();hint->setText("No locations returned. Check spelling or connection.");return;}
            mark(0);
        });
    }
public:
    Weather(string key,string initial):Panel(key=="home"?"Weather":"Edit Weather"),id(key){
        query->setPlaceholder("Find a city");query->setMaximumLength(100);
        place->setFontSize(20);place->setWeight(600);temp->setFontSize(36);info->setFontSize(12);
        for(int i=0;i<10;++i){
            cards[i]=addChild<Tile>();
            cards[i]->action=[this,i]{if(i>=int(matches.size()))return; mark(i);if(cards[i]->clicks>=2)use(matches[i]);};
        }
        query->onAccepted=[this]{if(selected>=0)use(matches[selected]);else lookup();};
        query->onTextEdited=[this]{work.cancel();saved();};
        find->onClicked=[this]{lookup();};
        apply->onClicked=[this]{if(selected>=0)use(matches[selected]);else refresh(true);};
        star->onClicked=[this]{
            auto d=readLines(id);if(d.size()<8)return;
            auto key=favId(d);d.resize(6);
            bool ok=fs::exists(path(key))?std::remove(path(key).c_str())==0:save(key,d);
            saved();hint->setText(ok?"Favorites updated":"Could not update favorites");
        };
        favorites->onClicked=[this]{
            menu=std::make_unique<ui::Menu>();
            auto ids=loadCities();
            if(ids.empty()){hint->setText("Use ☆ Favorite to save the current city.");return;}
            for(auto &s:ids){auto d=readLines(s);if(d.size()>=6)menu->addItem(d[1],[this,d]{use(d);});}
            menu->popupFor(favorites);
        };
        credit->onClicked=[]{base::Process::startDetached("xdg-open",{"https://open-meteo.com/"});};
        saved();
        if(!initial.empty()){query->setText(initial);lookup();}
        else if(stale(readLines(id)))refresh();
    }
    void layout()override{
        Panel::layout();double w=geometry().width;
        query->setGeometry({20,46,w-140,34});find->setGeometry({w-112,46,92,34});
        place->setGeometry({24,91,w-175,30});temp->setGeometry({w-139,87,123,55});info->setGeometry({24,124,w-150,23});
        double cw=(w-50)/2;
        for(int i=0;i<10;++i)cards[i]->setGeometry({20+(i%2)*(cw+10),158.+(i/2)*62,cw,55});
        favorites->setGeometry({20,476,139,34});star->setGeometry({167,476,125,34});apply->setGeometry({w-150,476,130,34});
        credit->setGeometry({20,519,207,28});
        hours->setFontSize(11);hours->setGeometry({237,519,w-250,28});
    }
};
static const std::array<string,6> names={"Clock","Calendar","Weather","Battery","Memory","Storage"};
static const std::array<string,6> glyphs={"preferences-system-time","x-office-calendar","weather-clear","battery","utilities-system-monitor","drive-harddisk"};
class Gallery final:public Panel{
    std::array<Tile*,6> choices{};
    std::array<Tile*,12> installed{};
    ui::TextField *filter=addChild<ui::TextField>();
    ui::Button *undo=addChild<ui::Button>("Undo"),*size=addChild<ui::Button>("Small");
    ui::Label *caption=addChild<ui::Label>("On desktop   ·   Select a widget to edit or remove it");
    std::unique_ptr<ui::Menu> menu;
    string last;Lines removed;
    int span=1;
    std::array<ui::Button*,7> categories{};
    int category=0;
    void arrange(){
        auto q=filter->text();
        for(auto &c:q)c=char(std::tolower(static_cast<unsigned char>(c)));
        int pos=0;
        for(int i=0;i<6;++i){
            auto name=names[i];
            for(auto &c:name)c=char(std::tolower(static_cast<unsigned char>(c)));
            bool show=(!category||category==i+1)&&name.find(q)!=string::npos;
            choices[i]->setVisible(show);
            if(!show)continue;
            double w=geometry().width-198;
            if(!category){
                double cw=(w-20)/3;
                choices[i]->setGeometry({178+(pos%3)*(cw+10),92.+(pos/3)*86,cw,78});
            }else{
                double width=span==2?334.:span==3?164.:132.;
                choices[i]->setGeometry({178+(w-width)/2,92.+(164-(span==3?164:132))/2,width,span==3?164.:132.});
            }
            ++pos;
        }
        if(!pos)hint->setText("No matching widgets");
        else hint->setText("Click + or drag to the desktop   ·   "+to_string(span==1?178:372)+" × "+to_string(span==3?372:178));
    }
    base::FileWatch watch;
    void reload(){
        auto home=readLines("home");
        if(home.size()>=8)choices[2]->set("+   Weather",home[1]+"   "+home[2],glyphs[2]);
        for(int i=0;i<12;++i){
            auto d=readLines(to_string(i));auto *card=installed[i];card->setVisible(!d.empty());
            if(d.empty())continue;
            auto n=std::find(names.begin(),names.end(),d[0])-names.begin();
            card->set(d[0],d.size()>1?d[1]:"Desktop "+to_string(i+1),n<6?glyphs[n]:"application-x-desktop");
        }
        undo->setEnabled(!removed.empty()&&!fs::exists(path(last)));
    }
    void edit(int i){
        auto key=to_string(i);auto d=readLines(key);if(d.empty())return;
        menu=std::make_unique<ui::Menu>();
        if(d[0]=="Weather")menu->addItem("Edit Weather…",[key]{base::Process::startDetached("cutefish-weather",{key});});
        for(int j=1;j<=3;++j)menu->addItem(j==1?"Small":j==2?"Medium":"Large",[key,j]{base::file::writeAtomically(path(key)+".size",to_string(j));});
        menu->addItem("Remove Widget",[this,key,d]{
            if(std::remove(path(key).c_str())==0){last=key;removed=d;reload();}
        });menu->popupFor(installed[i]);
    }
public:
    Gallery():Panel("Edit Widgets"){
        filter->setPlaceholder("Search widgets");
        for(int i=0;i<7;++i){
            categories[i]=addChild<ui::Button>(i?names[i-1]:"All Widgets");
            categories[i]->onClicked=[this,i]{category=i;filter->setText("");arrange();};
        }
        filter->onTextChanged=[this]{arrange();};
        size->onClicked=[this]{span=span%3+1;size->setText(span==1?"Small":span==2?"Medium":"Large");arrange();};
        Lines sample={"10:09   ·   Analog","Mon   01","24°C   ·   Clear","82%   ·   Charging","42%   ·   RAM","120 GiB free"};
        for(int i=0;i<6;++i){
            auto *c=choices[i]=addChild<Tile>();
            c->set("+   "+names[i],sample[i],glyphs[i]);
            c->dragType=[this,i]{return "application/x-cutefish-widget-"+to_string(i)+"-"+to_string(span);};
            c->action=[this,i]{
                for(int k=0;k<12;++k){
                    auto key=to_string(k);if(fs::exists(path(key)))continue;
                    std::remove((path(key)+".xy").c_str());
                    std::remove((path(key)+".digital").c_str());
                    std::remove((path(key)+".follow").c_str());
                    base::file::writeAtomically(path(key)+".size",to_string(span));
                    if(!save(key,{names[i]})){hint->setText("Unable to write widget.");return;}
                    if(last==key)removed.clear();
                    if(i==2)base::Process::startDetached("cutefish-weather",{key});
                    hint->setText(names[i]+" added to desktop");reload();return;
                }
                hint->setText("All 12 widget slots are in use.");
            };
        }
        for(int i=0;i<12;++i){installed[i]=addChild<Tile>();installed[i]->action=[this,i]{edit(i);};}
        undo->onClicked=[this]{if(!removed.empty()&&!fs::exists(path(last))&&save(last,removed))removed.clear();reload();};
        watch=base::FileWatch::directory(root(),[this](const string&){reload();});
        hint->setText("Examples above   ·   Click + or drag to the desktop");reload();
    }
    void layout()override{
        Panel::layout();double w=geometry().width,cw=(w-218)/3;
        filter->setGeometry({178,46,w-322,33});size->setGeometry({w-136,46,116,33});
        for(int i=0;i<7;++i)categories[i]->setGeometry({16,46.+45*i,144,36});
        arrange();
        caption->setGeometry({178,274,w-282,30});undo->setGeometry({w-102,274,82,30});
        for(int i=0;i<12;++i)installed[i]->setGeometry({178+(i%3)*(cw+10),315.+(i/3)*56,cw,50});
    }
};
int main(int argc,char **argv){
    bool weather=fs::path(argv[0]).filename()=="cutefish-weather";
    string id=argc>1?argv[1]:"home";
    if(id!="home"&&(id.size()>2||id.empty()||id.find_first_not_of("0123456789")!=string::npos||std::atoi(id.c_str())>11))return 2;
    std::error_code ec;fs::create_directories(root(),ec);if(ec)return 3;
    fs::permissions(root(),fs::perms::owner_all,ec);if(ec)return 3;
    if(curl_global_init(CURL_GLOBAL_DEFAULT)!=0)return 4;
    if(weather&&argc>2&&string(argv[2])=="--refresh"){
        auto d=readLines(id);if(!stale(d))return 0;
        auto out=forecast(d);return !out.empty()&&commitForecast(id,d,out)?0:1;
    }
    string initial=argc>3&&string(argv[2])=="--city"?argv[3]:"";
    ui::Application app(argc,argv);
    app.setApplicationId(weather?"cutefish-weather":"cutefish-widgets");
    ui::Window window;
    window.setTitle(weather?"Weather":"Edit Widgets");
    ui::SizeF size{weather?624.:810.,590};
    window.resize(size);window.setUserResizable(false);
    window.setBackgroundColor(ui::Color{0,0,0,0});
    window.setBackgroundBlur({0,0,size.width,size.height},18);
    ui::GlassMaterial material;material.blurSigma=12;material.tintAlpha=dark()?.42:.50;
    material.tintRed=material.tintGreen=material.tintBlue=dark()?.12:.95;
    window.setBackgroundGlass(material);
    if(weather){importCities();window.setContentView(std::make_unique<Weather>(id,initial));}
    else window.setContentView(std::make_unique<Gallery>());
    window.onCloseRequested=[&]{app.quit();};
    window.addShortcut(ui::NoModifier,ui::key::Escape,[&]{app.quit();});
    window.show();return app.run();
}
