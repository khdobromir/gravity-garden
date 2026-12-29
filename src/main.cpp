#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "canvas.hpp"
#include "archive.hpp"
#include "export.hpp"
#include "sound.hpp"
#include "studio.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <variant>

namespace {
using namespace gg;
enum class Gesture { none, plant, velocity, move };
using Snapshot=std::vector<Body>;
// Undoing an ink change must not rewind the orbit, erase its trace, or leave
// a moving reference frame. Only physical edits use the original body snapshot.
struct InkUndo {
    std::size_t body;
    unsigned ink;
    BodyStyle style;
    std::optional<Snapshot> previousCheckpoint;
    int previousStudy;
};
// Layer order/visibility/opacity undo never touches motion. A freeze or
// destructive frame switch also retains one bounded exact live checkpoint.
struct LayerUndo {
    FrozenLayers layers;
    std::optional<World> world;
    View camera;
    int selected=-1;
};
using Undo=std::variant<Snapshot,InkUndo,LayerUndo>;

std::optional<unsigned> parseHex(std::string_view text) {
    if(text.starts_with('#'))text.remove_prefix(1);
    if(text.size()!=6)return std::nullopt;
    unsigned value{};
    const auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),value,16);
    return error==std::errc{}&&end==text.data()+text.size()?std::optional{value}:std::nullopt;
}

class App {
    World scene=specimen(0);
    View camera;
    Clock clock;
    int study=0, originalStudy=0, selected=-1, rate=2, palette=0;
    static constexpr std::array<double,5> speeds{0.25,0.5,1,2,4};
    double plantMass=1;
    unsigned nextInk=1;
    bool paused=false, hud=true, help=false;
    struct WindowBounds { int x{},y{},width{},height{}; bool maximized{}; };
    std::optional<WindowBounds> windowed;
    Gesture drag=Gesture::none;
    Vec start{};
    Vector2 startPx{};
    std::optional<Snapshot> baseline;
    std::optional<Undo> undo;
    FrozenLayers layers;
    bool layersOpen=false;
    std::optional<Reference> pendingFrame;
    bool inkView=false; // Transient presentation mode; never mutates the saved composition.
    std::optional<std::string> hexDraft;
    std::string notice;
    double noticeUntil=0;
    struct FreeGarden {
        World world;
        View camera;
        int study, originalStudy, selected, rate, palette;
        double plantMass;
        unsigned nextInk;
        bool paused;
        std::optional<Snapshot> baseline;
        std::optional<Undo> undo;
        FrozenLayers layers;
        bool layersOpen;
    };
    std::optional<FreeGarden> freeGarden;
    std::optional<ChallengeTracker> challengeTracker;
    int challengeIndex=-1, catalogFocus=0;
    bool catalog=false;
    std::array<bool,challenges.size()> completed{};
    Soundscape sound;
    std::optional<ScoreStudio> studio;
    bool scoreOpen=false;
    PrintOptions print;
    bool archiveOpen=false,exportPending=false;
    const std::filesystem::path archiveRoot=archiveDirectory();
    std::vector<std::string> archiveNames;
    std::string archiveName,archiveMessage;
    int archiveSelected=-1,archiveFirst=0;
    std::vector<Vec> preview;
    std::optional<Vec> previewVelocity;
    double previewAt=0;

    // View is expressed in the current drawing reference. Convert the pointer
    // back to the inertial coordinate system used by the integrator.
    Vec world(Vector2 p) const { return camera.world(p)+scene.origin(); }
    void cancelDrag() {
        drag=Gesture::none; preview.clear();previewVelocity.reset();
    }
    unsigned plantingInk() const { return plantMass>=40?0u:nextInk; }

    bool inChallenge() const { return challengeIndex>=0; }
    bool ready() const { return inChallenge()&&challengeTracker->status()==ChallengeStatus::ready; }
    bool running() const { return inChallenge()&&challengeTracker->status()==ChallengeStatus::running; }
    bool solved() const { return inChallenge()&&challengeTracker->status()==ChallengeStatus::success; }
    bool editable(int i) const {
        return i>=0&&ready()&&std::ranges::find(challenges[challengeIndex].editable,i)!=challenges[challengeIndex].editable.end();
    }
    void beginChallenge(int i) {
        if(i<0||i>=static_cast<int>(challenges.size())) return;
        if(!inChallenge()) {
            freeGarden.emplace(FreeGarden{std::move(scene),camera,study,originalStudy,selected,rate,palette,
                plantMass,nextInk,paused,std::move(baseline),std::move(undo),std::move(layers),layersOpen});
        }
        const bool longer=inChallenge()?scene.longExposure():freeGarden->world.longExposure();
        scene=challengeWorld(static_cast<std::size_t>(i));scene.setExposure(longer);
        challengeIndex=catalogFocus=i;challengeTracker.emplace(static_cast<std::size_t>(i));
        paused=true;selected=-1;rate=2;camera={};catalog=false;help=false;hud=true;
        layers.clear();layersOpen=false;pendingFrame.reset();
        baseline.reset();undo.reset();cancelDrag();clock.reset();
        notice.clear();noticeUntil=0;
    }
    void leaveChallenge() {
        if(!freeGarden) {catalog=false;return;}
        auto stored=std::move(*freeGarden);freeGarden.reset();
        scene=std::move(stored.world);camera=stored.camera;
        study=stored.study;originalStudy=stored.originalStudy;selected=stored.selected;rate=stored.rate;palette=stored.palette;
        plantMass=stored.plantMass;nextInk=stored.nextInk;paused=stored.paused;
        baseline=std::move(stored.baseline);undo=std::move(stored.undo);
        layers=std::move(stored.layers);layersOpen=stored.layersOpen;
        challengeIndex=-1;challengeTracker.reset();catalog=false;help=false;
        cancelDrag();clock.reset();say("Free garden restored");
    }
    void showCatalog() {
        catalog=!catalog;help=false;hud=true;cancelDrag();clock.reset();
        if(inChallenge())catalogFocus=challengeIndex;
    }
    void catalogInput(Vector2 mouse,bool click) {
        if(IsKeyPressed(KEY_UP))catalogFocus=(catalogFocus+static_cast<int>(challenges.size())-1)%static_cast<int>(challenges.size());
        if(IsKeyPressed(KEY_DOWN))catalogFocus=(catalogFocus+1)%static_cast<int>(challenges.size());
        for(int i=0;i<static_cast<int>(challenges.size());++i) if(IsKeyPressed(KEY_ONE+i)){beginChallenge(i);return;}
        if(IsKeyPressed(KEY_ENTER)){beginChallenge(catalogFocus);return;}
        if(click) {
            const int hit=catalogHit(mouse,inChallenge());
            if(hit>=0)beginChallenge(hit);
            else if(hit==-2)catalog=false;
            else if(hit==-3)leaveChallenge();
        }
    }
    void challengeInput(Action button,bool click) {
        const auto status=challengeTracker->status();
        if(IsKeyPressed(KEY_R)||(click&&button==Action::retry)) {
            beginChallenge(challengeIndex);return;
        }
        if(IsKeyPressed(KEY_SPACE)||(click&&button==Action::pause)) {
            if(ready()) {
                challengeTracker->start(scene);paused=!running();selected=-1;scene.clearTraces();clock.reset();
                say(running()?"Plate in motion . velocities locked":"Invalid initial arrangement . Retry");
            } else if(running()) paused=!paused;
            else if(status==ChallengeStatus::failure) beginChallenge(challengeIndex);
        }
        if((IsKeyPressed(KEY_ENTER)||(click&&button==Action::advance))&&solved()) {
            if(challengeIndex+1<static_cast<int>(challenges.size()))beginChallenge(challengeIndex+1);
            else showCatalog();
            return;
        }
        if(click&&(button==Action::help||(button==Action::advance&&!solved())))help=!help;
        if(IsKeyPressed(KEY_F)||(click&&button==Action::fit)) fit();
        if(IsKeyPressed(KEY_K)||(click&&button==Action::palette)) {
            palette=(palette+1)%static_cast<int>(paletteNames.size());say(paletteNames[palette]);
        }
        if(IsKeyPressed(KEY_L)||(click&&button==Action::exposure)) {
            scene.setExposure(!scene.longExposure());
            say(scene.longExposure()?"Long exposure . up to 192 seconds":"Fading ink . up to 32 seconds");
        }
        if(click&&button==Action::speed)rate=(rate+1)%5;
        if(IsKeyPressed(KEY_EQUAL)||IsKeyPressed(KEY_KP_ADD))rate=std::min(4,rate+1);
        if(IsKeyPressed(KEY_MINUS)||IsKeyPressed(KEY_KP_SUBTRACT))rate=std::max(0,rate-1);
        if(IsKeyPressed(KEY_N)||IsKeyPressed(KEY_U)||IsKeyPressed(KEY_T)||IsKeyPressed(KEY_P)||
           IsKeyPressed(KEY_B)||IsKeyPressed(KEY_G)||IsKeyPressed(KEY_M)||
           IsKeyPressed(KEY_LEFT_BRACKET)||IsKeyPressed(KEY_RIGHT_BRACKET)||
           IsKeyPressed(KEY_DELETE)||IsKeyPressed(KEY_BACKSPACE))
            say("Only marked launch velocities may be changed");
    }
    void freeInput(Action button,bool click) {
        if(IsKeyPressed(KEY_SPACE) || (click&&button==Action::pause)) paused=!paused;
        if(click&&button==Action::speed) rate=(rate+1)%5;
        if(click&&button==Action::help) help=!help;
        if(IsKeyPressed(KEY_EQUAL)||IsKeyPressed(KEY_KP_ADD)) rate=std::min(4,rate+1);
        if(IsKeyPressed(KEY_MINUS)||IsKeyPressed(KEY_KP_SUBTRACT)) rate=std::max(0,rate-1);
        for(int i=0;i<static_cast<int>(titles.size());++i) if(IsKeyPressed(KEY_ONE+i)) preset(i);
        if(click&&button==Action::next) preset((originalStudy+1)%static_cast<int>(titles.size()));
        if(IsKeyPressed(KEY_K)||(click&&button==Action::palette)) {
            palette=(palette+1)%static_cast<int>(paletteNames.size());say(paletteNames[palette]);
        }
        if(IsKeyPressed(KEY_Z)||(click&&button==Action::layers)) {layersOpen=!layersOpen;hud=true;help=false;}
        if(IsKeyPressed(KEY_B)||(click&&button==Action::frame)) {cycleReference();return;}
        if(IsKeyPressed(KEY_G)) {chooseReference(Reference::following);return;}
        if(IsKeyPressed(KEY_L)||(click&&button==Action::exposure)) {
            scene.setExposure(!scene.longExposure());
            say(scene.longExposure()?"Long exposure . up to 192 seconds":"Fading ink . up to 32 seconds");
        }
        if(IsKeyPressed(KEY_C)||(click&&button==Action::erase)) {
            if(hasActiveHistory())rememberLayers(true);
            scene.clearTraces();say("Active ink cleared . frozen layers kept");
        }
        if(IsKeyPressed(KEY_N)) {
            auto before=snapshot(); scene.clear(); selected=-1;
            edited(std::move(before)); if(layers.empty())camera={}; clock.reset(); paused=true;
            say(layers.empty()?"Empty canvas . drag to plant":"Active plate empty . frozen ink kept");
        }
        if(IsKeyPressed(KEY_R) || (click&&button==Action::restore)) {
            if((click&&button==Action::restore)||IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT)) {
                preset(originalStudy); say("Original study restored");
            } else if(baseline) {restore(*baseline); fit(); paused=true;say("Back to last edit");}
            else if(study>=0) preset(study);
        }
        if(IsKeyPressed(KEY_U)&&undo) undoLast();
        if(IsKeyPressed(KEY_I)) {
            if(scene.bodies().empty())say("Plant a body first");
            else { selected=(selected+1)%static_cast<int>(scene.bodies().size());hud=true;help=false;layersOpen=false; }
        }
        if(IsKeyPressed(KEY_F)||(click&&button==Action::fit)) fit();
        if(IsKeyPressed(KEY_T)||(click&&button==Action::star)) {
            selected=-1;plantMass=160;say("Star brush . drag empty space");
        }
        if(IsKeyPressed(KEY_P)||(click&&button==Action::planet)) {
            selected=-1;plantMass=1;say("Planet brush . drag empty space");
        }
        if(selected>=0 && (IsKeyPressed(KEY_DELETE)||IsKeyPressed(KEY_BACKSPACE))) {
            auto before=snapshot(); const auto old=scene.origin();
            scene.remove(selected); selected=-1;
            camera.center=camera.center+old-scene.origin();
            edited(std::move(before)); say("Body removed");
        }
        changeMass();
    }
    static std::string pathText(const std::filesystem::path& path) {
        const auto utf8=path.u8string();
        return {reinterpret_cast<const char*>(utf8.data()),utf8.size()};
    }
    void toggleSound() {
        const bool was=sound.enabled();
        const bool enabled=sound.toggle();
        const char* text=enabled?"Quiet sounds enabled":was?"Sound disabled":"Audio unavailable . staying silent";
        if(archiveOpen)archiveMessage=text;else say(text);
        if(enabled)sound.tap();
    }
    void refreshArchive() {
        auto list=listGardens(archiveRoot);
        if(!list) {
            archiveNames.clear();archiveSelected=-1;archiveFirst=0;archiveMessage=list.error();return;
        }
        archiveNames=std::move(*list);
        archiveSelected=archiveNames.empty()?-1:std::clamp(archiveSelected,0,static_cast<int>(archiveNames.size())-1);
        archiveFirst=std::clamp(archiveFirst,0,std::max(0,static_cast<int>(archiveNames.size())-5));
    }
    void openArchive() {
        if(inChallenge()) {say("Return to the free garden to save named plates");return;}
        archiveOpen=true;help=false;hud=true;cancelDrag();clock.reset();
        archiveName.clear();archiveMessage.clear();archiveFirst=0;archiveSelected=-1;
        refreshArchive();
    }
    void saveArchive() {
        GardenRecord record{scene,baseline,camera.center,camera.zoom,study,originalStudy,selected,rate,palette,
                            plantMass,nextInk,paused,layers};
        auto saved=saveGarden(archiveRoot,archiveName,record);
        if(!saved) {archiveMessage=saved.error();std::fprintf(stderr,"Save failed: %s\n",archiveMessage.c_str());return;}
        archiveMessage="Saved: "+archiveName;refreshArchive();
        const auto it=std::ranges::find(archiveNames,archiveName);
        if(it!=archiveNames.end()) {
            archiveSelected=static_cast<int>(it-archiveNames.begin());
            archiveFirst=std::clamp(archiveSelected-2,0,std::max(0,static_cast<int>(archiveNames.size())-5));
        }
        std::printf("Saved garden: %s\n",pathText(*saved).c_str());sound.tap();
    }
    void loadArchive() {
        if(archiveSelected<0||archiveSelected>=static_cast<int>(archiveNames.size())) {
            archiveMessage="Select a saved garden first";return;
        }
        auto loaded=loadGarden(archiveRoot,archiveNames[archiveSelected]);
        if(!loaded) {archiveMessage=loaded.error();std::fprintf(stderr,"Load failed: %s\n",archiveMessage.c_str());return;}
        const auto& r=*loaded;
        if(r.score) {
            ScoreStudio next(scene,camera,palette);
            if(!next.load(r)){archiveMessage="Could not replay the saved score";return;}
            studio.emplace(std::move(next));scoreOpen=true;archiveOpen=false;help=false;
            cancelDrag();clock.reset();return;
        }
        scene=std::move(loaded->world);baseline=std::move(loaded->baseline);
        layers=std::move(loaded->layers);pendingFrame.reset();
        camera={r.center,r.zoom};study=r.study;originalStudy=r.originalStudy;selected=r.selected;
        rate=r.rate;palette=r.palette;plantMass=r.plantMass;nextInk=r.nextInk;paused=r.paused;
        undo.reset();archiveOpen=false;help=false;cancelDrag();clock.reset();
        say(("Loaded: "+archiveNames[archiveSelected]).c_str());sound.tap();
    }
    void archiveInput(Vector2 mouse,bool click) {
        while(int code=GetCharPressed()) {
            if(archiveName.size()>=40)continue;
            if((code>='A'&&code<='Z')||(code>='a'&&code<='z')||(code>='0'&&code<='9')||
               code==' '||code=='_'||code=='-') archiveName.push_back(static_cast<char>(code));
        }
        if(IsKeyPressed(KEY_BACKSPACE)&&!archiveName.empty())archiveName.pop_back();
        auto action=click?archiveHit(mouse):ArchiveAction::none;
        if(action==ArchiveAction::none&&IsKeyPressed(KEY_ENTER)&&!archiveName.empty())action=ArchiveAction::save;
        if(action==ArchiveAction::save) saveArchive();
        else if(action==ArchiveAction::load)loadArchive();
        else if(action==ArchiveAction::exportImage)exportPending=true;
        else if(action==ArchiveAction::sound)toggleSound();
        else if(action==ArchiveAction::close) {archiveOpen=false;clock.reset();}
        else if(action==ArchiveAction::previousPage)archiveFirst-=5;
        else if(action==ArchiveAction::nextPage)archiveFirst+=5;
        if(GetMouseWheelMove()>0) --archiveFirst;
        if(GetMouseWheelMove()<0) ++archiveFirst;
        archiveFirst=std::clamp(archiveFirst,0,std::max(0,static_cast<int>(archiveNames.size())-5));
        if(click&&action==ArchiveAction::none) {
            const int row=archiveRowHit(mouse);
            if(row>=0&&archiveFirst+row<static_cast<int>(archiveNames.size()))archiveSelected=archiveFirst+row;
        }
    }
    void openScore() {
        if(inChallenge()){say("Return to the free garden to edit a score");return;}
        if(!studio)studio.emplace(scene,camera,palette);
        else studio->setSource(scene,camera,palette);
        studio->resume();scoreOpen=true;help=false;cancelDrag();clock.reset();
    }
    void customPrint(PrintRequest request) {
        if(archiveRoot.empty()){say("No print directory");return;}
        auto result=exportPrint(archiveRoot/"exports",scene,layers,nullptr,true,camera,palette,request);
        const auto message=result?"PNG saved: "+result->filename().string():result.error();
        if(result)std::printf("Exported PNG: %s\n",pathText(*result).c_str());
        if(archiveOpen)archiveMessage=message;else say(message.c_str());
    }
    void exportCanvas() {
        exportPending=false;
        if(archiveRoot.empty()) {if(archiveOpen)archiveMessage="No export directory";else say("No export directory");return;}
        auto result=exportDrawing(archiveRoot/"exports");
        const auto message=result?"PNG saved: "+result->filename().string():result.error();
        if(result) {
            std::printf("Exported PNG: %s\n",pathText(*result).c_str());sound.tap();
        } else std::fprintf(stderr,"PNG export failed: %s\n",message.c_str());
        if(archiveOpen)archiveMessage=message;else say(message.c_str());
    }
    Snapshot snapshot() const { return {scene.bodies().begin(),scene.bodies().end()}; }
    void restore(const Snapshot& snapshot) {
        scene.clear();
        for(auto b:snapshot) scene.add(b);
        selected=-1; cancelDrag(); clock.reset();
    }
    void edited(Snapshot before) {
        undo=std::move(before); baseline=snapshot(); study=-1;
    }
    void say(const char* line) { notice=line;noticeUntil=GetTime()+2.3; }
    void preset(int i) {
        const bool longer=scene.longExposure();
        scene=specimen(i); scene.setExposure(longer);
        study=originalStudy=i; selected=-1; baseline.reset();undo.reset();
        if(layers.empty())camera={};
        cancelDrag(); clock.reset();paused=false; nextInk=1;
        say(layers.empty()?"Study loaded":"Study loaded . frozen ink kept");
    }
    void fit() {
        paused=true; clock.reset(); camera={};
        std::optional<Vec> lo,hi;
        auto include=[&](Vec p) {
            if(!lo) {lo=hi=p;return;}
            lo->x=std::min(lo->x,p.x);lo->y=std::min(lo->y,p.y);
            hi->x=std::max(hi->x,p.x);hi->y=std::max(hi->y,p.y);
        };
        for(const auto& b:scene.bodies())include(scene.relative(b.position));
        if(inChallenge())for(auto g:challenges[challengeIndex].gates) {
            include(g.center-Vec{g.radius,g.radius});include(g.center+Vec{g.radius,g.radius});
        }
        for(const auto& layer:layers)if(layer.visible&&layer.opacity>0)
            for(const auto& trace:layer.traces)for(auto p:trace.samples)include(p);
        if(!lo)return;
        const Vec middle=*lo*0.5+*hi*0.5, span=*hi-*lo;
        const double z=std::min({1.6,90.0/std::max(1.0,span.x),58.0/std::max(1.0,span.y)});
        if(z<0.015 || !std::isfinite(z)) {
            const auto bodies=scene.bodies();
            if(!bodies.empty()) {
                const auto& focus=selected>=0?bodies[selected]:*std::ranges::max_element(bodies,{},&Body::mass);
                camera.center=scene.relative(focus.position);
                say("System dispersed . centered on one body");
            } else {
                camera.center=middle;camera.zoom=0.015;
                say("Ink dispersed . minimum zoom");
            }
        } else {
            camera.center=middle;camera.zoom=z;
            say(layers.empty()?"Current bodies fitted":"Composition fitted");
        }
    }
    int hit(Vector2 mouse) const {
        int result=-1; float best=15*15;
        for(std::size_t i=0;i<scene.bodies().size();++i) {
            if(!scene.bodies()[i].style.showBody)continue;
            const auto p=camera.screen(scene.relative(scene.bodies()[i].position));
            const float dx=p.x-mouse.x,dy=p.y-mouse.y,r2=dx*dx+dy*dy;
            if(r2<best) {best=r2;result=static_cast<int>(i);}
        }
        return result;
    }
    void undoLast() {
        auto last=std::move(*undo); undo.reset();
        if(auto* ink=std::get_if<InkUndo>(&last)) {
            if(scene.restyle(ink->body,ink->ink,ink->style)) {
                baseline=std::move(ink->previousCheckpoint);study=ink->previousStudy;
                selected=static_cast<int>(ink->body);
                say("Ink change undone . orbit kept");
            }
        } else if(auto* layer=std::get_if<LayerUndo>(&last)) {
            layers=std::move(layer->layers);
            if(layer->world) {
                scene=std::move(*layer->world);camera=layer->camera;selected=layer->selected;
                paused=true;clock.reset();cancelDrag();
                say("Active ink restored . time paused");
            } else say("Layer change undone . orbit kept");
        } else {
            auto& bodies=std::get<Snapshot>(last);
            restore(bodies);baseline=std::move(bodies);fit();say("Last edit undone");
        }
    }
    void restyle(unsigned ink,BodyStyle style) {
        const auto i=static_cast<std::size_t>(selected);
        const auto old=scene.bodies()[i];
        if((old.ink==ink&&old.style==style)||!scene.restyle(i,ink,style))return;
        undo=InkUndo{i,old.ink,old.style,baseline,study};
        if(!baseline||baseline->size()!=scene.bodies().size())baseline=snapshot();
        // Keep the checkpoint's original kinematics; only its ink changed.
        (*baseline)[i].ink=ink;(*baseline)[i].style=style;study=-1;
    }
    void setPhysical(Body b) {
        const auto i=static_cast<std::size_t>(selected);
        if(scene.bodies()[i]==b)return;
        auto before=snapshot();const auto origin=scene.origin();
        if(scene.edit(i,b)) {
            camera.center=camera.center+origin-scene.origin();
            edited(std::move(before));
        }
    }
    void inspectorInput(InspectorHit hit) {
        using enum InspectorControl;
        auto b=scene.bodies()[selected];auto& style=b.style;
        const int n=static_cast<int>(scene.bodies().size()),d=hit.value;
        switch(hit.control) {
            case previous: selected=(selected+n-1)%n;return;
            case next: selected=(selected+1)%n;return;
            case close: selected=-1;return;
            case mass: b.mass=std::clamp(b.mass*std::pow(1.5,d),minMass,maxMass);setPhysical(b);return;
            case velocityX: b.velocity.x+=0.25*d;setPhysical(b);return;
            case velocityY: b.velocity.y+=0.25*d;setPhysical(b);return;
            case swatch: b.ink=static_cast<unsigned>(d);style.customRgb.reset();break;
            case hex: hexDraft.emplace();return;
            case width: style.width=std::clamp(style.width+0.25*d,BodyStyle::minWidth,BodyStyle::maxWidth);break;
            case brightness: style.brightness=std::clamp(style.brightness+0.25*d,BodyStyle::minBrightness,BodyStyle::maxBrightness);break;
            case opacity: style.opacity=std::clamp(std::round((style.opacity+0.1*d)*1000)/1000,0.,1.);break;
            case showBody: style.showBody=!style.showBody;break;
            case showTrail: style.showTrail=!style.showTrail;break;
            case none: return;
        }
        restyle(b.ink,style);
    }
    void hexInput(Vector2 mouse,bool click) {
        if(IsKeyPressed(KEY_ESCAPE)||IsKeyPressed(KEY_TAB)||
           (click&&inspectorHit(mouse).control!=InspectorControl::hex)) { hexDraft.reset();return; }
        const bool ctrl=IsKeyDown(KEY_LEFT_CONTROL)||IsKeyDown(KEY_RIGHT_CONTROL)||
                        IsKeyDown(KEY_LEFT_SUPER)||IsKeyDown(KEY_RIGHT_SUPER);
        if(ctrl&&IsKeyPressed(KEY_V)) {
            if(const auto* raw=GetClipboardText()) {
                std::string_view rgb{raw};
                if(parseHex(rgb)) { if(rgb.starts_with('#'))rgb.remove_prefix(1);hexDraft=std::string(rgb); }
            }
        } else while(int code=GetCharPressed()) {
            if(hexDraft->size()<6&&((code>='0'&&code<='9')||(code>='A'&&code<='F')||(code>='a'&&code<='f')))
                hexDraft->push_back(static_cast<char>(code));
        }
        if(IsKeyPressed(KEY_BACKSPACE)&&!hexDraft->empty())hexDraft->pop_back();
        if(IsKeyPressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER)) {
            if(const auto color=parseHex(*hexDraft)) {
                auto b=scene.bodies()[selected];b.style.customRgb=*color;
                restyle(b.ink,b.style);hexDraft.reset();
            } else say("Enter six hex digits, e.g. A9CFF2");
        }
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
            auto b=scene.bodies()[selected];b.mass=m;setPhysical(b);
        }
    }
    static Vec launchVelocity(Vec d) {
        const double magnitude=std::hypot(d.x,d.y);
        return d*(magnitude>0?std::min(0.65,60.0/magnitude):0);
    }
    bool hasActiveHistory()const {
        // Hidden trails are still recordings. Ask before changing their frame,
        // even when a visible-ink freeze isn't possible.
        const auto origin=scene.origin();
        for(std::size_t i=0;i<scene.bodies().size();++i) {
            const auto& path=scene.trail(i);
            if(!path.size())continue;
            const auto start=path[0];
            if(start!=scene.bodies()[i].position-origin)return true;
            for(std::size_t j=1;j<path.size();++j)if(path[j]!=start)return true;
        }
        return false;
    }
    bool canFreeze()const {
        return layers.size()<maxFrozenLayers&&hasLayerInk(scene);
    }
    void rememberLayers(bool withWorld=false) {
        undo=LayerUndo{layers,withWorld?std::optional{scene}:std::nullopt,camera,selected};
    }
    bool freezeActive() {
        if(layers.size()>=maxFrozenLayers) {say("Four frozen layers . remove one to freeze");return false;}
        auto captured=captureLayer(scene,palette);
        if(!captured) {say("No visible active ink to freeze");return false;}
        rememberLayers(true);
        layers.push_back(std::move(*captured));
        scene.clearTraces();
        say("Ink frozen . active layer starts fresh");
        return true;
    }
    void layerInput(LayerHit hit) {
        using enum LayerControl;
        if(hit.control==freeze) {freezeActive();return;}
        if(hit.control==close) {layersOpen=false;return;}
        if(hit.control==none||hit.index>=layers.size())return;
        auto& layer=layers[hit.index];
        switch(hit.control) {
            case visibility:
                rememberLayers();layer.visible=!layer.visible;return;
            case raise:
                if(hit.index+1<layers.size()) {
                    rememberLayers();std::swap(layer,layers[hit.index+1]);
                }return;
            case lower:
                if(hit.index>0) {
                    rememberLayers();std::swap(layer,layers[hit.index-1]);
                }return;
            case opacity: {
                const double amount=std::clamp(std::round((layer.opacity+0.1*hit.value)*1000)/1000,0.,1.);
                if(amount!=layer.opacity) {rememberLayers();layer.opacity=amount;}return;
            }
            case remove:
                rememberLayers();layers.erase(layers.begin()+static_cast<std::ptrdiff_t>(hit.index));
                say("Frozen layer removed . U restores");return;
            default:return;
        }
    }
    bool overOverlay(Vector2 mouse) const {
        return hud && (inChallenge()?challengeHudOccludes(mouse,help):
            hudOccludes(mouse,help)||(!help&&(layersOpen?layersOccludes(mouse):
                selected>=0&&inspectorOccludes(mouse))));
    }
    void applyReference(Reference r) {
        const auto old=scene.origin();
        if(!scene.setReference(r,selected<0?0:static_cast<std::size_t>(selected)))return;
        // A print's zero is the origin of its drawing coordinates, shared by
        // all layers. With a print on the sheet don't move the camera when
        // changing which physical origin supplies the coordinates of new ink.
        if(layers.empty())camera.center=r==Reference::inertial?camera.center+old:Vec{};
        if(r==Reference::following)say("Following selection . new active ink");
        else if(r==Reference::barycentric)say("Mass center . new active ink");
        else say("Inertial frame . new active ink");
    }
    void chooseReference(Reference r) {
        if(r==Reference::following&&selected<0) {say("Select a body to follow");return;}
        if(r==scene.reference()&&(r!=Reference::following||scene.followed()==static_cast<std::size_t>(selected)))return;
        if(hasActiveHistory()) {
            pendingFrame=r;hud=true;help=false;cancelDrag();clock.reset();
        } else applyReference(r);
    }
    void frameChoiceInput(Vector2 mouse,bool click) {
        auto action=click?frameHit(mouse):FrameAction::none;
        if(IsKeyPressed(KEY_ESCAPE))action=FrameAction::cancel;
        else if(IsKeyPressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER))action=FrameAction::freeze;
        else if(IsKeyPressed(KEY_D))action=FrameAction::discard;
        if(action==FrameAction::none)return;
        if(action==FrameAction::cancel) {pendingFrame.reset();clock.reset();return;}
        if(action==FrameAction::freeze) {
            if(!freezeActive())return;
        } else rememberLayers(true);
        applyReference(*pendingFrame);
        pendingFrame.reset();clock.reset();
    }
    void cycleReference() {
        const auto r=scene.reference();
        if(r==Reference::inertial) chooseReference(Reference::barycentric);
        else if(r==Reference::barycentric && selected>=0) chooseReference(Reference::following);
        else {
            chooseReference(Reference::inertial);
            if(r==Reference::barycentric) say("Inertial . select + G to follow");
        }
    }
    bool moved(Vector2 mouse) const {
        return std::hypot(mouse.x-startPx.x,mouse.y-startPx.y)>3;
    }
    Body hypothetical(Vector2 mouse) const {
        const Vec v=moved(mouse)?launchVelocity(world(mouse)-start):Vec{};
        if(drag==Gesture::plant) return {start,v,plantMass,plantingInk()};
        auto b=scene.bodies()[selected]; b.velocity=v; return b;
    }
    void refreshPreview(Vector2 mouse) {
        if(drag!=Gesture::plant && drag!=Gesture::velocity) return;
        const auto b=hypothetical(mouse);
        const double now=GetTime();
        if(!previewVelocity || (b.velocity!=*previewVelocity && now>=previewAt+1.0/15.0)) {
            preview=scene.predict(b,drag==Gesture::velocity?std::optional{static_cast<std::size_t>(selected)}:std::nullopt);
            previewVelocity=b.velocity; previewAt=now;
        }
    }
    bool hasVisibleBody() const {
        for(auto b:scene.bodies()) {
            auto p=camera.screen(scene.relative(b.position));
            if(p.x>=0&&p.x<=GetScreenWidth()&&p.y>=0&&p.y<=GetScreenHeight()) return true;
        }
        return false;
    }
    Action gardenInput(Vector2 mouse,bool click) {
        Action button=Action::none;
        if(IsKeyPressed(KEY_TAB)&&!catalog&&!archiveOpen) {hud=!hud; help=false;}
        if(IsKeyPressed(KEY_H)&&!catalog&&!archiveOpen) {hud=true; help=!help;}
        if(IsKeyPressed(KEY_ESCAPE)) {
            if(archiveOpen){archiveOpen=false;clock.reset();}
            else if(catalog) {catalog=false;clock.reset();}
            else if(drag!=Gesture::none) cancelDrag();
            else if(help) help=false;
            else if(layersOpen)layersOpen=false;
            else selected=-1;
        }
        if(!IsWindowFocused() && drag!=Gesture::none) cancelDrag();
        button=hud?(inChallenge()?challengeHudHit(mouse):hudHit(mouse)):Action::none;
        if(!archiveOpen&&!catalog&&!inChallenge()&&drag==Gesture::none&&
            (IsKeyPressed(KEY_Y)||(click&&button==Action::score))) {
            openScore();return button;
        }
        const bool openedArchive=!archiveOpen&&!catalog&&(IsKeyPressed(KEY_O)||(click&&button==Action::archive));
        if(openedArchive)openArchive();
        const bool toggled=!archiveOpen&&!openedArchive&&(IsKeyPressed(KEY_J)||(click&&button==Action::catalog&&!catalog));
        if(toggled)showCatalog();
        if(!archiveOpen&&!catalog&&!openedArchive&&!toggled&&drag==Gesture::none) {
            if(IsKeyPressed(KEY_S))toggleSound();
            if(IsKeyPressed(KEY_X))exportPending=true;
        }
        if(archiveOpen) {
            if(!openedArchive)archiveInput(mouse,click);
        } else if(catalog) {
            if(!toggled)catalogInput(mouse,click);
        } else if(!openedArchive&&!toggled&&drag==Gesture::none) {
            const bool layerClick=click&&!inChallenge()&&hud&&!help&&layersOpen&&layersOccludes(mouse);
            const bool panelClick=click&&!inChallenge()&&hud&&!help&&!layersOpen&&selected>=0&&inspectorOccludes(mouse);
            if(layerClick)layerInput(layerHit(mouse,layers.size()));
            else if(panelClick)inspectorInput(inspectorHit(mouse));
            else if(inChallenge())challengeInput(button,click);
            else freeInput(button,click);
            if(!pendingFrame&&!layerClick&&!panelClick&&!catalog&&!overOverlay(mouse))navigateCamera(mouse);
            if(!pendingFrame&&!layerClick&&!panelClick&&!catalog&&click&&button==Action::none&&!overOverlay(mouse)) {
                selected=hit(mouse); start=world(mouse);startPx=mouse;previewVelocity.reset();
                if(inChallenge()) {
                    if(editable(selected))drag=Gesture::velocity;
                    else if(selected>=0)say(ready()?"Only marked bodies are editable":"Launch velocities are locked . Retry to edit");
                } else if(selected>=0) {
                    layersOpen=false;
                    if(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT)) drag=Gesture::move;
                    else if(IsKeyDown(KEY_V)||IsKeyDown(KEY_LEFT_ALT)||IsKeyDown(KEY_RIGHT_ALT)) drag=Gesture::velocity;
                    else say("Body selected . edit its ink in the inspector");
                } else if(scene.bodies().size()<maxBodies) drag=Gesture::plant;
                else say("Plate full . remove a body");
                clock.reset();
            }
        }
        return button;
    }
    void toggleFullscreen() {
        // Borderless undecorated windows may stay tiled on XWayland. Enter
        // GLFW's actual fullscreen state using the monitor's CURRENT mode,
        // never the old window size or a hard-coded display mode.
        auto* window=glfwGetCurrentContext();
        if(!window)return;
        if(glfwGetWindowMonitor(window)) {
            if(!windowed)return;
            const auto b=*windowed;
            glfwSetWindowMonitor(window,nullptr,b.x,b.y,b.width,b.height,GLFW_DONT_CARE);
            if(!glfwGetWindowMonitor(window)) {
                if(b.maximized)MaximizeWindow();
                windowed.reset();
            }
            return;
        }
        int count{};
        auto** monitors=glfwGetMonitors(&count);
        const int index=GetCurrentMonitor();
        if(!monitors||index<0||index>=count){say("Fullscreen monitor unavailable");return;}
        auto* monitor=monitors[index];const auto* mode=glfwGetVideoMode(monitor);
        if(!mode){say("Fullscreen mode unavailable");return;}
        const int width=mode->width,height=mode->height,refresh=mode->refreshRate;
        WindowBounds b;b.maximized=IsWindowMaximized();
        if(b.maximized)RestoreWindow();
        glfwGetWindowPos(window,&b.x,&b.y);glfwGetWindowSize(window,&b.width,&b.height);
        if(b.width<=0||b.height<=0)return;
        // GLFW owns the fullscreen association; raylib continues receiving
        // real size callbacks, so the drawable and its viewport resize.
        glfwSetWindowMonitor(window,monitor,0,0,width,height,refresh);
        if(glfwGetWindowMonitor(window))windowed=b;
        else {if(b.maximized)MaximizeWindow();say("Fullscreen request declined");}
    }
    void navigateCamera(Vector2 mouse) {
        if(auto wheel=GetMouseWheelMove(); wheel!=0)camera.zoomAt(mouse,wheel);
        if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            const auto d=GetMouseDelta();camera.center=camera.center+Vec{-d.x,d.y}*(1/camera.scale());
        }
    }
public:
    bool frame() {
        const Vector2 mouse=GetMousePosition();
        if(IsKeyPressed(KEY_F11)) {cancelDrag();toggleFullscreen();}
        if(IsWindowResized()) cancelDrag();
        bool leavingScore=false;
        if(scoreOpen&&studio) {
            if(IsKeyPressed(KEY_Q)&&!studio->textFocused())return false;
            if(studio->frame(sound))return true;
            scoreOpen=false;clock.reset();leavingScore=true;
        }
        if(IsKeyPressed(KEY_Q)&&!archiveOpen&&!hexDraft&&!print.open()) return false;
        const bool click=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        Action button=Action::none;
        if(leavingScore) {
            // Draw the restored garden this frame without replaying the Y key.
        } else if(print.open()) {
            if(auto request=print.input(mouse,click))customPrint(*request);
        } else if(!archiveOpen&&!catalog&&!pendingFrame&&!hexDraft&&drag==Gesture::none&&
                  IsKeyPressed(KEY_X)&&(IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT))) {
            print.begin(!inkView);clock.reset();
        } else if(hexDraft) {
            hexInput(mouse,click); // Typed letters cannot trigger garden shortcuts.
        } else if(pendingFrame) {
            frameChoiceInput(mouse,click);
        } else if(inkView) {
            if(IsKeyPressed(KEY_A)||IsKeyPressed(KEY_ESCAPE))inkView=false;
            else {
                if(IsKeyPressed(KEY_SPACE))paused=!paused;
                if(IsKeyPressed(KEY_X))exportPending=true;
                navigateCamera(mouse);
            }
        } else if(!archiveOpen&&!catalog&&!inChallenge()&&drag==Gesture::none&&IsKeyPressed(KEY_A)) {
            inkView=true;
        } else button=gardenInput(mouse,click);
        if(IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && drag!=Gesture::none) {
            const auto end=world(mouse); auto before=snapshot();
            if(drag==Gesture::plant) {
                if(scene.add(hypothetical(mouse))) {
                    nextInk=nextInk%5+1; edited(std::move(before));say("Body planted");sound.tap();
                }
            } else if((moved(mouse) || drag==Gesture::velocity) && selected>=0) {
                auto b=scene.bodies()[selected];
                if(drag==Gesture::move) b.position=b.position+(end-start); else b=hypothetical(mouse);
                if(scene.edit(selected,b)) {
                    if(inChallenge())say("Launch velocity set . Space when ready");
                    else {edited(std::move(before));say("Arrangement updated");}
                }
            }
            cancelDrag();
        }
        if(!scoreOpen&&!leavingScore&&!print.open()&&!archiveOpen&&!catalog&&!pendingFrame&&!paused&&drag==Gesture::none&&(!inChallenge()||running())) {
            const int steps=clock.consume(GetFrameTime(),speeds[rate]);
            for(int i=0;i<steps;++i) {
                if(!scene.step()) {
                    paused=true;
                    if(inChallenge())challengeTracker->fail();
                    say(inChallenge()?"Numerical limit . Retry":"Numerical limit . restart or undo");break;
                }
                if(inChallenge()) {
                    challengeTracker->update(scene);
                    if(!running()) {
                        paused=true;clock.reset();selected=-1;
                        if(solved()) {completed[challengeIndex]=true;say("A new constellation . plate completed");sound.complete();}
                        else say("Try another launch . Retry when ready");
                        break;
                    }
                }
            }
        }
        const bool panelControl=hud&&!inkView&&!archiveOpen&&!catalog&&!inChallenge()&&!help&&
            (pendingFrame?frameHit(mouse)!=FrameAction::none:
             layersOpen?layerHit(mouse,layers.size()).control!=LayerControl::none:
             selected>=0&&inspectorHit(mouse).control!=InspectorControl::none);
        SetMouseCursor(hexDraft?MOUSE_CURSOR_IBEAM:button!=Action::none||panelControl?MOUSE_CURSOR_POINTING_HAND:MOUSE_CURSOR_DEFAULT);
        BeginDrawing();
        ClearBackground(field(palette));
        drawFrozenLayers(layers,camera);
        if(inkView)drawTrailsOnly(scene,camera,palette);
        else drawGarden(scene,camera,hud&&!exportPending?selected:-1,palette);
        if(exportPending)exportCanvas(); // Before every marker, selection, arrow, HUD or modal.
        if(!inkView&&hud&&inChallenge())drawChallengeMarks(scene,camera,challenges[challengeIndex],
            challengeTracker->gateIndex(),ready()&&drag==Gesture::none,palette);
        if(drag!=Gesture::none) {
            const auto color=selected<0?ink(plantingInk(),palette):bodyInk(scene.bodies()[selected],palette);
            refreshPreview(mouse);
            drawPreview(preview,camera,color);
            DrawRing(startPx,4,5,0,360,32,color);
            arrow(startPx,mouse,color);
            if(hud) {
                char cue[64];auto v=launchVelocity(world(mouse)-start);
                if(drag==Gesture::move) std::snprintf(cue,sizeof(cue),"MOVE");
                else std::snprintf(cue,sizeof(cue),"v  %.2f  /  4s preview",moved(mouse)?std::hypot(v.x,v.y):0.0);
                const float cx=std::clamp(mouse.x+12,0.f,std::max(0.f,GetScreenWidth()-textWidth(cue,14)-8.f));
                const float cy=std::clamp(mouse.y-18,0.f,std::max(0.f,GetScreenHeight()-20.f));
                label(cue,cx,cy,14,color);
            }
        }
        if(!inkView&&hud) {
            if(!help&&layers.empty()&&drag==Gesture::none&&!scene.bodies().empty()&&!hasVisibleBody()) {
                constexpr const char* text="Outside the plate . F to fit and pause";
                label(text,(GetScreenWidth()-textWidth(text,17))/2.f,GetScreenHeight()/2.f,17,ink(1,palette));
            }
            if(inChallenge()) {
                const auto progress=challengeTracker->progressText();
                drawChallengeHud({static_cast<std::size_t>(challengeIndex),challengeTracker->status(),
                    challengeTracker->progress(),speeds[rate],paused,help,scene.longExposure(),palette,
                    progress.c_str(),GetTime()<noticeUntil?notice.c_str():""});
            } else drawHud({study>=0?titles[study]:"Custom",study,selected,static_cast<int>(scene.bodies().size()),
                selected<0?plantingInk():scene.bodies()[selected].ink,
                selected<0?plantMass:scene.bodies()[selected].mass,speeds[rate],paused,help,palette,scene.reference(),scene.longExposure(),
                GetTime()<noticeUntil?notice.c_str():"",
                selected<0?std::nullopt:std::optional{bodyInk(scene.bodies()[selected],palette)},
                layersOpen,static_cast<int>(layers.size())});
            if(!inChallenge()&&!catalog&&!archiveOpen&&!pendingFrame&&!help&&drag==Gesture::none) {
                if(layersOpen)drawLayerPanel(layers,canFreeze(),palette);
                else if(selected>=0)drawInspector(scene.bodies()[selected],selected,static_cast<int>(scene.bodies().size()),palette,
                              hexDraft?std::optional<std::string_view>{*hexDraft}:std::nullopt);
            }
        }
        if(pendingFrame)drawFrameChoice(scene.reference(),*pendingFrame,canFreeze(),palette);
        if(catalog)drawCatalog(catalogFocus,completed,inChallenge(),palette);
        if(archiveOpen) {
            const auto location=archiveRoot.empty()?std::string("Local data directory unavailable"):
                "Local: "+pathText(archiveRoot)+"  /  PNGs: exports/";
            drawArchive({archiveNames,archiveSelected,archiveFirst,archiveName.c_str(),
                         location.c_str(),archiveMessage.c_str(),sound.enabled(),palette});
        }
        if(print.open())print.draw(palette);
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
            if(w>0 && h>0) {width=std::max(860,w-80);height=std::max(600,h-90);}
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
    if(!renderCheck) {SetWindowMinSize(860,600); MaximizeWindow();}
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    loadType();
    bool success=true;
    {
        App app;
        if(renderCheck) {
            for(int i=0;i<3;++i) app.frame();
            Image frame=LoadImageFromScreen();
            success=frame.data && frame.width==GetRenderWidth() && frame.height==GetRenderHeight()
                    && ExportImage(frame,argv[2]);
            UnloadImage(frame);
        } else while(!WindowShouldClose() && app.frame()) {}
    }
    unloadType();
    CloseWindow();
    return success?0:1;
}
