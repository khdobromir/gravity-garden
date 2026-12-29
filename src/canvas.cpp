#include "canvas.hpp"
#include "score_demos.hpp"
#include <rlgl.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>

namespace gg {
namespace {
constexpr unsigned char textBytes[]{
#include "text.inc"
};
constexpr unsigned char mediumBytes[]{
#include "text-medium.inc"
};
constexpr unsigned char folioBytes[]{
#include "folio.inc"
};
enum class Face { regular, medium, folio };
struct Atlas {
    Font font{};
    Face face=Face::regular;
    int pixels{};
    std::uint64_t used{};
};
// Small, bounded LRU: native-size atlases are reused across ordinary frames
// and as the drawable is resized. Do not retain one texture per window size.
std::array<Atlas,24> atlases{};
std::uint64_t atlasUse{};
Font atlas(Face face,int pixels) {
    for(auto& a:atlases) if(a.pixels==pixels && a.face==face) {
        a.used=++atlasUse;return a.font;
    }
    auto& a=*std::ranges::min_element(atlases,{},&Atlas::used);
    if(a.pixels) {
        rlDrawRenderBatchActive(); // No pending vertices may reference the evicted texture.
        UnloadFont(a.font);
    }
    const auto bytes=face==Face::regular?std::span<const unsigned char>{textBytes}:
                     face==Face::medium?std::span<const unsigned char>{mediumBytes}:
                                         std::span<const unsigned char>{folioBytes};
    a={LoadFontFromMemory(".ttf",bytes.data(),static_cast<int>(bytes.size()),pixels,nullptr,95),
       face,pixels,++atlasUse};
    if(a.font.texture.id!=GetFontDefault().texture.id)
        SetTextureFilter(a.font.texture,TEXTURE_FILTER_BILINEAR);
    return a.font;
}
struct TypeRun {
    Font font;
    float size,tracking;
    Vector2 scale;
};
TypeRun typeRun(Face face,int size,float tracking) {
    // All current text uses an axis-aligned orthographic transform. Use the
    // transform that is actually active: UI zoom and device scaling may
    // differ, and XWayland must not be scaled by the compositor factor twice.
    const auto model=rlGetMatrixModelview(),projection=rlGetMatrixProjection();
    const Vector2 scale{
        std::clamp(std::abs(model.m0*projection.m0)*GetRenderWidth()*.5f,.5f,4.f),
        std::clamp(std::abs(model.m5*projection.m5)*GetRenderHeight()*.5f,.5f,4.f)};
    const int pixels=std::clamp(static_cast<int>(std::lround(size*scale.y)),8,128);
    // Exact native raster height and tracking on a whole-pixel grid. Only
    // fractional transforms (e.g. anisotropic DPI) require resampling.
    return {atlas(face,pixels),pixels/scale.y,std::round(tracking*scale.x)/scale.x,scale};
}
void drawType(Face face,const char* text,float x,float y,int size,Color color,float tracking) {
    const auto r=typeRun(face,size,tracking);
    DrawTextEx(r.font,text,{std::round(x*r.scale.x)/r.scale.x,std::round(y*r.scale.y)/r.scale.y},
               r.size,r.tracking,color);
}
int typeWidth(Face face,const char* text,int size,float tracking) {
    const auto r=typeRun(face,size,tracking);
    return static_cast<int>(std::ceil(MeasureTextEx(r.font,text,r.size,r.tracking).x));
}
void mediumLabel(const char* text,float x,float y,int size,Color color,float tracking=.35f) {
    drawType(Face::medium,text,x,y,size,color,tracking);
}
int mediumWidth(const char* text,int size,float tracking=.35f) {
    return typeWidth(Face::medium,text,size,tracking);
}
constexpr Color paper{224,231,232,255}, middle{174,188,194,255}, dim{139,157,166,255};
constexpr Color rule{52,65,73,230}, panel{12,18,23,248};
Color alpha(Color c,int a) { c.a=static_cast<unsigned char>(std::clamp(a,0,255)); return c; }
bool onscreen(Vector2 p,Vector2 q,const View& view) {
    return !(std::max(p.x,q.x)<-12 || std::min(p.x,q.x)>view.pixelWidth()+12
          || std::max(p.y,q.y)<-12 || std::min(p.y,q.y)>view.pixelHeight()+12);
}
constexpr int margin=24;
float uiScale(int width,int height) {
    return std::clamp(std::min(width/1280.f,height/800.f),1.f,1.35f);
}
float uiScale() {return uiScale(GetScreenWidth(),GetScreenHeight());}
float logicalWidth() {return GetScreenWidth()/uiScale();}
float logicalHeight() {return GetScreenHeight()/uiScale();}
Vector2 logical(Vector2 p) {const float s=uiScale();return {p.x/s,p.y/s};}
float viewportCenterY(const View& view) {
    return view.pixelHeight()*0.5f+30.f*uiScale(view.pixelWidth(),view.pixelHeight());
}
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
    const Face face=active?Face::medium:Face::regular;
    drawType(face,text,r.x+(r.width-typeWidth(face,text,16,.0f))/2,r.y+5,
             16,hot?paper:accent,.0f);
}
Rectangle modeButton(bool challenge=false) {
    return {logicalWidth()*0.5f-(challenge?77:136),43,154,29};
}
Rectangle archiveButton() {return {logicalWidth()*0.5f+25,43,111,29};}
Rectangle layersButton() {return {logicalWidth()-margin-348,logicalHeight()-50,84,28};}
Rectangle scoreButton() {return {logicalWidth()-margin-438,logicalHeight()-50,84,28};}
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
    const Face face=active?Face::medium:Face::regular;
    drawType(face,text,r.x+(r.width-typeWidth(face,text,16,.0f))/2,r.y+5,
             16,hot?paper:accent,.0f);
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
int View::pixelWidth() const {return width>0?width:GetScreenWidth();}
int View::pixelHeight() const {return height>0?height:GetScreenHeight();}
double View::scale() const {
    return std::max(1.0,std::min(pixelWidth()/112.0,(pixelHeight()-190*uiScale(pixelWidth(),pixelHeight()))/78.0))*zoom;
}
Vector2 View::screen(Vec p) const {
    const double s=scale();
    return {static_cast<float>(std::clamp((p.x-center.x)*s+pixelWidth()*0.5,-1e7,1e7)),
            static_cast<float>(std::clamp((center.y-p.y)*s+viewportCenterY(*this),-1e7,1e7))};
}
Vec View::world(Vector2 p) const {
    const double s=scale();
    return {center.x+(p.x-pixelWidth()*0.5)/s,center.y-(p.y-viewportCenterY(*this))/s};
}
void View::zoomAt(Vector2 p,double wheel) {
    auto anchor=world(p);
    zoom=std::clamp(zoom*std::pow(1.16,wheel),0.015,18.0);
    center=center+anchor-world(p);
}
namespace {
Color rgbColor(unsigned rgb) {
    return {static_cast<unsigned char>(rgb>>16),static_cast<unsigned char>(rgb>>8),
            static_cast<unsigned char>(rgb),255};
}
} // namespace
Color ink(unsigned i,int palette) {
    return rgbColor(paletteRgb(i,palette));
}
Color bodyInk(const Body& body,int palette) {
    return rgbColor(body.style.customRgb.value_or(paletteRgb(body.ink,palette)));
}
namespace {
Color trailLight(Color c,double brightness) {
    // At unity keep the original pigment. Shadows deepen below unity;
    // brighter marks pick up a little paper-white without clipping the hue.
    auto channel=[brightness](unsigned char value) -> unsigned char {
        return static_cast<unsigned char>(std::lround(brightness<=1
            ? value*brightness : value+(255-value)*0.6*(brightness-1)));
    };
    return {channel(c.r),channel(c.g),channel(c.b),255};
}
} // namespace
Color field(int palette) {
    constexpr std::array<Color,4> backgrounds{{{6,9,13,255},{13,8,8,255},{5,10,16,255},{11,12,15,255}}};
    return backgrounds[static_cast<std::size_t>(std::clamp(palette,0,3))];
}
void loadType() {
    // Warm common atlases; other sizes are created at their actual drawable size.
    atlas(Face::regular,14);
    atlas(Face::regular,16);
    atlas(Face::medium,16);
    atlas(Face::folio,40);
}
void unloadType() {
    for(auto& a:atlases) {
        if(a.pixels) UnloadFont(a.font);
        a={};
    }
    atlasUse=0;
}
void label(const char* text,float x,float y,int size,Color c,float tracking) {
    drawType(Face::regular,text,x,y,size,c,tracking);
}
int textWidth(const char* s,int size,float tracking) {
    return typeWidth(Face::regular,s,size,tracking);
}
namespace {
// The caller supplies chronological samples plus a final endpoint. Frozen
// traces use exactly the same geometry, fading and thinning as live paths.
template<class Point>
void ribbon(const View& view,std::size_t count,Point point,Color pigment,bool longer,
            double strokeWidth,double brightness,double alpha) {
    if(!count || alpha==0) return;
    // A soft-edged ribbon in screen pixels: the camera never changes the ink width.
    // Neighbouring strips share their vertices, so bends have neither cracks nor caps.
    constexpr std::array<float,6> widths{-2.7f,-1.05f,-0.30f,0.30f,1.05f,2.7f};
    constexpr std::array<float,6> opacity{0,0.15f,1,1,0.15f,0};
    const Color col=trailLight(pigment,brightness);
    const float width=static_cast<float>(strokeWidth);
    const float alphaScale=static_cast<float>(alpha);
    // Scale coverage independently of pigment; a brighter mark also lifts its soft edges.
    std::array<float,widths.size()> offsets{},density{};
    for(std::size_t k=0;k<widths.size();++k) {
        offsets[k]=width*widths[k];
        const float bloom=(k==1 || k==4) ? static_cast<float>(std::max(1.,brightness)) : 1.f;
        density[k]=alphaScale*opacity[k]*bloom;
    }
    Vector2 a=view.screen(point(0)),previousNormal{};
    auto stamp=[&](Vector2 p,Vector2 normal,std::size_t k,float strength) {
        rlColor4ub(col.r,col.g,col.b,static_cast<unsigned char>(strength*density[k]));
        rlVertex2f(p.x+normal.x*offsets[k],p.y+normal.y*offsets[k]);
    };
    bool first=true;
    // Long exposures retain 6x more samples but old geometry is thinned.
    // Keep the latest 960 samples intact and every fourth older one.
    const std::size_t old=count>trailCapacity?count-trailCapacity:0;
    const float base=longer?14.f:22.f;
    const float span=longer?156.f:192.f;
    float startAlpha=base;
    for(std::size_t j=1;j<=count;j=std::min(count+1,j+(j<old?4:1))) {
        Vector2 z=view.screen(point(j));
        const float dx=z.x-a.x,dy=z.y-a.y,len=std::hypot(dx,dy);
        if(len<0.42f) continue;
        const Vector2 normal{-dy/len,dx/len};
        if(first){previousNormal=normal;first=false;}
        const float strength=base+span*static_cast<float>(j)/static_cast<float>(count);
        if(onscreen(a,z,view)) {
            rlCheckRenderBatchLimit(20);
            for(std::size_t k=0;k+1<widths.size();++k) {
                stamp(a,previousNormal,k,startAlpha); stamp(a,previousNormal,k+1,startAlpha);
                stamp(z,normal,k+1,strength); stamp(z,normal,k,strength);
            }
        }
        a=z;previousNormal=normal;startAlpha=strength;
    }
}
} // namespace
void drawFrozenLayers(std::span<const FrozenLayer> layers,const View& view) {
    if(layers.empty()) return;
    rlSetTexture(0);
    rlBegin(RL_QUADS);
    // Bottom to top. Coordinates were captured in each layer's drawing
    // reference, not the current simulation reference; do not subtract origin.
    for(const auto& layer:layers) {
        if(!layer.visible || layer.opacity==0) continue;
        for(const auto& trace:layer.traces) {
            if(trace.samples.size()<2) continue;
            ribbon(view,trace.samples.size()-1,[&](std::size_t j){return trace.samples[j];},
                   rgbColor(trace.rgb),layer.longExposure,trace.width,trace.brightness,
                   trace.opacity*layer.opacity);
        }
    }
    rlEnd();
}
void drawTrailsOnly(const World& w,const View& view,int palette) {
    const auto origin=w.origin();
    rlSetTexture(0);
    rlBegin(RL_QUADS);
    for(std::size_t n=0;n<w.bodies().size();++n) {
        const auto& b=w.bodies()[n]; const auto& path=w.trail(n);
        if(!b.style.showTrail) continue;
        ribbon(view,path.size(),[&](std::size_t j){return j==path.size()?b.position-origin:path[j];},
               bodyInk(b,palette),w.longExposure(),b.style.width,b.style.brightness,b.style.opacity);
    }
    rlEnd();
}
void drawGarden(const World& w,const View& view,int selected,int palette) {
    drawTrailsOnly(w,view,palette);
    drawBodies(w,view,selected,palette);
}
void drawBodies(const World& w,const View& view,int selected,int palette) {
    const auto origin=w.origin();
    for(std::size_t i=0;i<w.bodies().size();++i) {
        const auto& b=w.bodies()[i];
        if(!b.style.showBody) continue;
        const auto p=view.screen(b.position-origin); const auto c=bodyInk(b,palette);
        if(!onscreen(p,p,view)) continue;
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
        if(len>0 && len<4.f*std::hypot(view.pixelWidth(),view.pixelHeight()) && onscreen(last,p,view)) {
            for(float d=until;d<len;d+=8) {
                const Vector2 q{last.x+dx*d/len,last.y+dy*d/len};
                if(onscreen(q,q,view)) DrawCircleV(q,1.05f,alpha(c,175));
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
    if(CheckCollisionPointRec(logical(p),layersButton())) return Action::layers;
    if(CheckCollisionPointRec(logical(p),scoreButton())) return Action::score;
    constexpr std::array actions{Action::pause,Action::speed,Action::help,Action::star,Action::planet,
        Action::fit,Action::restore,Action::palette,Action::frame,Action::exposure,Action::next,Action::erase};
    for(std::size_t i=0;i<actions.size();++i)
        if(CheckCollisionPointRec(logical(p),button(static_cast<int>(i)))) return actions[i];
    return Action::none;
}
Rectangle guideRect() {
    return {logicalWidth()-margin-440,134,440,397};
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
    drawType(Face::folio,"Gravity Garden",x,26,40,paper,.4f);
    label("AN ATLAS OF ORBITS",x+2,70,14,dim,.7f);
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
    DrawCircle(x+4,h-36,3.8f,s.selectedInk.value_or(ink(s.color,s.palette)));
    std::snprintf(info,sizeof(info),"%s  /  MASS %.3g",s.selected<0?(s.mass>=40?"STAR":"PLANET"):"SELECTED",s.mass);
    label(info,x+17,h-49,17,paper,0.8f);
    clippedLabel(!*s.message?(s.selected<0?"Drag empty space to launch":"V-drag velocity / Shift-drag move"):s.message,
        x+17,h-29,scoreButton().x-x-29,16,middle);
    control(scoreButton(),"Score [Y]",accent);
    control(layersButton(),"Layers [Z]",s.layersOpen||s.frozenCount?accent:middle,s.layersOpen);
    badge(0,s.paused?"Resume":"Pause"); badge(1,"Speed"); badge(2,s.help?"Close [H]":"Guide [H]");
    if(s.help) {
        const auto rect=guideRect();
        const float left=rect.x,top=rect.y,right=left+rect.width;
        DrawRectangleRec(rect,panel);
        DrawRectangleLinesEx(rect,1,rule);
        mediumLabel("FIELD GUIDE",left+17,top+14,17,paper,.5f);
        line(left+17,top+38,right-17,rule);
        constexpr std::array<std::pair<const char*,const char*>,22> rows{{
            {"Left drag empty","Plant + set launch velocity"},
            {"Click body / I","Inspect body / cycle selection"},
            {"V / Alt + drag","Set selected body's velocity"},
            {"Shift + drag","Move a body"},
            {"T / P  /  [ ] M","Star / planet / mass adjustment"},
            {"Right drag / wheel","Pan / zoom"},
            {"F  /  R","Fit + pause / last edit checkpoint"},
            {"Shift + R / U","Original study / undo edit"},
            {"1 - 5  /  N","Load a study / blank canvas"},
            {"J","Open Constellations collection"},
            {"O","Save / load named gardens"},
            {"X / Shift+X / S","PNG / print size / sound"},
            {"B  /  G","Cycle frame / follow selection"},
            {"K  /  L","Palette / exposure length"},
            {"Z","Layer stack / freeze visible ink"},
            {"Y","Score / choreograph orbital events"},
            {"C  /  A","Clear active ink / view only trails"},
            {"Space  /  - +","Pause / time scale"},
            {"Delete  /  Esc","Remove / deselect or cancel"},
            {"Tab  /  H","Hide UI / guide"},
            {"F11","Toggle monitor fullscreen"},
            {"Q","Quit"}}};
        float y=top+44;
        for(auto [key,value]:rows) {
            label(key,left+15,y,14,accent,0.f); label(value,left+163,y,14,paper,0.f); y+=16;
        }
    }
    EndMode2D();
}

namespace {
// The hit targets and drawing use the same logical-space layout, even on HiDPI screens.
struct Instrument {
    Rectangle panel{logicalWidth()-margin-300,134,300,382};
    Rectangle box(float left,float top,float width,float height) const {
        return {panel.x+left,panel.y+top,width,height};
    }
    Rectangle nav(int i) const { return box(196+i*28,16,24,24); }
    Rectangle swatch(int i) const { return box(14+i*27,82,25,26); }
    Rectangle hex() const { return box(187,82,99,26); }
    Rectangle toggle(int i) const { return box(14+i*140,234,132,25); }
    Rectangle step(float y,int sign) const {return box(sign<0?158:260,y,26,23);}
};
constexpr std::array<InspectorControl,3> navControls{
    InspectorControl::previous,InspectorControl::next,InspectorControl::close};
struct StepRow { InspectorControl control; const char* name; float y; };
constexpr std::array<StepRow,6> stepRows{{
    {InspectorControl::width,"Width",138},
    {InspectorControl::brightness,"Brightness",166},
    {InspectorControl::opacity,"Opacity",194},
    {InspectorControl::mass,"Mass",289},
    {InspectorControl::velocityX,"Velocity X",317},
    {InspectorControl::velocityY,"Velocity Y",345}
}};
void instrumentKey(Rectangle r,const char* text,Color color,bool enabled=true) {
    const bool hot=enabled&&CheckCollisionPointRec(logical(GetMousePosition()),r);
    if(hot) DrawRectangleRec(r,{27,39,45,245});
    DrawRectangleLinesEx(r,1,hot?middle:rule);
    mediumLabel(text,r.x+(r.width-mediumWidth(text,16,0.f))*.5f,
                r.y+(r.height-16)*.5f,16,enabled?color:dim,0.f);
}
} // namespace

InspectorHit inspectorHit(Vector2 mouse) {
    const auto p=logical(mouse); const Instrument ui;
    auto hit=[&](Rectangle r){return CheckCollisionPointRec(p,r);};
    if(!hit(ui.panel)) return {};
    for(int i=0;i<3;++i) if(hit(ui.nav(i))) return {navControls[i],0};
    for(int i=0;i<6;++i) if(hit(ui.swatch(i))) return {InspectorControl::swatch,i};
    if(hit(ui.hex())) return {InspectorControl::hex,0};
    for(auto row:stepRows)
        for(int sign:{-1,1}) if(hit(ui.step(row.y,sign))) return {row.control,sign};
    if(hit(ui.toggle(0))) return {InspectorControl::showBody,0};
    if(hit(ui.toggle(1))) return {InspectorControl::showTrail,0};
    return {};
}
bool inspectorOccludes(Vector2 mouse) {
    return CheckCollisionPointRec(logical(mouse),Instrument{}.panel);
}
void drawInspector(const Body& body,int selected,int count,int palette,std::optional<std::string_view> hexDraft) {
    const Instrument ui; const auto r=ui.panel;
    const auto current=bodyInk(body,palette), accent=ink(1,palette);
    char text[64]{};
    BeginMode2D(Camera2D{{},{},0,uiScale()});
    DrawRectangleRec(r,panel);
    DrawRectangleLinesEx(r,1,rule);
    std::snprintf(text,sizeof text,"ATELIER  /  %02d OF %02d",selected+1,count);
    label(text,r.x+14,r.y+8,14,middle,.35f);
    mediumLabel("Body inspector",r.x+13,r.y+26,20,paper,0.f);
    instrumentKey(ui.nav(0),"<",middle);
    instrumentKey(ui.nav(1),">",middle);
    instrumentKey(ui.nav(2),"x",middle);
    line(r.x+14,r.y+53,r.x+r.width-14,rule);

    auto caption=[&](float y,const char* title){label(title,r.x+14,r.y+y,14,dim,.35f);};
    caption(64,"INK");
    const char* guidance=hexDraft?"Enter set / Esc cancel":"Click hex to mix";
    label(guidance,r.x+r.width-14-textWidth(guidance,14,0.f),r.y+64,14,middle,0.f);
    const auto pointer=logical(GetMousePosition());
    for(int i=0;i<6;++i) {
        const auto cell=ui.swatch(i); const auto color=ink(i,palette);
        const bool active=!body.style.customRgb && body.ink%6==static_cast<unsigned>(i);
        if(active || CheckCollisionPointRec(pointer,cell))
            DrawRectangleLinesEx(cell,1,active?color:rule);
        DrawRectangleRec({cell.x+5,cell.y+6,cell.width-10,cell.height-12},color);
    }
    const auto input=ui.hex();
    DrawRectangleLinesEx(input,1,hexDraft?accent:body.style.customRgb?middle:rule);
    if(hexDraft && !hexDraft->empty())
        std::snprintf(text,sizeof text,"#%.*s",static_cast<int>(std::min<std::size_t>(6,hexDraft->size())),hexDraft->data());
    else if(hexDraft) std::snprintf(text,sizeof text,"#RRGGBB");
    else std::snprintf(text,sizeof text,"#%02X%02X%02X",static_cast<unsigned>(current.r),
                       static_cast<unsigned>(current.g),static_cast<unsigned>(current.b));
    mediumLabel(text,input.x+(input.width-mediumWidth(text,16,0.f))*.5f,input.y+5,16,hexDraft&&hexDraft->empty()?dim:paper,0.f);

    caption(119,"STROKE");
    const auto sample=trailLight(current,body.style.brightness);
    DrawLineEx({r.x+225,r.y+125},{r.x+285,r.y+125},static_cast<float>(1.4*body.style.width),
               alpha(sample,static_cast<int>(215*body.style.opacity)));
    line(r.x+14,r.y+226,r.x+r.width-14,rule);
    for(int i=0;i<2;++i) {
        const auto key=ui.toggle(i);
        const bool visible=i==0?body.style.showBody:body.style.showTrail;
        if(CheckCollisionPointRec(pointer,key)) DrawRectangleRec(key,{27,39,45,245});
        DrawRectangleLinesEx(key,1,rule);
        DrawCircleLines(static_cast<int>(key.x+12),static_cast<int>(key.y+12),4.f,visible?accent:dim);
        if(visible) DrawCircleV({key.x+12,key.y+12},2.1f,accent);
        const char* what=i==0?(visible?"Body: visible":"Body: hidden"):(visible?"Trail: visible":"Trail: hidden");
        label(what,key.x+23,key.y+5,16,visible?paper:middle,0.f);
    }
    caption(270,"MOTION");
    for(auto row:stepRows) {
        switch(row.control) {
            case InspectorControl::width:std::snprintf(text,sizeof text,"%gx",body.style.width); break;
            case InspectorControl::brightness:std::snprintf(text,sizeof text,"%.0f%%",body.style.brightness*100); break;
            case InspectorControl::opacity:std::snprintf(text,sizeof text,"%.0f%%",body.style.opacity*100); break;
            case InspectorControl::mass:std::snprintf(text,sizeof text,"%.3g",body.mass); break;
            case InspectorControl::velocityX:std::snprintf(text,sizeof text,"%.3g",body.velocity.x); break;
            case InspectorControl::velocityY:std::snprintf(text,sizeof text,"%.3g",body.velocity.y); break;
            default:break;
        }
        label(row.name,r.x+17,r.y+row.y+3,16,paper,0.3f);
        instrumentKey(ui.step(row.y,-1),"-",middle);
        // Long scientific notation from an unusual imported velocity must
        // never overlap the two step buttons.
        if(mediumWidth(text,16,0.f)>70 && (row.control==InspectorControl::velocityX||row.control==InspectorControl::velocityY))
            std::snprintf(text,sizeof text,"%.1g",row.control==InspectorControl::velocityX?body.velocity.x:body.velocity.y);
        mediumLabel(text,r.x+222-mediumWidth(text,16,0.f)*.5f,r.y+row.y+4,16,paper,0.f);
        instrumentKey(ui.step(row.y,1),"+",middle);
    }
    EndMode2D();
}
namespace {
const char* referenceName(Reference r) {
    switch(r) {
        case Reference::inertial: return "Inertial";
        case Reference::barycentric: return "Mass center";
        case Reference::following: return "Following";
    }
    return "";
}
struct LayerInstrument {
    Rectangle panel{logicalWidth()-margin-324,134,324,398};
    Rectangle box(float left,float top,float w,float h) const {
        return {panel.x+left,panel.y+top,w,h};
    }
    Rectangle close() const { return box(284,16,26,24); }
    Rectangle freeze() const { return box(165,69,137,32); }
    Rectangle row(std::size_t top) const { return box(14,150+54*static_cast<float>(top),296,51); }
    Rectangle key(std::size_t top,int i) const {
        constexpr std::array<float,6> x{4,73,102,148,220,251};
        constexpr std::array<float,6> width{64,25,25,22,22,41};
        const auto r=row(top);
        return {r.x+x[i],r.y+23,width[i],24};
    }
};
constexpr std::array layerControls{LayerControl::visibility,LayerControl::raise,
    LayerControl::lower,LayerControl::opacity,LayerControl::opacity,LayerControl::remove};
struct FrameInstrument {
    Rectangle panel{(logicalWidth()-534)*.5f,(logicalHeight()-223)*.5f,534,223};
    Rectangle key(int i) const {
        constexpr std::array<float,3> x{18,214,397}, width{188,175,119};
        return {panel.x+x[i],panel.y+169,width[i],32};
    }
};
constexpr std::array frameActions{FrameAction::freeze,FrameAction::discard,FrameAction::cancel};
} // namespace

LayerHit layerHit(Vector2 mouse,std::size_t count) {
    const auto p=logical(mouse); const LayerInstrument ui;
    auto hit=[&](Rectangle r){return CheckCollisionPointRec(p,r);};
    if(hit(ui.close()))return {LayerControl::close};
    if(hit(ui.freeze()))return {LayerControl::freeze};
    for(std::size_t top=0;top<std::min(count,maxFrozenLayers);++top)
        for(std::size_t i=0;i<layerControls.size();++i)
            if(hit(ui.key(top,static_cast<int>(i))))
                return {layerControls[i],count-1-top,i==3?-1:i==4?1:0};
    return {};
}
bool layersOccludes(Vector2 mouse) {
    return CheckCollisionPointRec(logical(mouse),LayerInstrument{}.panel);
}
void drawLayerPanel(std::span<const FrozenLayer> layers,bool canFreeze,int palette) {
    const LayerInstrument ui;const auto r=ui.panel;const auto accent=ink(1,palette);
    char text[64]{};
    BeginMode2D(Camera2D{{},{},0,uiScale()});
    DrawRectangleRec(r,panel);DrawRectangleLinesEx(r,1,rule);
    label("ATELIER  /  LAYER STACK",r.x+14,r.y+8,14,middle,.35f);
    mediumLabel("Layers",r.x+13,r.y+26,20,paper,0.f);
    instrumentKey(ui.close(),"x",middle);
    line(r.x+14,r.y+53,r.x+r.width-14,rule);

    const auto active=ui.box(14,60,296,54);
    DrawRectangleRec(active,{23,36,41,255});
    DrawRectangleLinesEx(active,1,rule);
    label("ACTIVE DRAWING",active.x+8,active.y+6,14,accent,.35f);
    label("Freeze visible ink",active.x+8,active.y+25,16,paper,0.f);
    const bool full=layers.size()>=maxFrozenLayers;
    instrumentKey(ui.freeze(),full?"Stack full":canFreeze?"Freeze + clear":"No visible ink",accent,
        canFreeze&&!full);
    label("Clears active ink, including hidden trails.",r.x+14,r.y+118,14,middle,0.f);
    std::snprintf(text,sizeof text,"FROZEN  /  %zu OF %zu",layers.size(),maxFrozenLayers);
    label(text,r.x+14,r.y+135,14,dim,0.f);
    constexpr const char* order="TOP TO BOTTOM";
    label(order,r.x+r.width-14-textWidth(order,14,0.f),r.y+135,14,dim,0.f);
    if(layers.empty()) {
        label("No layers yet.",r.x+20,r.y+165,17,paper,0.25f);
        label("Frozen paths keep their color and shape.",r.x+20,r.y+191,15,middle,0.1f);
        label("Build up a plate one drawing at a time.",r.x+20,r.y+213,15,middle,0.1f);
    }
    for(std::size_t top=0;top<std::min(layers.size(),maxFrozenLayers);++top) {
        const auto index=layers.size()-1-top;
        const auto& layer=layers[index];const auto row=ui.row(top);
        DrawRectangleLinesEx(row,1,rule);
        std::snprintf(text,sizeof text,"Layer %02zu / %s",index+1,referenceName(layer.reference));
        label(text,row.x+6,row.y+3,16,layer.visible?paper:dim,0.f);
        const auto sampleCount=std::min<std::size_t>(6,layer.traces.size());
        for(std::size_t k=0;k<sampleCount;++k) {
            const auto c=rgbColor(layer.traces[k].rgb);
            DrawRectangleRec({row.x+row.width-8-12*static_cast<float>(sampleCount-k),row.y+7,9,10},
                             layer.visible?c:alpha(c,65));
        }
        instrumentKey(ui.key(top,0),layer.visible?"Hide":"Show",layer.visible?accent:middle);
        instrumentKey(ui.key(top,1),"^",middle,index+1<layers.size());
        instrumentKey(ui.key(top,2),"v",middle,index>0);
        instrumentKey(ui.key(top,3),"-",middle,layer.opacity>0);
        std::snprintf(text,sizeof text,"%.0f%%",layer.opacity*100);
        mediumLabel(text,row.x+195-mediumWidth(text,16,0.f)*.5f,row.y+28,16,paper,0.f);
        instrumentKey(ui.key(top,4),"+",middle,layer.opacity<1);
        instrumentKey(ui.key(top,5),"Del",middle);
    }
    label("U: undo edit  /  C, R, N: active ink",r.x+14,r.y+379,14,middle,0.f);
    EndMode2D();
}
FrameAction frameHit(Vector2 mouse) {
    const auto p=logical(mouse);const FrameInstrument ui;
    for(std::size_t i=0;i<frameActions.size();++i)
        if(CheckCollisionPointRec(p,ui.key(static_cast<int>(i)))) return frameActions[i];
    return FrameAction::none;
}
void drawFrameChoice(Reference from,Reference to,bool canFreeze,int palette) {
    const FrameInstrument ui;const auto r=ui.panel;const auto accent=ink(1,palette);
    char transition[88]{};
    std::snprintf(transition,sizeof transition,"%s  >  %s",referenceName(from),referenceName(to));
    BeginMode2D(Camera2D{{},{},0,uiScale()});
    DrawRectangleRec({0,0,logicalWidth(),logicalHeight()},{2,4,7,188});
    DrawRectangleRec(r,panel);DrawRectangleLinesEx(r,1,rule);
    label("DRAWING REFERENCE",r.x+18,r.y+12,14,middle,.35f);
    mediumLabel("Change drawing frame?",r.x+17,r.y+32,26,paper,0.f);
    label(transition,r.x+19,r.y+70,17,accent,0.6f);
    line(r.x+18,r.y+97,r.x+r.width-18,rule);
    label("Switching clears the active recording, including hidden trails.",r.x+19,r.y+106,15,paper,0.05f);
    label(canFreeze?"Freeze the visible ink first, or discard the live paths.":
        "Cannot freeze: the layer stack is full or no visible ink remains.",r.x+19,r.y+126,15,middle,0.05f);
    label("Existing frozen layers stay in place.",r.x+19,r.y+146,15,middle,0.1f);
    instrumentKey(ui.key(0),"Freeze & switch [Enter]",accent,canFreeze);
    instrumentKey(ui.key(1),"Switch / discard [D]",paper);
    instrumentKey(ui.key(2),"Cancel [Esc]",middle);
    EndMode2D();
}
namespace {
using SC=ScoreControl;
using SF=ScoreField;
constexpr std::array scoreToolbar{
    SC::play,SC::restart,SC::rate,SC::newScore,SC::demo,SC::demo,SC::demo,SC::archive,SC::exportImage};
struct ScoreInstrument {
    Rectangle sidebar{logicalWidth()-margin-332,114,332,360};
    Rectangle box(float x,float y,float w,float h) const {
        return {sidebar.x+x,sidebar.y+y,w,h};
    }
    Rectangle exit() const {return {logicalWidth()-margin-108,36,108,28};}
    Rectangle tool(std::size_t i) const {
        constexpr std::array<float,9> sizes{106,82,62,76,90,78,78,95,95};
        float x=margin;
        for(std::size_t k=0;k<i;++k)x+=sizes[k]+6;
        return {x,82,sizes[i],28};
    }
    Rectangle row(std::size_t i) const {return box(12,48+42*static_cast<float>(i),308,38);}
    Rectangle page(int sign) const {return box(sign<0?12:282,304,38,25);}
    Rectangle listKey(int i) const {
        constexpr std::array<float,3> x{12,116,220};
        return box(x[i],331,100,26);
    }
    Rectangle draftKey(bool save) const {return box(save?12:170,331,150,26);}
    Rectangle field(std::size_t row,int sign) const {
        return box(sign<0?132:sign>0?294:161,49+26*static_cast<float>(row),sign?25:129,24);
    }
    Rectangle timeline{margin,logicalHeight()-118,logicalWidth()-2*margin,106};
    Rectangle track() const {return {timeline.x+10,timeline.y+49,timeline.width-20,21};}
    Rectangle markerRail() const {return {timeline.x+4,timeline.y+29,timeline.width-8,20};}
    Rectangle length(int sign) const {
        return {timeline.x+timeline.width-(sign<0?126.f:sign>0?27.f:98.f),
                timeline.y+3,sign?24.f:69.f,24};
    }
    float tickX(Tick t,Tick duration) const {
        const auto line=track();
        return line.x+line.width*static_cast<float>(std::min(t,duration))/static_cast<float>(std::max<Tick>(1,duration));
    }
    Tick seek(Vector2 p,Tick duration) const {
        const auto line=track();
        const auto portion=std::clamp((p.x-line.x)/line.width,0.f,1.f);
        return static_cast<Tick>(std::lround(static_cast<double>(portion)*duration));
    }
};
const char* eventName(EventKind kind) {
    switch(kind) {
        case EventKind::create:return "Create";
        case EventKind::mass:return "Mass";
        case EventKind::impulse:return "Impulse";
        case EventKind::remove:return "Remove";
        case EventKind::recordStart:return "Record start";
        case EventKind::recordStop:return "Record stop";
        case EventKind::frame:return "Frame";
        case EventKind::style:return "Style";
        case EventKind::freeze:return "Freeze";
        case EventKind::palette:return "Palette";
    }
    return "Event";
}
bool targetsBody(const ScoreEvent& e) {
    return e.kind==EventKind::create||e.kind==EventKind::mass||e.kind==EventKind::impulse||
           e.kind==EventKind::remove||e.kind==EventKind::style||
           (e.kind==EventKind::frame&&e.reference==Reference::following);
}
std::span<const SF> fields(const ScoreEvent& e) {
    constexpr static std::array plain{SF::time,SF::kind};
    constexpr static std::array create{SF::time,SF::kind,SF::body,SF::positionX,SF::positionY,
        SF::velocityX,SF::velocityY,SF::mass,SF::ink,SF::customRgb};
    constexpr static std::array mass{SF::time,SF::kind,SF::body,SF::mass};
    constexpr static std::array impulse{SF::time,SF::kind,SF::body,SF::deltaX,SF::deltaY};
    constexpr static std::array remove{SF::time,SF::kind,SF::body};
    constexpr static std::array frame{SF::time,SF::kind,SF::reference};
    constexpr static std::array follow{SF::time,SF::kind,SF::reference,SF::body};
    constexpr static std::array style{SF::time,SF::kind,SF::body,SF::ink,SF::customRgb,SF::width,
        SF::brightness,SF::opacity,SF::showBody,SF::showTrail};
    constexpr static std::array palette{SF::time,SF::kind,SF::palette};
    switch(e.kind) {
        case EventKind::create:return create;
        case EventKind::mass:return mass;
        case EventKind::impulse:return impulse;
        case EventKind::remove:return remove;
        case EventKind::frame:return e.reference==Reference::following?std::span<const SF>(follow):std::span<const SF>(frame);
        case EventKind::style:return style;
        case EventKind::palette:return palette;
        default:return plain;
    }
}
const char* fieldName(SF f) {
    switch(f) {
        case SF::duration:return "Duration (s)";
        case SF::time:return "Time (s)";
        case SF::kind:return "Event";
        case SF::body:return "Body ID";
        case SF::positionX:return "Position X";
        case SF::positionY:return "Position Y";
        case SF::velocityX:return "Velocity X";
        case SF::velocityY:return "Velocity Y";
        case SF::mass:return "Mass";
        case SF::deltaX:return "Impulse X";
        case SF::deltaY:return "Impulse Y";
        case SF::reference:return "Reference";
        case SF::ink:return "Swatch";
        case SF::width:return "Width";
        case SF::brightness:return "Brightness";
        case SF::opacity:return "Opacity (0-1)";
        case SF::showBody:return "Body";
        case SF::showTrail:return "Trail";
        case SF::customRgb:return "Custom RGB";
        case SF::palette:return "Palette";
    }
    return "";
}
bool editableValue(SF field) {
    switch(field) {
        case SF::kind:case SF::reference:case SF::ink:case SF::palette:
        case SF::showBody:case SF::showTrail:return false;
        default:return true;
    }
}
std::string fieldValue(const ScoreEvent& e,SF f) {
    const bool create=e.kind==EventKind::create;
    const auto& style=create?e.initial.style:e.style;
    const auto slot=create?e.initial.ink:e.ink;
    char text[64]{};
    auto real=[&](double v){std::snprintf(text,sizeof text,"%.4g",v);};
    switch(f) {
        case SF::duration:return "";
        case SF::time:std::snprintf(text,sizeof text,"%.3f",e.tick*dt);break;
        case SF::kind:return eventName(e.kind);
        case SF::body:std::snprintf(text,sizeof text,"%u",e.body);break;
        case SF::positionX:real(e.initial.position.x);break;
        case SF::positionY:real(e.initial.position.y);break;
        case SF::velocityX:real(e.initial.velocity.x);break;
        case SF::velocityY:real(e.initial.velocity.y);break;
        case SF::mass:real(create?e.initial.mass:e.mass);break;
        case SF::deltaX:real(e.delta.x);break;
        case SF::deltaY:real(e.delta.y);break;
        case SF::reference:return referenceName(e.reference);
        case SF::ink:std::snprintf(text,sizeof text,"Swatch %u",slot);break;
        case SF::width:real(style.width);break;
        case SF::brightness:real(style.brightness);break;
        case SF::opacity:real(style.opacity);break;
        case SF::showBody:return style.showBody?"Visible":"Hidden";
        case SF::showTrail:return style.showTrail?"Visible":"Hidden";
        case SF::customRgb:
            if(!style.customRgb)return "Palette";
            std::snprintf(text,sizeof text,"#%06X",*style.customRgb);break;
        case SF::palette:return paletteNames[static_cast<std::size_t>(std::clamp(e.palette,0,3))];
    }
    return text;
}
EventResult resultAt(const ScoreHud& h,std::size_t index) {
    const auto results=h.player.eventResults();
    return index<results.size()?results[index]:EventResult::pending;
}
bool eventIssue(EventResult r) {
    return r!=EventResult::pending&&r!=EventResult::applied;
}
void scoreValue(Rectangle r,std::string value,bool editing,Color accent,int size=16) {
    DrawRectangleRec(r,editing?Color{23,39,45,255}:Color{17,26,32,220});
    DrawRectangleLinesEx(r,1,editing?accent:rule);
    if(value.empty()&&editing)value="Type value";
    const auto width=mediumWidth(value.c_str(),size,0.f);
    if(width+10<=r.width)
        mediumLabel(value.c_str(),r.x+(r.width-width)*.5f,r.y+(r.height-size)*.5f,size,
                    editing?accent:paper,0.f);
    else clippedLabel(std::move(value),r.x+5,r.y+(r.height-size)*.5f,r.width-10,size,
                      editing?accent:paper);
}
struct PrintInstrument {
    Rectangle panel{(logicalWidth()-526)*.5f,(logicalHeight()-293)*.5f,526,293};
    Rectangle box(float x,float y,float w,float h) const {return {panel.x+x,panel.y+y,w,h};}
    Rectangle key(PrintControl c) const {
        switch(c) {
            case PrintControl::width:return box(18,96,238,30);
            case PrintControl::height:return box(270,96,238,30);
            case PrintControl::current:return box(18,138,152,29);
            case PrintControl::hd:return box(187,138,152,29);
            case PrintControl::uhd:return box(356,138,152,29);
            case PrintControl::toggleHeads:return box(18,181,212,29);
            case PrintControl::save:return box(246,245,138,30);
            case PrintControl::cancel:return box(392,245,116,30);
            default:return {};
        }
    }
};
constexpr std::array printControls{PrintControl::width,PrintControl::height,PrintControl::current,
    PrintControl::hd,PrintControl::uhd,PrintControl::toggleHeads,PrintControl::save,PrintControl::cancel};
} // namespace

ScoreHit scoreHit(Vector2 mouse,const ScoreHud& h) {
    const auto p=logical(mouse);const ScoreInstrument ui;
    auto hit=[&](Rectangle r){return CheckCollisionPointRec(p,r);};
    if(hit(ui.exit()))return {SC::exit};
    for(std::size_t i=0;i<scoreToolbar.size();++i)
        if(hit(ui.tool(i)))return {scoreToolbar[i],i>=4&&i<=6?static_cast<int>(i-4):0,
                                  scoreToolbar[i]==SC::rate?1:0};
    if(h.draft) {
        if(hit(ui.draftKey(true)))return {SC::apply};
        if(hit(ui.draftKey(false)))return {SC::cancelDraft};
        const auto rows=fields(*h.draft);
        for(std::size_t i=0;i<rows.size();++i) {
            for(int sign:{-1,1})if(hit(ui.field(i,sign)))return {SC::stepField,0,sign,rows[i]};
            if(hit(ui.field(i,0)))return {editableValue(rows[i])?SC::editField:SC::stepField,0,1,rows[i]};
        }
    } else {
        for(std::size_t i=0;i<scoreEventsPerPage&&h.first+i<h.score.events.size();++i)
            if(hit(ui.row(i)))return {SC::selectEvent,static_cast<int>(h.first+i)};
        if(hit(ui.page(-1)))return {SC::prevPage};
        if(hit(ui.page(1)))return {SC::nextPage};
        if(hit(ui.listKey(0)))return {SC::add};
        if(hit(ui.listKey(1)))return {SC::edit};
        if(hit(ui.listKey(2)))return {SC::deleteEvent};
    }
    for(int sign:{-1,1})if(hit(ui.length(sign)))return {SC::duration,0,sign,SF::duration};
    if(hit(ui.length(0)))return {SC::editField,0,0,SF::duration};
    if(hit(ui.markerRail())) {
        int closest=-1;
        float best=8.01f;
        for(std::size_t i=0;i<h.score.events.size();++i) {
            const float distance=std::abs(p.x-ui.tickX(h.score.events[i].tick,h.score.duration));
            if(distance<best||(distance==best&&static_cast<int>(i)==h.selected)) {
                best=distance;closest=static_cast<int>(i);
            }
        }
        if(closest>=0)return {SC::selectEvent,closest};
        return {SC::seek,0,0,SF::time,ui.seek(p,h.score.duration)};
    }
    if(hit(ui.track()))return {SC::seek,0,0,SF::time,ui.seek(p,h.score.duration)};
    return {};
}
bool scoreOccludes(Vector2 mouse) {
    const auto p=logical(mouse);const ScoreInstrument ui;
    return p.y<112||p.y>=ui.timeline.y-6||CheckCollisionPointRec(p,ui.sidebar);
}
void drawScoreIds(const ScorePlayer& player,const View& view) {
    const auto bodies=player.world().bodies();const auto ids=player.ids();
    for(std::size_t i=0;i<std::min(bodies.size(),ids.size());++i) {
        const auto p=view.screen(player.world().relative(bodies[i].position));
        if(!onscreen(p,p,view))continue;
        char id[24];std::snprintf(id,sizeof id,"#%u",ids[i]);
        label(id,p.x+12,p.y-10,14,bodyInk(bodies[i],player.palette()),.35f);
    }
}
void drawScoreHud(const ScoreHud& h) {
    const ScoreInstrument ui;const auto r=ui.sidebar;
    const auto accent=ink(1,h.player.palette()), warning=ink(4,h.player.palette());
    const float w=logicalWidth(),x=margin;
    char text[128]{};
    BeginMode2D(Camera2D{{},{},0,uiScale()});
    // A compact transport above the living engraving, an event folio at its edge.
    line(x,22,x+26,accent);line(x+31,22,x+73,rule);
    drawType(Face::folio,"Orbital score",x,26,38,paper,.4f);
    label("ATELIER  /  TIME & EVENTS",x+2,65,14,dim,.7f);
    instrumentKey(ui.exit(),"Garden [Y]",middle);
    std::snprintf(text,sizeof text,"%zu events  /  %zu bodies",h.score.events.size(),h.player.ids().size());
    label(text,w-margin-124-textWidth(text,15,0.f),44,15,middle,0.f);
    const char* play=h.playing?"Pause [Space]":"Play [Space]";
    control(ui.tool(0),play,accent,h.playing);
    control(ui.tool(1),"Restart [R]");
    std::snprintf(text,sizeof text,"%.2gx",h.rate);control(ui.tool(2),text,accent);
    control(ui.tool(3),"New [N]");
    control(ui.tool(4),"Rose Window",accent);control(ui.tool(5),"Binary",accent);control(ui.tool(6),"Silk Loom",accent);
    control(ui.tool(7),"Archive [O]",accent);control(ui.tool(8),"Print size",accent);

    DrawRectangleRec(r,panel);DrawRectangleLinesEx(r,1,rule);
    if(h.draft) {
        mediumLabel("Event draft",r.x+12,r.y+10,20,paper,0.f);
        label("Click a value to type",r.x+12,r.y+31,14,middle,0.f);
        line(r.x+12,r.y+44,r.x+r.width-12,rule);
        const auto rows=fields(*h.draft);
        for(std::size_t i=0;i<rows.size();++i) {
            const auto field=rows[i];const auto key=ui.field(i,0);
            label(fieldName(field),r.x+12,key.y+5,16,paper,0.f);
            instrumentKey(ui.field(i,-1),"-",middle);
            instrumentKey(ui.field(i,1),"+",middle);
            const bool editing=h.inputField&&*h.inputField==field;
            scoreValue(key,editing?std::string(h.input):fieldValue(*h.draft,field),editing,accent);
            if(!editing&&(field==SF::ink||field==SF::customRgb)) {
                const bool create=h.draft->kind==EventKind::create;
                const auto& style=create?h.draft->initial.style:h.draft->style;
                const unsigned slot=create?h.draft->initial.ink:h.draft->ink;
                const Color color=field==SF::customRgb&&style.customRgb
                    ?rgbColor(*style.customRgb):ink(slot,h.player.palette());
                DrawCircleV({key.x+9,key.y+key.height*.5f},3.8f,color);
            }
        }
        const char* hint=h.draft->kind==EventKind::create?"Click empty canvas to set position.":
            targetsBody(*h.draft)?"Click a moving body to target its ID.":"Apply to add or replace the event.";
        label(hint,r.x+12,r.y+313,14,middle,0.f);
        control(ui.draftKey(true),"Apply",accent,true);
        control(ui.draftKey(false),"Cancel");
    } else {
        mediumLabel("Event schedule",r.x+12,r.y+10,20,paper,0.f);
        label("Ordered by time, then insertion.",r.x+12,r.y+31,14,middle,0.f);
        if(h.score.events.empty()) {
            label("A blank score awaits.",r.x+20,r.y+64,18,paper,0.f);
            label("Add an event or explore a demo.",r.x+20,r.y+92,16,middle,0.f);
            label("New starts from the free garden.",r.x+20,r.y+119,15,middle,0.f);
        }
        for(std::size_t i=0;i<scoreEventsPerPage&&h.first+i<h.score.events.size();++i) {
            const auto index=h.first+i;
            const auto& e=h.score.events[index];const auto row=ui.row(i);
            const auto result=resultAt(h,index);
            const bool selected=static_cast<int>(index)==h.selected;
            if(selected)DrawRectangleRec(row,{27,39,45,245});
            DrawRectangleLinesEx(row,1,selected?accent:rule);
            if(targetsBody(e))std::snprintf(text,sizeof text,"%07.3f s   %s #%u",e.tick*dt,eventName(e.kind),e.body);
            else std::snprintf(text,sizeof text,"%07.3f s   %s",e.tick*dt,eventName(e.kind));
            clippedLabel(text,row.x+8,row.y+3,row.width-16,16,paper);
            clippedLabel(eventResultText(result),row.x+8,row.y+20,row.width-16,14,
                         eventIssue(result)?warning:result==EventResult::applied?accent:dim);
        }
        instrumentKey(ui.page(-1),"<",middle,h.first>0);
        instrumentKey(ui.page(1),">",middle,h.first+scoreEventsPerPage<h.score.events.size());
        std::snprintf(text,sizeof text,"%zu / %zu",h.score.events.empty()?0:h.first/scoreEventsPerPage+1,
            (h.score.events.size()+scoreEventsPerPage-1)/scoreEventsPerPage);
        label(text,r.x+r.width*.5f-textWidth(text,15,0.f)*.5f,r.y+310,15,middle,0.f);
        control(ui.listKey(0),"Add",accent);
        instrumentKey(ui.listKey(1),"Edit",paper,h.selected>=0);
        instrumentKey(ui.listKey(2),"Delete",paper,h.selected>=0);
    }
    const auto t=ui.timeline;
    DrawRectangleRec({0,t.y-7,w,logicalHeight()-t.y+7},Color{8,13,17,245});
    line(t.x,t.y-7,t.x+t.width,rule);
    const char* status=h.player.failed()?"Failed":h.player.finished()?"Finished":h.playing?"Playing":"Paused";
    const auto issues=static_cast<std::size_t>(std::ranges::count_if(h.player.eventResults(),eventIssue));
    std::snprintf(text,sizeof text,"%7.3f s  /  %s  /  %s%s",h.player.tick()*dt,status,
                  h.player.recording()?"Recording":"Ink held",issues?"  /  skipped events":"");
    mediumLabel(text,t.x,t.y+7,16,issues?warning:paper,0.f);
    label("Length",ui.length(-1).x-48,t.y+7,15,middle,0.f);
    instrumentKey(ui.length(-1),"-",middle);instrumentKey(ui.length(1),"+",middle);
    const bool input=h.inputField==SF::duration;
    std::snprintf(text,sizeof text,"%.3f s",h.score.duration*dt);
    scoreValue(ui.length(0),input?std::string(h.input):text,input,accent,15);

    const auto track=ui.track();
    DrawRectangleRec(track,{15,25,31,255});DrawRectangleLinesEx(track,1,rule);
    // An event rail above the scrub track keeps selection and seeking distinct.
    const float markerY=ui.markerRail().y+10;
    line(track.x,markerY,track.x+track.width,rule);
    for(std::size_t i=0;i<h.score.events.size();++i) {
        const auto result=resultAt(h,i);
        const float px=ui.tickX(h.score.events[i].tick,h.score.duration);
        const bool selected=static_cast<int>(i)==h.selected;
        const auto c=eventIssue(result)?warning:result==EventResult::applied?accent:middle;
        DrawRectangleRec({px-(selected?4.f:2.f),markerY-(selected?6.f:4.f),selected?8.f:4.f,selected?12.f:8.f},c);
        if(selected)DrawLineEx({px,markerY+6},{px,track.y+track.height},1,alpha(accent,115));
    }
    const float playhead=ui.tickX(h.player.tick(),h.score.duration);
    DrawRectangleRec({track.x,track.y,std::max(0.f,playhead-track.x),track.height},alpha(accent,25));
    DrawLineEx({playhead,track.y-2},{playhead,track.y+track.height+2},2,accent);
    const int divisions=track.width>=1000?8:4;
    for(int i=0;i<=divisions;++i) {
        const float px=track.x+track.width*i/divisions;
        DrawLineEx({px,track.y+track.height},{px,track.y+track.height+4},1,middle);
        const int precision=h.score.duration<240?3:h.score.duration<2400?2:1;
        std::snprintf(text,sizeof text,"%.*fs",precision,h.score.duration*dt*i/divisions);
        const float tw=textWidth(text,14,0.f);
        label(text,std::clamp(px-tw*.5f,t.x,t.x+t.width-tw),track.y+track.height+6,14,middle,0.f);
    }
    std::string hint=*h.message?h.message:"Select markers, click the lower rail to seek.  New from garden [N].";
    for(std::size_t i=0;i<scoreDemos.size();++i)
        if(CheckCollisionPointRec(logical(GetMousePosition()),ui.tool(4+i)))
            hint=std::string(scoreDemos[i].title)+" / "+scoreDemos[i].description;
    clippedLabel(std::move(hint),t.x,t.y+91,t.width,15,middle);
    EndMode2D();
}
PrintControl printHit(Vector2 mouse) {
    const auto p=logical(mouse);const PrintInstrument ui;
    for(auto c:printControls)if(CheckCollisionPointRec(p,ui.key(c)))return c;
    return PrintControl::none;
}
void drawPrintHud(const PrintHud& h) {
    const PrintInstrument ui;const auto r=ui.panel;const auto accent=ink(1,h.palette);
    BeginMode2D(Camera2D{{},{},0,uiScale()});
    DrawRectangleRec({0,0,logicalWidth(),logicalHeight()},{2,4,7,188});
    DrawRectangleRec(r,panel);DrawRectangleLinesEx(r,1,rule);
    label("ATELIER  /  PRINT",r.x+18,r.y+12,14,middle,.35f);
    mediumLabel("Export artwork",r.x+18,r.y+32,28,paper,0.f);
    label("Width (px)",r.x+18,r.y+76,15,middle,0.f);
    label("Height (px)",r.x+270,r.y+76,15,middle,0.f);
    scoreValue(ui.key(PrintControl::width),h.focus==1?std::string(h.input):std::to_string(h.width),h.focus==1,accent,18);
    scoreValue(ui.key(PrintControl::height),h.focus==2?std::string(h.input):std::to_string(h.height),h.focus==2,accent,18);
    control(ui.key(PrintControl::current),"Current window");
    control(ui.key(PrintControl::hd),"1920 x 1080");
    control(ui.key(PrintControl::uhd),"3840 x 2160");
    control(ui.key(PrintControl::toggleHeads),h.heads?"Body heads: visible":"Body heads: hidden",accent,h.heads);
    label("Clean PNG. No interface.",r.x+246,r.y+187,16,paper,0.f);
    clippedLabel(*h.message?h.message:"Click fields to set a custom size.",r.x+18,r.y+219,r.width-36,15,middle);
    control(ui.key(PrintControl::save),"Save PNG",accent,true);
    control(ui.key(PrintControl::cancel),"Cancel [Esc]");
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
    drawType(Face::folio,"Gravity Garden",x,26,40,paper,.4f);
    label("CONSTELLATIONS",x+2,70,14,dim,.7f);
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
        mediumLabel("CONSTELLATION GUIDE",left+17,top+14,17,paper,.5f);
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
            label(key,left+14,y,14,accent,0.f);label(value,left+166,y,14,paper,0.f);y+=22;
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
        if(!onscreen(p,p,view)) continue;
        const float r=static_cast<float>(std::clamp(gate.radius*scale,3.,500.));
        const auto a=i<collected?70:i==collected?180:100;
        DrawRing(p,std::max(0.f,r-0.8f),r,0,360,48,alpha(col,a));
        char number[16];std::snprintf(number,sizeof(number),"%02zu",i+1);
        label(number,p.x+r+4,p.y-8,14,alpha(col,a));
    }
    if(!ready)return;
    for(int body:c.editable)if(body>=0&&static_cast<std::size_t>(body)<world.bodies().size()) {
        const auto& b=world.bodies()[body];const auto p=view.screen(world.relative(b.position));
        if(!onscreen(p,p,view))continue;
        DrawRing(p,10,11,0,360,48,alpha(col,150));
        label("LAUNCH",p.x+14,p.y-9,14,alpha(col,214),.35f);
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
    mediumLabel("Constellations",r.x+19,r.y+17,28,paper,0.f);
    label("SIX STUDIES  /  A COLLECTION OF ORBITAL PROBLEMS",r.x+21,r.y+52,14,dim,.35f);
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
        label(c.goal,b.x+43,b.y+27,14,middle,0.f);
        if(completed[i])label("SOLVED",b.x+b.width-70,b.y+14,14,col,.35f);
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
    mediumLabel("Garden archive",r.x+19,r.y+17,28,paper,0.f);
    label("NAMED PLATES  /  LOCAL DRAWINGS",r.x+21,r.y+52,14,dim,.35f);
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
