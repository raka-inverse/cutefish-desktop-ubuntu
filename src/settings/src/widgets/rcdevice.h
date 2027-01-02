// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "ui/view.h"
#include "ui/painter.h"
#include <fstream>
#include <functional>
#include <algorithm>
namespace settings {
class DeviceStrip final: public cutefish::ui::View {
public:
    enum Kind {Laptop, Tower, Screen, Portrait};
    std::vector<Kind> devices;
    int active=-1;
    std::function<void(int)> select;
    static Kind chassis(){
        int id=0;
        std::ifstream("/sys/class/dmi/id/chassis_type")>>id;
        switch(id){
        case 8:case 9:case 10:case 14:case 30:case 31:case 32:return Laptop;
        case 3:case 4:case 5:case 6:case 7:case 15:case 16:return Tower;
        default:return Screen;
        }
    }
    cutefish::ui::SizeF sizeHint() const override{return {155,106};}
    bool acceptsPointer() const override{return bool(select);}
    void pointerPress(const cutefish::ui::PointerEvent& e) override{
        if(select && !devices.empty() && geometry().width>0 && e.button==cutefish::ui::MouseButton::Left)
            select(std::clamp(int(e.position.x*devices.size()/geometry().width),0,int(devices.size())-1));
    }
    void paint(cutefish::ui::Painter& p) override{
        using namespace cutefish::ui;
        if(devices.empty())return;
        double cell=geometry().width/devices.size();
        const Color steel{169,180,196,255},frame{30,34,43,255};
        for(int i=0;i<int(devices.size());++i){
            double x=cell*(i+.5),s=std::min(1.,cell/155);
            auto box=[&](double a,double b,double w,double h,double r,Color c){
                p.drawRoundedRect({x+a*s,52+(b-52)*s,w*s,h*s},{r*s},c);
            };
            if(active==i){
                box(-75,1,150,102,15,{53,135,248,34});
                box(-15,99,30,3,1.5,{53,135,248,230});
            }
            auto t=devices[i];
            if(t==Tower){
                box(-28,10,56,82,6,steel);box(17,11,10,80,4,{117,126,141,255});
                for(int j=0;j<7;++j)for(int k=0;k<11;++k)box(-23+j*5,20+k*6,3,3,1.5,frame);
                box(-23,91,9,5,1,steel);box(13,91,9,5,1,steel);continue;
            }
            double w=t==Portrait?46:116,h=t==Portrait?75:65;
            box(-w/2,83-h,w,h,5,frame);box(3-w/2,86-h,w-6,h-6,2,{65,142,224,255});
            box(3-w/2,80-h*.45,w-6,h*.45,2,{56,115,203,255});
            if(t==Laptop){
                box(-68,83,136,5,2,steel);
                box(-12,83,24,2,1,{108,119,132,255});
                box(-7,19,14,3,1,frame);
            }
            else{box(-5,83,10,9,1,steel);box(-21,91,42,3,1,steel);}
        }
    }
};
}
