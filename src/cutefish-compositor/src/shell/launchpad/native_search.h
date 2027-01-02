// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "shell/common/file_theme_icon.h"
#include "shell/shell_data.h"
#include "base/process.h"
#include "base/paths.h"
#include "base/thread_pool.h"
#include "ui/clipboard.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/text_field.h"
#include "ui/theme.h"
#include <filesystem>
#include <sstream>
#include <chrono>
#include <cmath>
#include <algorithm>
#include <array>
#include <cctype>
namespace cutefish::shell {
class NativeSearch final: public ui::View {
    struct Hit {
        std::string name,group,icon;
        std::function<void()> run;
    };
    class Field final: public ui::TextField {
    public:
        std::function<bool(uint32_t)> handle;
        bool keyPress(const ui::KeyEvent& e) override {
            if(e.modifiers==ui::NoModifier && handle && handle(e.key))return true;
            return ui::TextField::keyPress(e);
        }
    };
    class Row final:public ui::View {
    public:
        FileThemeIcon *icon=addChild<FileThemeIcon>("application-x-desktop",30);
        ui::Label *main=addChild<ui::Label>(),*tag=addChild<ui::Label>();
        bool selected=false;
        std::function<void()> choose;
        Row(){main->setWeight(550);main->setElide(ui::Label::Elide::Middle);
            tag->setFontSize(12);tag->setTextAlignment(ui::Label::TextAlignment::Right);setTracksHover(true);}
        bool acceptsPointer() const override{return true;}
        void pointerRelease(const ui::PointerEvent& e) override{
            if(e.button==ui::MouseButton::Left && localRect().contains(e.position))choose();
        }
        void hoverMove(const ui::PointerEvent&) override{requestPaint();}
        void pointerLeave() override{requestPaint();}
        void layout() override{
            auto w=geometry().width;
            icon->setGeometry({12,7,30,30});
            const double width=std::min(144.,w*.24);
            auto center=[this](ui::Label *label,double x,double space){
                double h=label->sizeHint().height;
                label->setGeometry({x,std::round((geometry().height-h)/2),std::max(0.,space),h});
            };
            center(main,54,w-82-width);
            center(tag,w-16-width,width);
        }
        void paint(ui::Painter &p) override{
            if(selected||isHovered())p.fillRoundedRect(localRect(),11,ui::Color{45,130,245,uint8_t(selected?225:80)});
            main->setColor(selected?ui::Color{255,255,255,255}:ui::Theme::current().text);
            tag->setColor(selected?ui::Color{255,255,255,225}:ui::Theme::current().text);
        }
    };
    LaunchpadModel &apps;
    Field *input=addChild<Field>();
    ui::Icon *lens=addChild<ui::Icon>("search",23);
    ui::Label *empty=addChild<ui::Label>("No matching items");
    std::array<Row*,7> rows{};
    std::vector<Hit> hits;
    std::vector<std::string> files;
    int current=0,first=0;
    base::Job scan;
    std::chrono::steady_clock::time_point indexed{};
    static std::string lower(std::string s){
        for(char &c:s)c=char(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }
    void choose(int i){
        if(i<0||i>=int(hits.size()))return;
        auto run=hits[i].run;
        dismiss();run();
    }
    void display(){
        first=std::max(0,std::min(first,current));
        if(current>=first+7)first=current-6;
        for(int i=0;i<7;++i){
            auto *r=rows[i];int idx=first+i;
            r->setVisible(idx<int(hits.size()));
            if(idx>=int(hits.size()))continue;
            const auto &h=hits[idx];
            r->main->setText(h.name);r->tag->setText(h.group);
            r->icon->setIconName(h.icon.empty()?"application-x-desktop":h.icon);
            r->selected=idx==current;r->requestPaint();
        }
        empty->setVisible(hits.empty()&&!input->text().empty());
        fit(input->text().empty()?0:std::clamp(int(hits.size()),1,7));
    }
    void search(){
        std::string q=lower(input->text());
        current=first=0;hits.clear();
        if(q.empty()){display();return;}
        double a=0,b=0;char op=0,tail=0;std::istringstream stream(q);
        if((stream>>a>>op>>b)&&!(stream>>tail)&&std::string("+-*/").find(op)!=std::string::npos&&!(op=='/'&&b==0)){
            std::ostringstream out;out.precision(12);
            out<<(op=='+'?a+b:op=='-'?a-b:op=='*'?a*b:a/b);
            hits.push_back({out.str(),"Copy result","accessories-calculator",[text=out.str()]{ui::Clipboard::setText(text);}});
        }
        if(q.starts_with("weather ")||q.starts_with("cuaca ")){
            auto city=input->text().substr(q.find(' ')+1);
            hits.push_back({city,"Weather","weather-clear",[city]{base::Process::startDetached("cutefish-weather",{"home","--city",city});}});
        }
        for(int tier=0;tier<3;++tier){
            auto add=[&](const LaunchpadItem& app){
                auto name=lower(app.name);auto pos=name.find(q);
                if(pos==std::string::npos || (name==q?0:pos==0?1:2)!=tier)return;
                hits.push_back({app.name,"Application",app.iconName,[this,id=app.id]{apps.launch(id);}});
            };
            for(const auto& app:apps.allItems()){
                if(app.isFolder()){for(const auto& child:app.children)add(child);}
                else add(app);
            }
        }
        for(auto [name,page]:std::array<std::pair<std::string,std::string>,4>{{{"Display","display"},{"About","about"},{"Keyboard","keyboard"},{"Menu Bar","menubar"}}}){
            if(lower(name).find(q)!=std::string::npos)
                hits.push_back({name,"Settings","preferences-system",[page]{base::Process::startDetached("cutefish-settings",{"-m",page});}});
        }
        if(q.size()>=2)for(const auto &path:files){
            auto name=std::filesystem::path(path).filename().string();
            if(lower(name).find(q)==std::string::npos)continue;
            hits.push_back({name,std::filesystem::path(path).parent_path().filename().string(),"text-x-generic",[path]{base::Process::startDetached("xdg-open",{path});}});
            if(hits.size()>=120)break;
        }
        display();
    }
public:
    std::function<void(int)> fit;
    std::function<void()> dismiss;
    explicit NativeSearch(LaunchpadModel& model):apps(model){
        for(int i=0;i<7;++i){
            rows[i]=addChild<Row>();rows[i]->setVisible(false);
            rows[i]->choose=[this,i]{choose(first+i);};
        }
        empty->setVisible(false);
        input->setFrameVisible(false);input->setFontSize(22);
        input->setPlaceholder("Search apps, files and settings");
        input->setMaximumLength(256);
        input->onTextChanged=[this]{search();};
        input->handle=[this](uint32_t key){
            if(key==ui::key::Escape){dismiss();return true;}
            if(key==ui::key::Return||key==ui::key::KeypadEnter){choose(current);return true;}
            if(key!=ui::key::Down&&key!=ui::key::Up)return false;
            current=std::clamp(current+(key==ui::key::Down?1:-1),0,std::max(0,int(hits.size())-1));display();return true;
        };
    }
    void stop(){scan.cancel();hits.clear();}
    void reset(){
        stop();input->setText("");search();input->setFocus();
        if(std::chrono::steady_clock::now()-indexed < std::chrono::seconds(10))return;
        files.clear();
        scan=base::ThreadPool::global().run([]{
            namespace fs=std::filesystem;
            std::vector<std::string> data;
            using U=base::paths::UserDirectory;
            for(auto where:{U::Desktop,U::Documents,U::Downloads,U::Pictures}){
                auto dir=base::paths::userDirectory(where);
                if(dir.empty()||dir=="/"||dir==base::paths::home())continue;
                std::error_code ec;
                fs::recursive_directory_iterator it(dir,fs::directory_options::skip_permission_denied,ec),end;
                for(int i=0;!ec && it!=end && i<1500;++i,it.increment(ec)){
                    if(it->path().filename().string().starts_with('.')||it->is_symlink(ec)||it.depth()>5){it.disable_recursion_pending();continue;}
                    if(it->is_directory(ec)||it->is_regular_file(ec))data.push_back(it->path().string());
                }
            }
            std::sort(data.begin(),data.end());
            data.erase(std::unique(data.begin(),data.end()),data.end());
            return data;
        },[this](std::vector<std::string> data){indexed=std::chrono::steady_clock::now();files=std::move(data);if(input->text().size()>1 && !current)search();});
    }
    void layout() override{
        double w=geometry().width;
        lens->setGeometry({20,21,23,23});input->setGeometry({55,7,w-74,51});
        double line=empty->sizeHint().height;empty->setGeometry({23,89-line/2,w-46,line});
        for(int i=0;i<7;++i)rows[i]->setGeometry({9,67.+i*46,w-18,44});
    }
    void paint(ui::Painter& p) override{
        p.drawRoundedRect(localRect(),{23},{0,0,0,0},1,ui::Color{255,255,255,65});
        if(!input->text().empty())p.drawLine({16,63},{geometry().width-16,63},ui::Theme::current().text,0.5);
    }
};
}
