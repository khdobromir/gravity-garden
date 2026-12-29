#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "canvas.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

namespace {
using namespace gg;
enum class Gesture { none, plant, velocity, move };
using Snapshot=std::vector<Body>;

class App {
    World scene=specimen(0);
    View camera;
    Clock clock;
    int study=0, originalStudy=0, selected=-1, rate=2;
    static constexpr std::array<double,5> speeds{0.25,0.5,1,2,4};
    double plantMass=1;
    unsigned nextInk=1;
    bool paused=false, hud=true, help=false, remaximize=false;
    Gesture drag=Gesture::none;
    Vec start{};
    Vector2 startPx{};
    std::optional<Snapshot> baseline, undo;
    std::string notice;
    double noticeUntil=0;

    Snapshot snapshot() const { return {scene.bodies().begin(),scene.bodies().end()}; }
    void restore(const Snapshot& snapshot) {
        scene.clear();
        for(auto b:snapshot) scene.add(b);
        selected=-1; drag=Gesture::none; clock.reset();
    }
    void edited(Snapshot before) {
        undo=std::move(before); baseline=snapshot(); study=-1;
    }
    void say(const char* line) { notice=line;noticeUntil=GetTime()+2.3; }
    void preset(int i) {
        scene=specimen(i); study=originalStudy=i; selected=-1; baseline.reset();undo.reset();
        camera={}; drag=Gesture::none; clock.reset();paused=false; nextInk=1;
        say("Study loaded");
    }
    void fit() {
        paused=true; clock.reset();
        camera={};
        if(scene.bodies().empty()) return;
        Vec lo=scene.bodies().front().position, hi=lo;
        for(const auto& b:scene.bodies()) {
            lo.x=std::min(lo.x,b.position.x);lo.y=std::min(lo.y,b.position.y);
            hi.x=std::max(hi.x,b.position.x);hi.y=std::max(hi.y,b.position.y);
        }
        const Vec middle=lo*0.5+hi*0.5, span=hi-lo;
        const double z=std::min({1.6,90.0/std::max(1.0,span.x),58.0/std::max(1.0,span.y)});
        if(z<0.015 || !std::isfinite(z)) {
            const auto bodies=scene.bodies();
            const auto& focus=selected>=0?bodies[selected]:*std::ranges::max_element(bodies,{},&Body::mass);
            camera.center=focus.position;
            say("System dispersed . centered on one body");
        } else {
            camera.center=middle;camera.zoom=z;
            say("Current bodies fitted");
        }
    }
    int hit(Vector2 mouse) const {
        int result=-1; float best=15*15;
        for(std::size_t i=0;i<scene.bodies().size();++i) {
            const auto p=camera.screen(scene.bodies()[i].position);
            const float dx=p.x-mouse.x,dy=p.y-mouse.y,r2=dx*dx+dy*dy;
            if(r2<best) {best=r2;result=static_cast<int>(i);}
        }
        return result;
    }
    void changeMass() {
        int direction=static_cast<int>(IsKeyPressed(KEY_RIGHT_BRACKET))-static_cast<int>(IsKeyPressed(KEY_LEFT_BRACKET));
        bool cycle=IsKeyPressed(KEY_M);
        if(!direction && !cycle) return;
        double m=selected<0?plantMass:scene.bodies()[selected].mass;
        if(cycle) {
            constexpr std::array<double,4> stops{0.08,1.0,12.0,160.0};
            const auto it=std::ranges::upper_bound(stops,m+1e-8);
            m=it==stops.end()?stops.front():*it;
        } else m=std::clamp(m*std::pow(1.5,direction),minMass,maxMass);
        if(selected<0) plantMass=m;
        else {
            auto before=snapshot(); auto b=scene.bodies()[selected]; b.mass=m;
            if(scene.edit(selected,b)) edited(std::move(before));
        }
    }
    static Vec launchVelocity(Vec d) {
        const double magnitude=std::hypot(d.x,d.y);
        return d*(magnitude>0?std::min(0.65,60.0/magnitude):0);
    }
    bool overOverlay(Vector2 mouse) const {
        return hud && help && CheckCollisionPointRec(mouse,{static_cast<float>(GetScreenWidth()-370),90,346,338});
    }
public:
    bool frame() {
        const Vector2 mouse=GetMousePosition();
        const int h=GetScreenHeight();
        if(IsKeyPressed(KEY_Q)) return false;
        if(IsKeyPressed(KEY_F11)) {
            drag=Gesture::none;
            if(IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE)) {
                ToggleBorderlessWindowed();
                if(remaximize) MaximizeWindow();
            } else {
                remaximize=IsWindowMaximized();
                if(remaximize) RestoreWindow();
                ToggleBorderlessWindowed();
            }
        }
        if(IsWindowResized()) drag=Gesture::none;
        if(IsKeyPressed(KEY_TAB)) {hud=!hud; help=false;}
        if(IsKeyPressed(KEY_H)) {hud=true; help=!help;}
        if(IsKeyPressed(KEY_ESCAPE)) {
            if(drag!=Gesture::none) drag=Gesture::none;
            else if(help) help=false;
            else selected=-1;
        }
        if(!IsWindowFocused() && drag!=Gesture::none) drag=Gesture::none;
        auto button=(hud && !overOverlay(mouse))?hudHit(mouse):Action::none;
        const bool click=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        if(drag==Gesture::none) {
            if(IsKeyPressed(KEY_SPACE) || (click&&button==Action::pause)) paused=!paused;
            if(click&&button==Action::speed) rate=(rate+1)%5;
            if(click&&button==Action::help) help=!help;
            if(IsKeyPressed(KEY_EQUAL)||IsKeyPressed(KEY_KP_ADD)) rate=std::min(4,rate+1);
            if(IsKeyPressed(KEY_MINUS)||IsKeyPressed(KEY_KP_SUBTRACT)) rate=std::max(0,rate-1);
            for(int i=0;i<3;++i) if(IsKeyPressed(KEY_ONE+i)) preset(i);
            if(IsKeyPressed(KEY_N)) {
                auto before=snapshot(); scene.clear(); selected=-1;
                edited(std::move(before)); camera={}; clock.reset(); paused=true;
                say("Empty canvas . drag to plant");
            }
            if(IsKeyPressed(KEY_R) || (click&&button==Action::restore)) {
                if((click&&button==Action::restore)||IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT)) {
                    preset(originalStudy); say("Original study restored");
                } else if(baseline) {restore(*baseline); fit(); paused=true;say("Back to last edit");}
                else if(study>=0) preset(study);
            }
            if(IsKeyPressed(KEY_U)&&undo) {
                restore(*undo); baseline=*undo; undo.reset(); fit(); say("Last edit undone");
            }
            if(IsKeyPressed(KEY_F)||(click&&button==Action::fit)) fit();
            if(IsKeyPressed(KEY_T)||(click&&button==Action::star)) {
                selected=-1;plantMass=160;say("Star brush . drag empty space");
            }
            if(IsKeyPressed(KEY_P)||(click&&button==Action::planet)) {
                selected=-1;plantMass=1;say("Planet brush . drag empty space");
            }
            if(selected>=0 && (IsKeyPressed(KEY_DELETE)||IsKeyPressed(KEY_BACKSPACE))) {
                auto before=snapshot(); scene.remove(selected); selected=-1;
                edited(std::move(before)); say("Body removed");
            }
            changeMass();
            if(!overOverlay(mouse)) {
                if(auto wheel=GetMouseWheelMove(); wheel!=0) camera.zoomAt(mouse,wheel);
                if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
                    const auto d=GetMouseDelta();camera.center=camera.center+Vec{-d.x,d.y}*(1/camera.scale());
                }
            }
            if(click && button==Action::none && !overOverlay(mouse) && (!hud || mouse.y<h-64)) {
                selected=hit(mouse); start=camera.world(mouse);startPx=mouse;
                if(selected>=0) {
                    if(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT)) drag=Gesture::move;
                    else if(IsKeyDown(KEY_V)||IsKeyDown(KEY_LEFT_ALT)||IsKeyDown(KEY_RIGHT_ALT)) drag=Gesture::velocity;
                    else say("Selected . V-drag to launch");
                } else if(scene.bodies().size()<maxBodies) drag=Gesture::plant;
                else say("Plate full . remove a body");
                clock.reset();
            }
        }
        if(IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && drag!=Gesture::none) {
            const auto end=camera.world(mouse); auto before=snapshot();
            const Vec v=launchVelocity(end-start);
            const bool moved=std::hypot(mouse.x-startPx.x,mouse.y-startPx.y)>3;
            if(drag==Gesture::plant) {
                if(scene.add({start,moved?v:Vec{},plantMass,plantMass>=40?0u:nextInk})) {
                    nextInk=nextInk%5+1; edited(std::move(before));say("Body planted");
                }
            } else if((moved || drag==Gesture::velocity) && selected>=0) {
                auto b=scene.bodies()[selected];
                if(drag==Gesture::move) b.position=b.position+(end-start); else b.velocity=moved?v:Vec{};
                if(scene.edit(selected,b)) {edited(std::move(before));say("Arrangement updated");}
            }
            drag=Gesture::none;
        }
        if(!paused && drag==Gesture::none) {
            const int steps=clock.consume(GetFrameTime(),speeds[rate]);
            for(int i=0;i<steps;++i) if(!scene.step()) {
                paused=true;say("Numerical limit . restart or undo");break;
            }
        }
        SetMouseCursor(button!=Action::none?MOUSE_CURSOR_POINTING_HAND:MOUSE_CURSOR_DEFAULT);
        BeginDrawing();
        ClearBackground({6,9,13,255});
        drawGarden(scene,camera,hud?selected:-1);
        if(drag!=Gesture::none) {
            auto color=ink(selected<0?(plantMass>=40?0u:nextInk):scene.bodies()[selected].ink);
            DrawRing(startPx,4,5,0,360,32,color);
            arrow(startPx,mouse,color);
            if(hud) {
                char cue[64];auto v=launchVelocity(camera.world(mouse)-start);
                if(drag==Gesture::move) std::snprintf(cue,sizeof(cue),"MOVE");
                else std::snprintf(cue,sizeof(cue),"v  %.2f",std::hypot(v.x,v.y));
                label(cue,mouse.x+12,mouse.y-18,14,color);
            }
        }
        if(hud) {
            bool visible=false;
            for(const auto& b:scene.bodies()) {
                auto p=camera.screen(b.position);
                visible=visible||(p.x>=0&&p.x<=GetScreenWidth()&&p.y>=0&&p.y<=GetScreenHeight());
            }
            if(!help&&drag==Gesture::none&&!scene.bodies().empty()&&!visible) {
                constexpr const char* text="Outside the plate . F to fit and pause";
                label(text,(GetScreenWidth()-textWidth(text,17))/2.f,GetScreenHeight()/2.f,17,ink(1));
            }
            drawHud({study>=0?titles[study]:"Custom",study,selected,static_cast<int>(scene.bodies().size()),
                selected<0?(plantMass>=40?0u:nextInk):scene.bodies()[selected].ink,
                selected<0?plantMass:scene.bodies()[selected].mass,speeds[rate],paused,help,
                GetTime()<noticeUntil?notice.c_str():""});
        }
        EndDrawing();
        return true;
    }
};
}
int main(int argc, char** argv) {
    const bool renderCheck=argc==3 && std::string_view(argv[1])=="--render-check";
    if(argc!=1 && !renderCheck) {
        std::fprintf(stderr,"Usage: gravity-garden [--render-check IMAGE.png]\n");
        return 2;
    }
    if(renderCheck) glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_NULL);
    // raylib 5.5 can attempt renderer setup after GLFW display detection fails.
    // Probe the same desktop backend first so a missing display exits cleanly.
    if(!glfwInit()) {
        const char* reason=nullptr; glfwGetError(&reason);
        std::fprintf(stderr,"Could not open graphics backend: %s\n",reason?reason:"unknown error");
        return 1;
    }
    if(renderCheck) {
        glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
        GLFWwindow* probe=glfwCreateWindow(16,16,"offscreen check",nullptr,nullptr);
        if(!probe) {
            std::fprintf(stderr,"Offscreen rendering requires OSMesa.\n");
            glfwTerminate(); return 1;
        }
        glfwDestroyWindow(probe);
    }
    int width=1280,height=800;
    if(!renderCheck) {
        if(auto monitor=glfwGetPrimaryMonitor()) {
            int x{},y{},w{},h{};
            glfwGetMonitorWorkarea(monitor,&x,&y,&w,&h);
            if(w>0 && h>0) {width=std::max(650,w-80);height=std::max(480,h-90);}
        }
    }
    // X11 coordinates are framebuffer pixels. Do not double-scale them with
    // raylib's GLFW high-DPI screen matrix; on macOS request a Retina drawable.
    unsigned flags=FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT;
#ifdef __APPLE__
    flags|=FLAG_WINDOW_HIGHDPI;
#endif
    SetConfigFlags(flags);
    InitWindow(width,height,"Gravity Garden");
    if(!IsWindowReady()) return 1;
    if(!renderCheck) {SetWindowMinSize(650,480); MaximizeWindow();}
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    loadType();
    App app;
    bool success=true;
    if(renderCheck) {
        for(int i=0;i<3;++i) app.frame();
        Image frame=LoadImageFromScreen();
        success=frame.data && frame.width==GetRenderWidth() && frame.height==GetRenderHeight()
                && ExportImage(frame,argv[2]);
        UnloadImage(frame);
    } else while(!WindowShouldClose() && app.frame()) {}
    unloadType();
    CloseWindow();
    return success?0:1;
}
