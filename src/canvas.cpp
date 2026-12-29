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
float uiScale() {
    return std::clamp(std::min(GetScreenWidth()/1280.f,GetScreenHeight()/800.f),1.f,1.35f);
}
float logicalWidth() {return GetScreenWidth()/uiScale();}
float logicalHeight() {return GetScreenHeight()/uiScale();}
Vector2 logical(Vector2 p) {const float s=uiScale();return {p.x/s,p.y/s};}
float viewportCenterY() {return GetScreenHeight()*0.5f+30.f*uiScale();}
// Two editorial tool rows; no fixed-resolution surface is stretched.
constexpr std::array<float,9> toolWidths{72,80,62,81,104,121,96,71,77};
Rectangle button(int i) {
    const float w=logicalWidth(),h=logicalHeight();
    if(i<3) return {static_cast<float>(w-margin-258+i*90),static_cast<float>(h-50),80,28};
    const int n=i-3;
    float x=margin;
    for(int k=0;k<n;++k) x+=toolWidths[k]+6;
    return {x,94,toolWidths[n],28};
}
void line(float x,float y,float end,Color c) { DrawLineEx({x,y},{end,y},1,c); }
void badge(int i,const char* text,Color accent=middle,bool active=false) {
    auto r=button(i);
    const bool hot=CheckCollisionPointRec(logical(GetMousePosition()),r);
    if(hot || active) DrawRectangleRec(r,{27,39,45,245});
    DrawRectangleLinesEx(r,1,active?accent:hot?middle:rule);
    label(text,r.x+(r.width-textWidth(text,16,0.35f))/2,r.y+5,16,hot?paper:accent,0.35f);
}
Rectangle modeButton(bool challenge=false) {
    return {logicalWidth()*0.5f-(challenge?77:136),43,154,29};
}
Rectangle archiveButton() {return {logicalWidth()*0.5f+25,43,111,29};}
Rectangle challengeButton(int i) {
    constexpr std::array<float,7> widths{120,84,66,100,95,89,113};
    float x=margin;
    for(int k=0;k<i;++k)x+=widths[k]+6;
    return {x,94,widths[i],28};
}
void control(Rectangle r,const char* text,Color accent=middle,bool active=false) {
    const bool hot=CheckCollisionPointRec(logical(GetMousePosition()),r);
    if(hot||active) DrawRectangleRec(r,{27,39,45,245});
    DrawRectangleLinesEx(r,1,active?accent:hot?middle:rule);
    label(text,r.x+(r.width-textWidth(text,16,0.35f))/2,r.y+5,16,hot?paper:accent,0.35f);
}
Rectangle catalogPanel() {
    const float w=std::min(730.f,logicalWidth()-48),h=446.f;
    return {(logicalWidth()-w)/2,(logicalHeight()-h)/2,w,h};
}
Rectangle catalogRow(int i) {
    const auto r=catalogPanel();
    return {r.x+18,r.y+75+i*52,r.width-36,48};
}
Rectangle catalogClose(bool leave) {
    const auto r=catalogPanel();
    return {r.x+r.width-(leave?268.f:126.f),r.y+r.height-43,leave?136.f:108.f,27};
}

Rectangle archivePanel() {
    const float w=std::min(730.f,logicalWidth()-48),h=446.f;
    return {(logicalWidth()-w)/2,(logicalHeight()-h)/2,w,h};
}
Rectangle archiveRow(int i) {
    const auto r=archivePanel();
    return {r.x+20,r.y+130+i*31,r.width-40,29};
}
Rectangle archiveControl(int i) {
    const auto r=archivePanel();
    switch(i) {
        case 0:return {r.x+r.width-128,r.y+86,108,28};
        case 1:return {r.x+20,r.y+296,138,29};
        case 2:return {r.x+166,r.y+296,124,29};
        case 3:return {r.x+298,r.y+296,120,29};
        case 4:return {r.x+r.width-128,r.y+r.height-43,108,27};
        case 5:return {r.x+r.width-104,r.y+296,38,29};
        case 6:return {r.x+r.width-60,r.y+296,40,29};
    }
    return {};
}
void clippedLabel(std::string text,float x,float y,float maxWidth,int size,Color color) {
    if(textWidth(text.c_str(),size,0.3f)>maxWidth) {
        while(!text.empty()&&textWidth((text+"...").c_str(),size,0.3f)>maxWidth)text.pop_back();
        text+="...";
    }
    label(text.c_str(),x,y,size,color,0.3f);
}

}
double View::scale() const {
    return std::max(1.0,std::min(GetScreenWidth()/112.0,(GetScreenHeight()-190*uiScale())/78.0))*zoom;
}
Vector2 View::screen(Vec p) const {
    const double s=scale();
    return {static_cast<float>(std::clamp((p.x-center.x)*s+GetScreenWidth()*0.5,-1e7,1e7)),
            static_cast<float>(std::clamp((center.y-p.y)*s+viewportCenterY(),-1e7,1e7))};
}
Vec View::world(Vector2 p) const {
    const double s=scale();
    return {center.x+(p.x-GetScreenWidth()*0.5)/s,center.y-(p.y-viewportCenterY())/s};
}
void View::zoomAt(Vector2 p,double wheel) {
    auto anchor=world(p);
    zoom=std::clamp(zoom*std::pow(1.16,wheel),0.015,18.0);
    center=center+anchor-world(p);
}
Color ink(unsigned i,int palette) {
    constexpr std::array<std::array<Color,6>,4> inks{{
        {{{255,216,157,255},{161,236,212,255},{182,180,251,255},{160,208,250,255},{249,173,187,255},{237,200,155,255}}},
        {{{255,220,163,255},{233,174,120,255},{240,116,112,255},{186,147,127,255},{247,187,170,255},{233,211,172,255}}},
        {{{207,239,250,255},{129,220,223,255},{150,163,248,255},{129,185,235,255},{162,224,184,255},{197,211,225,255}}},
        {{{255,249,230,255},{208,224,213,255},{222,212,244,255},{183,209,224,255},{236,202,199,255},{224,216,182,255}}}
    }};
    return inks[static_cast<std::size_t>(std::clamp(palette,0,3))][i%6];
}
Color field(int palette) {
    constexpr std::array<Color,4> backgrounds{{{6,9,13,255},{13,8,8,255},{5,10,16,255},{11,12,15,255}}};
    return backgrounds[static_cast<std::size_t>(std::clamp(palette,0,3))];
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
void drawGarden(const World& w,const View& view,int selected,int palette) {
    // A soft-edged ribbon in screen pixels: the camera never changes the ink width.
    // Neighbouring strips share their vertices, so bends have neither cracks nor caps.
    const auto origin=w.origin();
    constexpr std::array<float,6> widths{-2.7f,-1.05f,-0.30f,0.30f,1.05f,2.7f};
    constexpr std::array<float,6> opacity{0,0.15f,1,1,0.15f,0};
    rlSetTexture(0);
    rlBegin(RL_QUADS);
    for(std::size_t n=0;n<w.bodies().size();++n) {
        const auto& b=w.bodies()[n]; const auto& path=w.trail(n);
        if(!path.size()) continue;
        const Color col=ink(b.ink,palette);
        Vector2 a=view.screen(path[0]),previousNormal{};
        auto stamp=[&](Vector2 p,Vector2 normal,std::size_t k,float strength) {
            rlColor4ub(col.r,col.g,col.b,static_cast<unsigned char>(strength*opacity[k]));
            rlVertex2f(p.x+normal.x*widths[k],p.y+normal.y*widths[k]);
        };
        bool first=true;
        // Long exposures retain 6x more samples but old geometry is thinned.
        // Keep the latest 960 samples intact and every fourth older one.
        const std::size_t old=path.size()>trailCapacity?path.size()-trailCapacity:0;
        const float base=w.longExposure()?14.f:22.f;
        const float span=w.longExposure()?156.f:192.f;
        float startAlpha=base;
        for(std::size_t j=1;j<=path.size();j=std::min(path.size()+1,j+(j<old?4:1))) {
            Vector2 z=view.screen(j==path.size()?b.position-origin:path[j]);
            float dx=z.x-a.x,dy=z.y-a.y,len=std::hypot(dx,dy);
            if(len<0.42f) continue;
            const Vector2 normal{-dy/len,dx/len};
            if(first){previousNormal=normal;first=false;}
            const float strength=base+span*static_cast<float>(j)/static_cast<float>(path.size());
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
        const auto& b=w.bodies()[i]; auto p=view.screen(b.position-origin); auto c=ink(b.ink,palette);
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
void drawPreview(std::span<const Vec> points,const View& view,Color c) {
    // A dotted engraving, visually distinct from accumulated ink.
    if(points.size()<2) return;
    Vector2 last=view.screen(points.front());
    float until=0;
    for(std::size_t i=1;i<points.size();++i) {
        const auto p=view.screen(points[i]);
        const float dx=p.x-last.x,dy=p.y-last.y,len=std::hypot(dx,dy);
        // Extremely far predictions must not generate an unbounded dash loop.
        if(len>0 && len<4.f*std::hypot(GetScreenWidth(),GetScreenHeight()) && onscreen(last,p)) {
            for(float d=until;d<len;d+=8) {
                const Vector2 q{last.x+dx*d/len,last.y+dy*d/len};
                if(onscreen(q,q)) DrawCircleV(q,1.05f,alpha(c,175));
            }
            until=std::fmod(until-len,8.f);if(until<0) until+=8;
        } else until=0;
        last=p;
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
    if(CheckCollisionPointRec(logical(p),modeButton())) return Action::catalog;
    if(CheckCollisionPointRec(logical(p),archiveButton())) return Action::archive;
    constexpr std::array actions{Action::pause,Action::speed,Action::help,Action::star,Action::planet,
        Action::fit,Action::restore,Action::palette,Action::frame,Action::exposure,Action::next,Action::erase};
    for(std::size_t i=0;i<actions.size();++i)
        if(CheckCollisionPointRec(logical(p),button(static_cast<int>(i)))) return actions[i];
    return Action::none;
}
Rectangle guideRect() {
    return {logicalWidth()-margin-408,134,408,397};
}
bool hudOccludes(Vector2 p,bool help) {
    p=logical(p);
    return p.y<126 || p.y>logicalHeight()-65 || (help && CheckCollisionPointRec(p,guideRect()));
}
void drawHud(const Hud& s) {
    const float w=logicalWidth(),h=logicalHeight(),x=margin;
    BeginMode2D(Camera2D{{},{},0,uiScale()});
    const auto accent=ink(1,s.palette);
    // Quiet typographic margins; the instrument controls occupy a single narrow strip.
    line(x,22,x+26,accent); line(x+31,22,x+73,rule);
    DrawTextEx(folioFont,"Gravity Garden",{static_cast<float>(x),26},40,0.4f,paper);
    label("AN ATLAS OF ORBITS",x+2,71,13,dim,2.0f);
    control(modeButton(),"Constellations [J]",accent);
    control(archiveButton(),"Archive [O]",accent);
    char info[112];
    if(s.study>=0) std::snprintf(info,sizeof(info),"PLATE  %02d   /   %s",s.study+1,s.title);
    else std::snprintf(info,sizeof(info),"OPEN PLATE   /   %s",s.title);
    label(info,w-margin-textWidth(info,17),34,17,paper);
    std::snprintf(info,sizeof(info),"%02d BODIES   .   %g x",s.bodyCount,s.speed);
    label(info,w-margin-textWidth(info,15),59,15,middle);
    badge(3,"Star [T]",ink(0,s.palette),s.selected<0&&s.mass>=40);
    badge(4,"Planet [P]",accent,s.selected<0&&s.mass<40);
    badge(5,"Fit [F]");
    badge(6,"Original");
    badge(7,paletteNames[s.palette],accent);
    badge(8,s.reference==Reference::inertial?"Inertial [B]":s.reference==Reference::barycentric?"Mass center [B]":"Follow [B]",accent,s.reference!=Reference::inertial);
    badge(9,s.longExposure?"Long [L]":"Fade [L]",accent,s.longExposure);
    badge(10,"Study >");
    badge(11,"Clear ink");
    line(x,h-65,w-margin,rule);
    DrawCircle(x+4,h-36,3.8f,ink(s.color,s.palette));
    std::snprintf(info,sizeof(info),"%s  /  MASS %.3g",s.selected<0?(s.mass>=40?"STAR":"PLANET"):"SELECTED",s.mass);
    label(info,x+17,h-49,17,paper,0.8f);
    label(!*s.message?(s.selected<0?"Drag empty space to launch":"V-drag velocity / Shift-drag move"):s.message,
        x+17,h-29,16,middle,0.4f);
    badge(0,s.paused?"Resume":"Pause"); badge(1,"Speed"); badge(2,s.help?"Close [H]":"Guide [H]");
    if(s.help) {
        const auto rect=guideRect();
        const float left=rect.x,top=rect.y,right=left+rect.width;
        DrawRectangleRec(rect,panel);
        DrawRectangleLinesEx(rect,1,rule);
        label("FIELD GUIDE",left+17,top+14,16,paper,2);
        line(left+17,top+38,right-17,rule);
        constexpr std::array<std::pair<const char*,const char*>,20> rows{{
            {"Left drag empty","Plant + set launch velocity"},
            {"Click body","Select without changing velocity"},
            {"V / Alt + drag","Set selected body's velocity"},
            {"Shift + drag","Move a body"},
            {"T / P  /  [ ] M","Star / planet / mass adjustment"},
            {"Right drag / wheel","Pan / zoom"},
            {"F  /  R","Fit + pause / last edit checkpoint"},
            {"Shift + R / U","Original study / undo edit"},
            {"1 - 5  /  N","Load a study / blank canvas"},
            {"J","Open Constellations collection"},
            {"O","Save / load named gardens"},
            {"X  /  S","Export clean PNG / optional sound"},
            {"B  /  G","Cycle frame / follow selection"},
            {"K  /  L","Palette / exposure length"},
            {"C","Clear ink (keep bodies)"},
            {"Space  /  - +","Pause / time scale"},
            {"Delete  /  Esc","Remove / deselect or cancel"},
            {"Tab  /  H","Hide UI / guide"},
            {"F11","Borderless window"},
            {"Q","Quit"}}};
        float y=top+47;
        for(auto [key,value]:rows) {
            label(key,left+17,y,14,accent,0.3f); label(value,left+158,y,14,paper,0.3f); y+=17;
        }
    }
    EndMode2D();
}

Action challengeHudHit(Vector2 p) {
    const auto q=logical(p);
    if(CheckCollisionPointRec(q,modeButton(true))) return Action::catalog;
    constexpr std::array actions{Action::pause,Action::retry,Action::fit,Action::palette,
        Action::exposure,Action::speed,Action::advance};
    for(std::size_t i=0;i<actions.size();++i)
        if(CheckCollisionPointRec(q,challengeButton(static_cast<int>(i)))) return actions[i];
    if(CheckCollisionPointRec(q,{logicalWidth()-margin-96,logicalHeight()-43,96,26})) return Action::help;
    return Action::none;
}
bool challengeHudOccludes(Vector2 p,bool help) {
    p=logical(p);
    return p.y<126||p.y>logicalHeight()-94||(help&&CheckCollisionPointRec(p,guideRect()));
}
void drawChallengeHud(const ChallengeHud& s) {
    const float w=logicalWidth(),h=logicalHeight(),x=margin;
    const auto& c=challenges[s.index];const auto accent=ink(1,s.palette);
    const auto ready=s.status==ChallengeStatus::ready;
    const auto done=s.status==ChallengeStatus::success;
    const auto failed=s.status==ChallengeStatus::failure;
    BeginMode2D(Camera2D{{},{},0,uiScale()});
    line(x,22,x+26,accent);line(x+31,22,x+73,rule);
    DrawTextEx(folioFont,"Gravity Garden",{x,26},40,0.4f,paper);
    label("CONSTELLATIONS",x+2,71,13,dim,2.0f);
    control(modeButton(true),"Collection [J]",accent);
    char info[112];
    std::snprintf(info,sizeof(info),"PLATE  %02zu / %02zu",s.index+1,challenges.size());
    label(info,w-x-textWidth(info,14),28,14,middle);
    label(c.title,w-x-textWidth(c.title,22),49,22,paper);
    control(challengeButton(0),ready?"Launch [Space]":done?"Completed":failed?"Try again":s.paused?"Resume":"Pause",accent,ready);
    control(challengeButton(1),"Retry [R]");
    control(challengeButton(2),"Fit [F]");
    control(challengeButton(3),paletteNames[s.palette],accent);
    control(challengeButton(4),s.longer?"Long [L]":"Fade [L]",accent,s.longer);
    std::snprintf(info,sizeof(info),"%g x",s.speed);
    control(challengeButton(5),info);
    control(challengeButton(6),done?"Next [Enter]":"Help [H]",done?accent:middle,done);
    line(x,h-94,w-x,rule);
    label(c.goal,x,h-84,16,paper,0.4f);
    label(*s.message?s.message:c.hint,x,h-61,15,middle,0.3f);
    const auto statusColor=failed?ink(4,s.palette):accent;
    label(s.progressText,x,h-32,15,statusColor,0.4f);
    const float barWidth=124,barX=w-x-110-barWidth;
    DrawRectangleRec({barX,h-27,barWidth,3},rule);
    DrawRectangleRec({barX,h-27,barWidth*static_cast<float>(std::clamp(s.progress,0.,1.)),3},statusColor);
    control({w-x-96,h-43,96,26},s.help?"Close [H]":"Guide [H]");
    if(s.help) {
        const auto rect=guideRect();const float left=rect.x,top=rect.y;
        DrawRectangleRec(rect,panel);DrawRectangleLinesEx(rect,1,rule);
        label("CONSTELLATION GUIDE",left+17,top+14,16,paper,2);
        line(left+17,top+38,left+rect.width-17,rule);
        constexpr std::array<std::pair<const char*,const char*>,10> rows{{
            {"Before launch","Drag a marked body to set velocity"},
            {"Dotted line","Four seconds of predicted motion"},
            {"Space","Launch / pause / resume"},
            {"R","Retry from the authored start"},
            {"F / wheel / right drag","Fit and pause / zoom / pan"},
            {"- +","Playback speed only"},
            {"K / L","Palette / exposure"},
            {"X / S","Export clean PNG / optional sound"},
            {"J","Collection / return to free garden"},
            {"Tab / H","Hide UI / close this guide"}}};
        float y=top+51;
        for(auto [key,value]:rows) {
            label(key,left+14,y,14,accent,0.3f);label(value,left+151,y,14,paper,0.3f);y+=22;
        }
        label("Only launch velocities are editable.",left+15,top+292,15,paper);
        label("Once launched, physics runs the plate.",left+15,top+318,15,middle);
        label("No score. Retry or leave at any time.",left+15,top+343,15,middle);
    }
    EndMode2D();
}
void drawChallengeMarks(const World& world,const View& view,const Challenge& c,
                        std::size_t collected,bool ready,int palette) {
    const auto col=ink(1,palette);
    const double scale=view.scale();
    for(std::size_t i=0;i<c.gates.size();++i) {
        const auto& gate=c.gates[i];const auto p=view.screen(gate.center);
        if(!onscreen(p,p)) continue;
        const float r=static_cast<float>(std::clamp(gate.radius*scale,3.,500.));
        const auto a=i<collected?70:i==collected?180:100;
        DrawRing(p,std::max(0.f,r-0.8f),r,0,360,48,alpha(col,a));
        char number[16];std::snprintf(number,sizeof(number),"%02zu",i+1);
        label(number,p.x+r+4,p.y-8,14,alpha(col,a));
    }
    if(!ready)return;
    for(int body:c.editable)if(body>=0&&static_cast<std::size_t>(body)<world.bodies().size()) {
        const auto& b=world.bodies()[body];const auto p=view.screen(world.relative(b.position));
        if(!onscreen(p,p))continue;
        DrawRing(p,10,11,0,360,48,alpha(col,150));
        label("LAUNCH",p.x+14,p.y-9,13,alpha(col,214),1.2f);
        const auto v=b.velocity;
        if(std::hypot(v.x,v.y)>0.05) {
            const auto tip=view.screen(world.relative(b.position+v*(1/0.65)));
            arrow(p,tip,alpha(ink(b.ink,palette),150));
        }
    }
}
int catalogHit(Vector2 mouse,bool inChallenge) {
    const auto p=logical(mouse);
    for(std::size_t i=0;i<challenges.size();++i)
        if(CheckCollisionPointRec(p,catalogRow(static_cast<int>(i))))return static_cast<int>(i);
    if(CheckCollisionPointRec(p,catalogClose(false)))return -2;
    if(inChallenge&&CheckCollisionPointRec(p,catalogClose(true)))return -3;
    return -1;
}
void drawCatalog(int focus,std::span<const bool> completed,bool inChallenge,int palette) {
    const auto col=ink(1,palette);const auto r=catalogPanel();
    BeginMode2D(Camera2D{{},{},0,uiScale()});
    DrawRectangleRec({0,0,logicalWidth(),logicalHeight()},{2,4,7,200});
    DrawRectangleRec(r,{12,18,23,255});DrawRectangleLinesEx(r,1,rule);
    DrawTextEx(folioFont,"Constellations",{r.x+19,r.y+14},34,0.4f,paper);
    label("SIX STUDIES  /  A COLLECTION OF ORBITAL PROBLEMS",r.x+21,r.y+52,13,dim,0.8f);
    for(std::size_t i=0;i<challenges.size();++i) {
        const auto b=catalogRow(static_cast<int>(i));const auto& c=challenges[i];
        const bool hot=CheckCollisionPointRec(logical(GetMousePosition()),b);
        const bool active=static_cast<int>(i)==focus;
        if(active)DrawRectangleRec(b,{24,38,44,255});
        else if(hot)DrawRectangleRec(b,{19,27,34,255});
        DrawRectangleLinesEx(b,1,active?col:hot?middle:rule);
        char n[12];std::snprintf(n,sizeof(n),"%02zu",i+1);
        label(n,b.x+10,b.y+12,16,col,1);
        label(c.title,b.x+43,b.y+5,18,paper,0.25f);
        label(c.goal,b.x+43,b.y+27,13,middle,0.15f);
        if(completed[i])label("SOLVED",b.x+b.width-70,b.y+14,13,col,1.1f);
    }
    control(catalogClose(false),"Close [Esc]");
    if(inChallenge)control(catalogClose(true),"Free garden");
    label("Choose any plate  /  Enter to begin",r.x+20,r.y+r.height-37,14,middle,0.2f);
    EndMode2D();
}

ArchiveAction archiveHit(Vector2 mouse) {
    const auto p=logical(mouse);
    constexpr std::array actions{ArchiveAction::save,ArchiveAction::load,ArchiveAction::exportImage,
        ArchiveAction::sound,ArchiveAction::close,ArchiveAction::previousPage,ArchiveAction::nextPage};
    for(std::size_t i=0;i<actions.size();++i)
        if(CheckCollisionPointRec(p,archiveControl(static_cast<int>(i))))return actions[i];
    return ArchiveAction::none;
}
int archiveRowHit(Vector2 mouse) {
    const auto p=logical(mouse);
    for(int i=0;i<5;++i)if(CheckCollisionPointRec(p,archiveRow(i)))return i;
    return -1;
}
void drawArchive(const ArchiveHud& s) {
    const auto col=ink(1,s.palette);const auto r=archivePanel();
    BeginMode2D(Camera2D{{},{},0,uiScale()});
    DrawRectangleRec({0,0,logicalWidth(),logicalHeight()},{2,4,7,200});
    DrawRectangleRec(r,{12,18,23,255});DrawRectangleLinesEx(r,1,rule);
    DrawTextEx(folioFont,"Garden archive",{r.x+19,r.y+14},34,0.4f,paper);
    label("NAMED PLATES  /  LOCAL DRAWINGS",r.x+21,r.y+52,13,dim,0.8f);
    const Rectangle input{r.x+20,r.y+86,r.width-154,28};
    DrawRectangleRec(input,{20,32,38,255});DrawRectangleLinesEx(input,1,col);
    const std::string inputText=*s.name?s.name:"Type a name (A-Z, 0-9, space, _ or -)";
    clippedLabel(inputText,input.x+9,input.y+6,input.width-18,15,*s.name?paper:dim);
    if(*s.name&&static_cast<int>(GetTime()*2)%2==0) {
        const float cx=std::min(input.x+input.width-10,input.x+10+textWidth(s.name,15,0.3f));
        DrawLineEx({cx,input.y+5},{cx,input.y+23},1,col);
    }
    control(archiveControl(0),"Save new",col);
    for(int i=0;i<5;++i) {
        const auto row=archiveRow(i);const int n=s.first+i;
        DrawRectangleLinesEx(row,1,n==s.selected?col:rule);
        if(n>=0&&n<static_cast<int>(s.names.size())) {
            if(n==s.selected)DrawRectangleRec({row.x+1,row.y+1,row.width-2,row.height-2},{24,38,44,255});
            label(s.names[n].c_str(),row.x+12,row.y+6,16,n==s.selected?paper:middle,0.4f);
        } else if(n==0) label("No saved gardens yet",row.x+12,row.y+6,15,dim,0.3f);
    }
    control(archiveControl(1),"Load selected",s.selected>=0?col:dim);
    control(archiveControl(2),"Export PNG",col);
    control(archiveControl(3),s.sound?"Sound: on":"Sound: off",s.sound?col:middle);
    control(archiveControl(5),"<");
    control(archiveControl(6),">");
    label("Loading replaces the current free garden.",r.x+21,r.y+334,14,middle,0.2f);
    clippedLabel(s.location,r.x+21,r.y+355,r.width-42,14,dim);
    clippedLabel(s.message,r.x+21,r.y+r.height-37,r.width-155,14,col);
    control(archiveControl(4),"Close [Esc]");
    EndMode2D();
}
} // namespace gg
