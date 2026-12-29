#include "canvas.hpp"
#include <rlgl.h>
#include <array>
#include <cstdio>
#include <string>

namespace gg {
namespace {
constexpr unsigned char textBytes[]{
#include "text.inc"
};
constexpr unsigned char folioBytes[]{
#include "folio.inc"
};
Font textFont{},folioFont{};
constexpr Color paper{211,220,221,255}, middle{149,167,174,255}, dim{106,127,138,255};
constexpr Color rule{52,65,73,230}, panel{12,18,23,248};
Color alpha(Color c,int a) { c.a=static_cast<unsigned char>(std::clamp(a,0,255)); return c; }
bool onscreen(Vector2 p,Vector2 q) {
    return !(std::max(p.x,q.x)<-12 || std::min(p.x,q.x)>GetScreenWidth()+12
          || std::max(p.y,q.y)<-12 || std::min(p.y,q.y)>GetScreenHeight()+12);
}
constexpr int margin=24;
Rectangle button(int i) {
    const int w=GetScreenWidth(),h=GetScreenHeight();
    if(i<3) return {static_cast<float>(w-margin-258+i*90),static_cast<float>(h-50),80,28};
    return {static_cast<float>(margin+(i-3)*90),94,80,28};
}
void line(float x,float y,float end,Color c) { DrawLineEx({x,y},{end,y},1,c); }
void badge(int i,const char* text) {
    auto r=button(i);
    const bool hot=CheckCollisionPointRec(GetMousePosition(),r);
    if(hot) DrawRectangleRec(r,{27,39,45,245});
    DrawRectangleLinesEx(r,1,hot?middle:rule);
    label(text,r.x+(r.width-textWidth(text,17,0.5f))/2,r.y+5,17,hot?paper:middle,0.5f);
}
}
double View::scale() const {
    return std::max(1.0,std::min(GetScreenWidth()/112.0,(GetScreenHeight()-98)/78.0))*zoom;
}
Vector2 View::screen(Vec p) const {
    const double s=scale();
    return {static_cast<float>(std::clamp((p.x-center.x)*s+GetScreenWidth()*0.5,-1e7,1e7)),
            static_cast<float>(std::clamp((center.y-p.y)*s+GetScreenHeight()*0.5,-1e7,1e7))};
}
Vec View::world(Vector2 p) const {
    const double s=scale();
    return {center.x+(p.x-GetScreenWidth()*0.5)/s,center.y-(p.y-GetScreenHeight()*0.5)/s};
}
void View::zoomAt(Vector2 p,double wheel) {
    auto anchor=world(p);
    zoom=std::clamp(zoom*std::pow(1.16,wheel),0.015,18.0);
    center=center+anchor-world(p);
}
Color ink(unsigned i) {
    constexpr std::array<Color,6> inks{{
        {255,216,157,255}, {161,236,212,255}, {182,180,251,255},
        {160,208,250,255}, {249,173,187,255}, {237,200,155,255}}};
    return inks[i%inks.size()];
}
void loadType() {
    textFont=LoadFontFromMemory(".ttf",textBytes,sizeof textBytes,40,nullptr,95);
    folioFont=LoadFontFromMemory(".ttf",folioBytes,sizeof folioBytes,60,nullptr,95);
    SetTextureFilter(textFont.texture,TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(folioFont.texture,TEXTURE_FILTER_BILINEAR);
}
void unloadType() { UnloadFont(folioFont); UnloadFont(textFont); }
void label(const char* text,float x,float y,int size,Color c,float tracking) {
    DrawTextEx(textFont,text,{std::round(x),std::round(y)},static_cast<float>(size),tracking,c);
}
int textWidth(const char* s,int size,float tracking) {
    return static_cast<int>(MeasureTextEx(textFont,s,static_cast<float>(size),tracking).x);
}
void drawGarden(const World& w,const View& view,int selected) {
    // A soft-edged ribbon in screen pixels: the camera never changes the ink width.
    // Neighbouring strips share their vertices, so bends have neither cracks nor caps.
    constexpr std::array<float,6> widths{-2.7f,-1.05f,-0.30f,0.30f,1.05f,2.7f};
    constexpr std::array<float,6> opacity{0,0.15f,1,1,0.15f,0};
    rlSetTexture(0);
    rlBegin(RL_QUADS);
    for(std::size_t n=0;n<w.bodies().size();++n) {
        const auto& b=w.bodies()[n]; const auto& path=w.trail(n);
        if(!path.size()) continue;
        const Color col=ink(b.ink);
        Vector2 a=view.screen(path[0]),previousNormal{};
        auto stamp=[&](Vector2 p,Vector2 normal,std::size_t k,float strength) {
            rlColor4ub(col.r,col.g,col.b,static_cast<unsigned char>(strength*opacity[k]));
            rlVertex2f(p.x+normal.x*widths[k],p.y+normal.y*widths[k]);
        };
        bool first=true;
        float startAlpha=32;
        for(std::size_t j=1;j<=path.size();++j) {
            Vector2 z=view.screen(j==path.size()?b.position:path[j]);
            float dx=z.x-a.x,dy=z.y-a.y,len=std::hypot(dx,dy);
            if(len<0.42f) continue;
            const Vector2 normal{-dy/len,dx/len};
            if(first){previousNormal=normal;first=false;}
            const float strength=32+182*static_cast<float>(j)/static_cast<float>(path.size());
            if(onscreen(a,z)) {
                rlCheckRenderBatchLimit(20);
                for(std::size_t k=0;k+1<widths.size();++k) {
                    stamp(a,previousNormal,k,startAlpha); stamp(a,previousNormal,k+1,startAlpha);
                    stamp(z,normal,k+1,strength); stamp(z,normal,k,strength);
                }
            }
            a=z;previousNormal=normal;startAlpha=strength;
        }
    }
    rlEnd();
    for(std::size_t i=0;i<w.bodies().size();++i) {
        const auto& b=w.bodies()[i]; auto p=view.screen(b.position); auto c=ink(b.ink);
        if(!onscreen(p,p)) continue;
        const float r=2.2f+1.12f*static_cast<float>(std::log1p(b.mass));
        // A small local halo, never a full-screen bloom.
        DrawCircleGradient(static_cast<int>(p.x),static_cast<int>(p.y),r*2.7f,alpha(c,62),alpha(c,0));
        DrawCircleV(p,r,alpha(c,230));
        DrawCircleV(p,std::max(1.1f,r*.42f),{252,248,232,248});
        if(static_cast<int>(i)==selected)
            DrawRing(p,r+5,r+6,25,326,48,alpha(c,180));
    }
}
void arrow(Vector2 a,Vector2 b,Color c) {
    const float dx=b.x-a.x,dy=b.y-a.y,len=std::hypot(dx,dy);
    if(len<2) return;
    DrawLineEx(a,b,1.3f,c);
    const float ux=dx/len,uy=dy/len;
    DrawLineEx(b,{b.x-8*ux+4*uy,b.y-8*uy-4*ux},1.3f,c);
    DrawLineEx(b,{b.x-8*ux-4*uy,b.y-8*uy+4*ux},1.3f,c);
}
Action hudHit(Vector2 p) {
    for(int i=0;i<7;++i) if(CheckCollisionPointRec(p,button(i)))
        return std::array{Action::pause,Action::speed,Action::help,Action::star,Action::planet,Action::fit,Action::restore}[i];
    return Action::none;
}
void drawHud(const Hud& s) {
    const int w=GetScreenWidth(),h=GetScreenHeight();
    // Field notes sit on the margins; the plate itself has no background decoration.
    const int x=margin;
    line(x,22,x+26,ink(1)); line(x+31,22,x+73,rule);
    DrawTextEx(folioFont,"Gravity Garden",{static_cast<float>(x),26},40,0.4f,paper);
    label("AN ATLAS OF ORBITS",x+2,71,13,dim,2.0f);
    char info[96];
    if(s.study>=0) std::snprintf(info,sizeof(info),"PLATE  %02d   /   %s",s.study+1,s.title);
    else std::snprintf(info,sizeof(info),"OPEN PLATE   /   %s",s.title);
    label(info,w-margin-textWidth(info,17),34,17,paper);
    std::snprintf(info,sizeof(info),"%02d BODIES   .   %g x",s.bodyCount,s.speed);
    label(info,w-margin-textWidth(info,15),59,15,middle);
    line(x,h-65,w-margin,rule);
    DrawCircle(x+4,h-36,3.8f,ink(s.color));
    std::snprintf(info,sizeof(info),"%s  /  MASS %.3g",s.selected<0?(s.mass>=40?"STAR":"PLANET"):"SELECTED",s.mass);
    label(info,x+17,h-49,17,paper,0.8f);
    label(!*s.message?(s.selected<0?"Drag empty space to launch":"V-drag to set velocity"):s.message,
        x+17,h-29,16,middle,0.4f);
    badge(3,"Star [T]");badge(4,"Planet [P]");badge(5,"Fit [F]");badge(6,"Original");
    badge(0,s.paused?"Resume":"Pause"); badge(1,"Speed"); badge(2,s.help?"Close [H]":"Guide [H]");
    if(s.help) {
        const float right=static_cast<float>(w-margin), left=right-346,top=90;
        DrawRectangleRec({left,top,346,338},panel);
        DrawRectangleLinesEx({left,top,346,338},1,rule);
        label("FIELD GUIDE",left+17,top+16,16,paper,2);
        line(left+17,top+41,right-17,rule);
        constexpr std::array<std::pair<const char*,const char*>,12> rows{{
            {"Left drag","Plant + set velocity"},{"V / Alt + drag","Change its velocity"},
            {"Shift + drag body","Move body"},{"Right drag / wheel","Pan / zoom"},
            {"T / P  /  [ ] M","Star / planet / mass"},{"Space  /  - +","Pause / time scale"},
            {"Delete  /  Esc","Remove / deselect"},{"R / Shift-R / U","Edit / study / undo"},
            {"1  2  3","Load a study"},{"N  /  F","Blank / fit and pause"},
            {"Tab  /  H","Hide UI / guide"},{"F11  /  Q","Borderless / quit"}}};
        float y=top+55;
        for(auto [key,value]:rows) {
            label(key,left+17,y,16,ink(1),0.3f); label(value,left+162,y,16,paper,0.3f); y+=23;
        }
    }
}
} // namespace gg
