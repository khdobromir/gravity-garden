// Optional Linux native regression. The executable starts at the real desktop
// main(); only input/time and the window backend are substituted by the linker.
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "archive.hpp"
#include "canvas.hpp"
#include "score_demos.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <functional>
#include <numbers>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace {
using namespace gg;
namespace fs=std::filesystem;
using Control=InspectorControl;
using Check=std::function<void()>;
using Mouse=std::function<Vector2()>;
struct Frame { int key{}; Mouse mouse; std::string text; Check after; float elapsed{}; };
std::vector<Frame> frames;
std::size_t tick{},character{};
fs::path scratch, lastExport;
std::vector<std::string> labels;
World original;
std::string scenario="atelier";
struct TextBox { std::string text; Rectangle rect; std::size_t order; };
struct Outline { Rectangle rect; std::size_t order; };
std::vector<TextBox> drawnText;
std::vector<Outline> outlined;
std::size_t drawOrder{}, rasterMatches{}, rasterDraws{};
std::optional<Camera2D> textCamera;
std::set<std::string> typographyWarnings;
bool typography() {return scenario=="type" || scenario=="type-baseline" || scenario=="score";}
Rectangle displayRect(Rectangle r) {
    if(!textCamera)return r;
    const auto a=GetWorldToScreen2D({r.x,r.y},*textCamera);
    const auto b=GetWorldToScreen2D({r.x+r.width,r.y+r.height},*textCamera);
    return {a.x,a.y,b.x-a.x,b.y-a.y};
}
bool encloses(Rectangle outer,Rectangle inner,float allowance=0) {
    return inner.x>=outer.x-allowance && inner.y>=outer.y-allowance &&
        inner.x+inner.width<=outer.x+outer.width+allowance &&
        inner.y+inner.height<=outer.y+outer.height+allowance;
}
void typographyLayout() {
    // Measured text extents, not a fragile golden screenshot. Track actual
    // mode-2D transforms, panel outlines, and small interactive controls.
    // Text layers obscured intentionally by modals belong to distinct panels.
    const float ui=std::clamp(std::min(GetScreenWidth()/1280.f,GetScreenHeight()/800.f),1.f,1.35f);
    const Rectangle screen{0,0,static_cast<float>(GetScreenWidth()),static_cast<float>(GetScreenHeight())};
    const auto warn=[&](const std::string& message){
        const auto qualified=std::format("{}x{}: {}",GetScreenWidth(),GetScreenHeight(),message);
        if(typographyWarnings.insert(qualified).second)std::fprintf(stderr,"Typography: %s\n",qualified.c_str());
    };
    std::vector<std::size_t> panelIds(drawnText.size());
    for(std::size_t i=0;i<drawnText.size();++i) {
        const auto& t=drawnText[i];const auto b=t.rect;
        if(!encloses(screen,b,1.5f*ui))warn("outside screen: "+t.text);
        const Rectangle start{b.x,b.y,1,1};
        const Rectangle middle{b.x+b.width*.5f,b.y+b.height*.5f,1,1};
        const Outline* control=nullptr;float closest=1e9f;
        for(const auto& outline:outlined) {
            if(outline.order>=t.order)continue;
            const auto r=outline.rect;
            if(r.width>200*ui && r.height>100*ui && encloses(r,start,0.5f))
                panelIds[i]=outline.order;
            if(r.height>=44*ui || r.width<12*ui || !encloses(r,middle)) continue;
            const auto cy=std::abs(r.y+r.height*.5f-b.y-b.height*.5f);
            const auto cx=std::abs(r.x+r.width*.5f-b.x-b.width*.5f);
            // Match centered captions to preceding button outlines. A loose
            // horizontal tolerance catches text that overflows a centered box.
            if(cy<=4*ui && cx<=5*ui && cx+cy<closest) {closest=cx+cy;control=&outline;}
        }
        if(control && !encloses(control->rect,b,1.5f*ui))warn("outside control: "+t.text);
        if(panelIds[i]) {
            auto panel=std::ranges::find(outlined,panelIds[i],&Outline::order);
            if(panel!=outlined.end()&&!encloses(panel->rect,b,1.5f*ui))warn("outside panel: "+t.text);
        }
    }
    for(std::size_t i=0;i<drawnText.size();++i)for(std::size_t j=i+1;j<drawnText.size();++j) {
        if(panelIds[i]!=panelIds[j])continue;
        const auto& a=drawnText[i];const auto& b=drawnText[j];
        const float overlapX=std::min(a.rect.x+a.rect.width,b.rect.x+b.rect.width)-std::max(a.rect.x,b.rect.x);
        const float overlapY=std::min(a.rect.y+a.rect.height,b.rect.y+b.rect.height)-std::max(a.rect.y,b.rect.y);
        if(overlapX>3*ui && overlapY>3*ui && !a.text.empty() && !b.text.empty())
            warn("overlapping labels: "+a.text+" | "+b.text);
    }
}
std::vector<unsigned char> lastPng, withTrail, art;
std::set<fs::path> exports;
unsigned exportsRead{};
constexpr unsigned rose=0xf5b8d5;
void expect(bool pass,const char* why) {
    if(!pass) {std::fprintf(stderr,"Atelier frame %zu: %s\n",tick,why);std::exit(1);}
}
bool labeled(std::string_view text) {
    return std::ranges::any_of(labels,[&](auto& label){return label.find(text)!=std::string::npos;});
}
std::vector<unsigned char> pixels(Image image,int width=0,int height=0) {
    expect(image.data && image.width==(width?width:GetRenderWidth()) && image.height==(height?height:GetRenderHeight()),
           "read full native drawable");
    ImageFormat(&image,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const auto* p=static_cast<const unsigned char*>(image.data);
    std::vector<unsigned char> bytes(p,p+image.width*image.height*4);
    UnloadImage(image);return bytes;
}
void deliver(const fs::path& source,const char* name) {
    if(const char* root=std::getenv("GARDEN_NATIVE_ARTIFACTS")) {
        fs::create_directories(root);
        fs::copy_file(source,fs::path(root)/name,fs::copy_options::overwrite_existing);
    }
}
fs::path readExport(int width=0,int height=0) {
    fs::path fresh;
    for(const auto& item:fs::directory_iterator(archiveDirectory()/"exports")) {
        if(item.path().extension()==".png" && exports.insert(item.path()).second) {
            expect(fresh.empty(),"one new export per X press");fresh=item.path();
        }
    }
    expect(!fresh.empty(),"X created a real PNG");
    lastPng=pixels(LoadImage(fresh.c_str()),width,height);lastExport=fresh;++exportsRead;return fresh;
}
void key(int k,Check after={}) {frames.push_back({k,{},{},std::move(after)});}
void click(Mouse p) {frames.push_back({0,std::move(p),{},{}});}
void type(std::string s,int k=0) {frames.push_back({k,{},std::move(s),{}});}
void inspect(Control c,int value=0) {
    click([=]{
        // Exercise the same native hit regions at any UI scale, not a private
        // App command. The first point inside is sufficient for a real click.
        for(int y=4;y<GetScreenHeight();y+=8)for(int x=4;x<GetScreenWidth();x+=8) {
            Vector2 p{static_cast<float>(x),static_cast<float>(y)};
            if(!inspectorOccludes(p))continue;
            const auto hit=inspectorHit(p);
            if(hit.control==c && hit.value==value)return p;
        }
        expect(false,"inspector control has no usable hit region");return Vector2{};
    });
}
void archiveButton(ArchiveAction wanted) {
    click([=]{
        for(int y=4;y<GetScreenHeight();y+=8)for(int x=4;x<GetScreenWidth();x+=8) {
            Vector2 p{static_cast<float>(x),static_cast<float>(y)};
            if(archiveHit(p)==wanted)return p;
        }
        expect(false,"archive action missing");return Vector2{};
    });
}
using VerifyRecord=std::function<void(const GardenRecord&)>;
void save(std::string name,VerifyRecord verify) {
    key(KEY_O);type(name);key(KEY_ENTER,[=]{
        const auto record=loadGarden(archiveDirectory(),name);
        expect(record.has_value(),"save from the actual archive dialog");
        verify(*record);
    });key(KEY_ESCAPE);
}
void expectInkUnchanged(const World& world) {
    expect(world.bodies().size()==original.bodies().size(),"inspector clicks never plant a body");
    for(std::size_t i=0;i<world.bodies().size();++i) {
        const auto& a=world.trail(i);const auto& b=original.trail(i);
        expect(a.size()==b.size(),"styling preserves retained sample count");
        for(std::size_t j=0;j<a.size();++j)expect(a[j]==b[j],"styling preserves each recorded sample");
    }
}
void changedExport() {
    key(KEY_X,[]{auto before=lastPng;readExport();expect(lastPng!=before,"style changed actual art pixels");});
}
void prepareAtelier() {
    original=specimen(0);
    key(0,[]{
        if(IsWindowMaximized())RestoreWindow();
        SetWindowSize(1280,800);glfwMakeContextCurrent(glfwGetCurrentContext());
    });
    key(KEY_SPACE);
    click([]{return View{}.screen(original.relative(original.bodies()[1].position));});
    inspect(Control::mass,1);inspect(Control::velocityX,1);inspect(Control::velocityY,-1);
    inspect(Control::swatch,4);
    save("01 Swatch",[](const GardenRecord& r){
        expect(r.selected==1,"clicked planet, not star or neighbor");
        const auto& b=r.world.bodies()[1];const auto& old=original.bodies()[1];
        expect(b.mass>old.mass && b.velocity.x>old.velocity.x && b.velocity.y<old.velocity.y,"three physical steppers");
        expect(b.ink==4 && !b.style.customRgb,"selected palette slot");
        for(std::size_t i=0;i<r.world.bodies().size();++i)if(i!=1)
            expect(r.world.bodies()[i]==original.bodies()[i],"other bodies untouched");
        expectInkUnchanged(r.world);
    });
    inspect(Control::hex);type("12Z",KEY_Q);key(KEY_ENTER);key(KEY_ESCAPE);
    save("02 Cancel",[](const GardenRecord& r){
        expect(r.selected==1 && !r.world.bodies()[1].style.customRgb,"incomplete hex cancels without leaking shortcuts");
    });
    inspect(Control::hex);type("f5B8d5");key(KEY_ENTER);
    key(KEY_X,[]{readExport();});
    inspect(Control::width,1);changedExport();
    inspect(Control::brightness,1);changedExport();
    inspect(Control::opacity,-1);changedExport();
    inspect(Control::showBody);changedExport();
    key(0,[]{withTrail=lastPng;});
    inspect(Control::showTrail);changedExport();
    key(KEY_U);key(KEY_X,[]{readExport();expect(lastPng==withTrail,"style undo restores exact linework in place");});
    // Hidden heads remain addressable. Next and previous must address by body, not by ink slot.
    inspect(Control::next);inspect(Control::previous);
    save("03 Plate",[](const GardenRecord& r){
        expect(r.selected==1,"can return to a hidden head");
        const auto& styled=r.world.bodies()[1];
        expect(styled.style.customRgb==rose && styled.style.width>1 && styled.style.brightness>1 && styled.style.opacity<1,
            "custom hex and all line settings persisted");
        expect(!styled.style.showBody && styled.style.showTrail,"independent head and trail visibility");
        expectInkUnchanged(r.world);
    });
    click([]{return View{}.screen(original.relative(original.bodies()[0].position));});
    key(KEY_I); // return to the hidden planet without clicking invisible geometry
    key(0,[]{
        auto img=LoadImageFromScreen();
        const auto p=scratch/"inspector.png";
        expect(ExportImage(img,p.c_str()),"capture real inspector screenshot");UnloadImage(img);
        deliver(p,"gravity-garden-5.1-inspector.png");
    });
    key(KEY_A,[]{expect(labels.empty(),"art preview hides all UI");art=pixels(LoadImageFromScreen());});
    key(KEY_X,[]{
        const auto p=readExport();expect(lastPng==art && art!=withTrail,"art-only export exactly matches trails-only frame");
        deliver(p,"gravity-garden-5.1-linework.png");
    });
    key(KEY_ESCAPE);key(KEY_X,[]{readExport();expect(lastPng==withTrail,"leaving preview restores individual visibility");});
    key(KEY_N);
    key(KEY_O);
    // Previous saves sort by their numbered names; pick exactly the final plate.
    click([]{for(int y=4;y<GetScreenHeight();y+=8)for(int x=4;x<GetScreenWidth();x+=8) {
        Vector2 p{static_cast<float>(x),static_cast<float>(y)};if(archiveRowHit(p)==2)return p;
    }expect(false,"saved row missing");return Vector2{};});
    archiveButton(ArchiveAction::load);
    key(KEY_X,[]{readExport();expect(lastPng==withTrail,"reopened scene produces exactly the original styled PNG");});
    key(KEY_U); // v2 loading intentionally clears the session-local undo.
    key(KEY_X,[]{readExport();expect(lastPng==withTrail,"stale undo from previous garden was not applied");});
    key(KEY_J);key(KEY_ONE);key(KEY_I);
    key(0,[]{expect(labeled("Launch [Space]")&&!labeled("Body inspector"),"no free-garden inspector in challenges");});
    key(KEY_J);
    click([]{for(int y=4;y<GetScreenHeight();y+=8)for(int x=4;x<GetScreenWidth();x+=8) {
        Vector2 p{static_cast<float>(x),static_cast<float>(y)};if(catalogHit(p,true)==-3)return p;
    }expect(false,"return to free garden missing");return Vector2{};});
    key(KEY_X,[]{readExport();expect(lastPng==withTrail,"challenge visit preserves free-garden drawing");});
    // Compare the global art view with a scene in which every single head was
    // hidden explicitly. Neither path should alter retained ink.
    for(std::size_t i=1;i<original.bodies().size();++i) {
        key(KEY_I);inspect(Control::showBody);
    }
    key(KEY_X,[]{readExport();expect(lastPng==art,"all per-body hidden heads exactly match global art view");});
    key(KEY_I);key(KEY_G);key(KEY_D);inspect(Control::showTrail);
    key(KEY_A);key(KEY_SPACE);
    for(int i=0;i<5;++i)frames.push_back({0,{},{},{},0.1f});
    key(KEY_SPACE);key(KEY_ESCAPE);
    save("04 Moving",[](const GardenRecord& r){
        expect(r.paused && r.world.reference()==Reference::following && r.world.followed()==1,"preview respects pause and follow frame");
        expect(!r.world.bodies()[1].style.showTrail && r.world.trail(1).size()>10,"hidden ink continues recording in preview");
        expect(r.world.bodies()[1].position!=original.bodies()[1].position,"preview advances actual physics");
        for(std::size_t i=0;i<r.world.trail(1).size();++i)
            expect(r.world.trail(1)[i]==Vec{},"recorded samples retain the actual follow reference");
    });
    key(0,[]{SetWindowSize(860,600);glfwMakeContextCurrent(glfwGetCurrentContext());});
    key(0);inspect(Control::opacity,-1); // a usable control at the minimum window size
    save("05 Compact",[](const GardenRecord& r){
        expect(r.selected==1 && r.world.bodies()[1].style.opacity<0.9,"compact inspector remains usable");
    });
}
// All fixtures below are integrated trajectories, not synthetic pixel/mesh data.
GardenRecord initialRose, finalComposition;
FrozenLayers originalLayers;
std::vector<unsigned char> originalArt, paletteControl, movingArt, thirdArt, compositionArt, cappedArt;

void loadRow(int index) {
    key(KEY_O);
    click([=]{
        for(int y=4;y<GetScreenHeight();y+=8)for(int x=4;x<GetScreenWidth();x+=8) {
            Vector2 p{static_cast<float>(x),static_cast<float>(y)};
            if(archiveRowHit(p)==index)return p;
        }
        expect(false,"stored plate row missing");return Vector2{};
    });
    archiveButton(ArchiveAction::load);
}
void layer(LayerControl control,std::size_t count,std::size_t index=0,int value=0) {
    click([=]{
        for(int y=4;y<GetScreenHeight();y+=8)for(int x=4;x<GetScreenWidth();x+=8) {
            Vector2 p{static_cast<float>(x),static_cast<float>(y)};
            if(!layersOccludes(p))continue;
            const auto hit=layerHit(p,count);
            if(hit.control==control && hit.index==index && hit.value==value)return p;
        }
        expect(false,"layer control has no usable hit region");return Vector2{};
    });
}
void frameChoice(FrameAction action) {
    click([=]{
        for(int y=4;y<GetScreenHeight();y+=8)for(int x=4;x<GetScreenWidth();x+=8) {
            Vector2 p{static_cast<float>(x),static_cast<float>(y)};
            if(frameHit(p)==action)return p;
        }
        expect(false,"reference decision control missing");return Vector2{};
    });
}
void artExport(Check check={}) {
    key(KEY_A,[]{expect(labels.empty(),"art preview contains no interface text");art=pixels(LoadImageFromScreen());});
    key(KEY_X,[=]{readExport();expect(lastPng==art,"PNG exactly matches layers-only native framebuffer");if(check)check();});
    key(KEY_ESCAPE);
}
void freshLive(const World& world) {
    expect(world.phase()==0,"freeze resets active sampling phase");
    for(std::size_t i=0;i<world.bodies().size();++i) {
        expect(world.trail(i).size()==1,"freeze clears only the active history");
        expect(world.trail(i)[0]==world.relative(world.bodies()[i].position),"fresh active history begins at its real relative position");
    }
}
void sameWorld(const World& a,const World& b) {
    expect(std::ranges::equal(a.bodies(),b.bodies()) && a.phase()==b.phase() &&
           a.reference()==b.reference() && a.followed()==b.followed() &&
           a.longExposure()==b.longExposure(),"world state unchanged");
    for(std::size_t i=0;i<a.bodies().size();++i) {
        expect(a.trail(i).size()==b.trail(i).size(),"world trail size unchanged");
        for(std::size_t j=0;j<a.trail(i).size();++j)
            expect(a.trail(i)[j]==b.trail(i)[j],"world trail geometry unchanged");
    }
}
void collectFixture() {
    initialRose.world=specimen(0);
    initialRose.world.setExposure(true);
    expect(initialRose.world.setReference(Reference::following,0),"fixture follows moving star");
    for(int tick=0;tick<8803;++tick)expect(initialRose.world.step(),"fixture remains finite");
    auto style=initialRose.world.bodies()[0].style;
    style.showTrail=false;
    expect(initialRose.world.restyle(0,0,style),"fixture hides the star trace");
    style=initialRose.world.bodies()[1].style;
    style.width=1.5;style.brightness=1.25;style.opacity=.8;
    expect(initialRose.world.restyle(1,1,style),"fixture has varied ink");
    initialRose.center={1,-1.5};
    initialRose.zoom=1.05;initialRose.selected=0;initialRose.paused=true;initialRose.study=-1;
    auto control=initialRose;control.palette=1;
    // The original pigments resolved independently before the global palette
    // changes. Its live-art export is a control for the frozen image later.
    for(std::size_t i=0;i<control.world.bodies().size();++i) {
        const auto& b=control.world.bodies()[i];
        auto s=b.style;s.customRgb=paletteRgb(b.ink,0);
        expect(control.world.restyle(i,b.ink,s),"resolve control pigments");
    }
    expect(saveGarden(archiveDirectory(),"00 Control",control).has_value(),"write physically integrated control fixture");
    expect(saveGarden(archiveDirectory(),"01 Rose",initialRose).has_value(),"write physically integrated moving-frame fixture");
}
void prepareLayers() {
    using enum LayerControl;
    collectFixture();
    key(0,[]{
        if(IsWindowMaximized())RestoreWindow();
        SetWindowSize(1280,800);glfwMakeContextCurrent(glfwGetCurrentContext());
    });
    loadRow(0);artExport([]{paletteControl=lastPng;});
    loadRow(1);artExport([]{originalArt=lastPng;});
    key(KEY_Z,[]{expect(labeled("ACTIVE DRAWING"),"open layer panel from Z");});
    layer(freeze,0);
    artExport([]{expect(lastPng==originalArt,"first freeze exactly preserves displayed moving-frame engraving");});
    save("10 Frozen",[](const GardenRecord& r){
        expect(r.layers.size()==1 && r.layers[0].reference==Reference::following && r.layers[0].longExposure &&
               r.layers[0].traces.size()==5 && r.layers[0].visible && r.layers[0].opacity==1,"capture visible strokes, not heads");
        expect(r.center==initialRose.center && r.zoom==initialRose.zoom &&
               std::ranges::equal(r.world.bodies(),initialRose.world.bodies()) &&
               r.world.reference()==initialRose.world.reference() && r.world.followed()==0,"freeze keeps bodies and view");
        freshLive(r.world);
        for(std::size_t i=1;i<initialRose.world.bodies().size();++i) {
            const auto& b=initialRose.world.bodies()[i];const auto& t=initialRose.world.trail(i);
            const auto& f=r.layers[0].traces[i-1];
            expect(f.rgb==paletteRgb(b.ink,0) && f.width==b.style.width &&
                f.brightness==b.style.brightness && f.opacity==b.style.opacity &&
                f.samples.size()==t.size()+1,"freeze fixes actual pigment and stroke settings");
            for(std::size_t j=0;j<t.size();++j)expect(f.samples[j]==t[j],"freeze preserves full chronological geometry");
            expect(f.samples.back()==initialRose.world.relative(b.position),"freeze includes final live endpoint");
        }
        originalLayers=r.layers;
    });
    key(KEY_K);
    artExport([]{expect(lastPng==paletteControl,"global palette only changes backdrop, not frozen pigment");});
    key(KEY_I);inspect(Control::width,1);inspect(Control::swatch,2);
    artExport([]{expect(lastPng==paletteControl,"restyling live bodies cannot repaint frozen geometry");});
    save("11 Styled",[](const GardenRecord& r){
        expect(r.layers==originalLayers && r.selected==1 && r.world.bodies()[1].style.width>1.5 &&
               r.world.bodies()[1].ink==2,"body inspector affects live body, not print");
    });
    key(KEY_SPACE);for(int i=0;i<6;++i)frames.push_back({0,{},{},{},.1f});key(KEY_SPACE);
    artExport([]{expect(lastPng!=paletteControl,"new motion records above the frozen veil");movingArt=lastPng;});
    key(KEY_B,[]{expect(labeled("Change drawing frame?"),"frame switch requests ink decision");});
    frameChoice(FrameAction::cancel);
    artExport([]{expect(lastPng==movingArt,"cancel frame switch leaves both ink sets intact");});
    key(KEY_B);key(KEY_D);
    artExport([]{expect(lastPng==paletteControl,"discard switch drops only active strokes and keeps camera");});
    key(KEY_U);
    artExport([]{expect(lastPng==movingArt,"undo discarded frame restores live samples exactly");});
    key(KEY_B);frameChoice(FrameAction::freeze);
    artExport([]{expect(lastPng==movingArt,"freeze and switch preserves full displayed geometry");});
    save("12 Two",[](const GardenRecord& r){
        expect(r.layers.size()==2 && r.layers[0]==originalLayers[0] &&
               r.layers[1].reference==Reference::following && r.world.reference()==Reference::inertial &&
               r.center==initialRose.center && r.zoom==initialRose.zoom,"new frame shares existing drawing origin");
        freshLive(r.world);originalLayers=r.layers;
    });
    key(KEY_ONE);key(KEY_SPACE);key(KEY_K); // Pelagic live ink on original flower
    artExport([]{thirdArt=lastPng;});
    key(KEY_Z);layer(freeze,2);artExport([]{expect(lastPng==thirdArt,"second explicit freeze retains composite");});
    save("13 Three",[](const GardenRecord& r){
        expect(r.layers.size()==3 && r.layers[0]==originalLayers[0] && r.layers[1]==originalLayers[1] &&
               r.layers[2].reference==Reference::inertial,"preset preserves previous frozen layers");
        originalLayers=r.layers;
    });
    layer(visibility,3,2);artExport([]{expect(lastPng!=thirdArt,"hide a frozen layer changes actual pixels");});
    key(KEY_U);artExport([]{expect(lastPng==thirdArt,"undo visibility restores actual pixels");});
    layer(opacity,3,2,-1);artExport([]{expect(lastPng!=thirdArt,"layer opacity affects composite");});
    key(KEY_U);artExport([]{expect(lastPng==thirdArt,"undo opacity restores composite");});
    layer(lower,3,2);layer(lower,3,1);
    artExport([]{expect(lastPng!=thirdArt,"overlapping translucent layers have real order-dependent rendering");});
    save("14 Reordered",[](const GardenRecord& r){
        expect(r.layers==FrozenLayers{originalLayers[2],originalLayers[0],originalLayers[1]},"layer panel order persists");
    });
    key(KEY_U);layer(raise,3,1);artExport([]{expect(lastPng==thirdArt,"undo and raise restore exact stacking order");});
    layer(remove,3,0);artExport([]{expect(lastPng!=thirdArt,"delete changes composite");});
    key(KEY_U);artExport([]{expect(lastPng==thirdArt,"undo delete restores full image");});

    // The authored figure eight is another physically integrated trace set,
    // creating a central blue/copper engraving over the retained rose.
    key(KEY_THREE);key(KEY_SPACE);
    key(0,[]{
        auto img=LoadImageFromScreen();const auto p=scratch/"layers.png";
        expect(ExportImage(img,p.c_str()),"capture real layer panel screenshot");UnloadImage(img);
        deliver(p,"gravity-garden-5.2-layers.png");
    });
    artExport([]{compositionArt=lastPng;deliver(lastExport,"gravity-garden-5.2-linework.png");});
    save("02 Artwork",[](const GardenRecord& r){
        expect(r.layers==originalLayers && r.world.bodies().size()==3,"real figure eight remains live on frozen roses");
        finalComposition=r;
    });
    key(KEY_C);
    artExport([]{expect(lastPng==thirdArt,"clear affects active ink, not frozen plates");});
    key(KEY_U);artExport([]{expect(lastPng==compositionArt,"undo clear restores exact active recording");});
    key(KEY_N);
    artExport([]{expect(lastPng==thirdArt,"new blank plate retains frozen engravings");});
    save("18 Blank",[](const GardenRecord& r){
        expect(r.layers==originalLayers && r.world.bodies().empty(),"blank operation preserves all layers");
    });
    key(KEY_R);
    save("19 Rewind",[](const GardenRecord& r){expect(r.layers==originalLayers,"rewind affects active arrangement only");});
    loadRow(2);artExport([]{expect(lastPng==compositionArt,"restore named composition after clearing active world");});
    layer(freeze,3);artExport([]{expect(lastPng==compositionArt,"fourth freeze preserves composition");});
    key(KEY_TWO);key(KEY_SPACE);
    artExport([]{cappedArt=lastPng;});
    layer(freeze,4);key(0,[]{expect(labeled("Four frozen layers")||labeled("Layer limit"),"cap gives visible feedback");});
    artExport([]{expect(lastPng==cappedArt,"cap rejects freeze without data loss");});
    key(KEY_B);key(KEY_ENTER);key(KEY_ESCAPE);
    artExport([]{expect(lastPng==cappedArt,"cap cannot silently discard live ink during frame switch");});
    save("15 Capped",[](const GardenRecord& r){
        expect(r.layers.size()==maxFrozenLayers && r.world.trail(0).size()>1,"fifth attempted freeze retained active traces");
    });
    loadRow(2);artExport([]{expect(lastPng==compositionArt,"reload restores all layers and live geometry pixel-for-pixel");});
    save("16 Restored",[](const GardenRecord& r){
        expect(r.layers==finalComposition.layers && r.center==finalComposition.center && r.zoom==finalComposition.zoom &&
               r.palette==finalComposition.palette && r.paused,"archive includes complete frozen composition");
        sameWorld(r.world,finalComposition.world);
    });
    key(KEY_J);key(KEY_ONE);
    key(KEY_X,[]{readExport();expect(lastPng!=compositionArt,"challenge displays its own art");});
    key(KEY_J);
    click([]{for(int y=4;y<GetScreenHeight();y+=8)for(int x=4;x<GetScreenWidth();x+=8) {
        Vector2 p{static_cast<float>(x),static_cast<float>(y)};if(catalogHit(p,true)==-3)return p;
    }expect(false,"return to free garden missing");return Vector2{};});
    artExport([]{expect(lastPng==compositionArt,"return restores whole free-garden composition");});
    key(0,[]{SetWindowSize(860,600);glfwMakeContextCurrent(glfwGetCurrentContext());});key(0);
    layer(visibility,3,0);artExport();
    save("17 Compact",[](const GardenRecord& r){
        expect(r.layers.size()==3 && !r.layers[0].visible && r.layers[1]==finalComposition.layers[1] &&
               r.layers[2]==finalComposition.layers[2],"compact panel edits the right layer");
        sameWorld(r.world,finalComposition.world);
    });
}

void captureUi(std::string name) {
    auto img=LoadImageFromScreen();
    const auto p=scratch/"type.png";
    expect(img.width==GetRenderWidth()&&img.height==GetRenderHeight()&&ExportImage(img,p.c_str()),"capture real typography frame");
    UnloadImage(img);deliver(p,name.c_str());
}
void prepareTypography() {
    // The same paused, integrated world and archive fixture are used for both
    // generations of type. Different palettes and frames provide a legible
    // canvas behind the controls while stressing actual layer rows.
    GardenRecord fixture;
    fixture.world=specimen(2);
    fixture.world.setExposure(true);
    fixture.paused=true;fixture.study=2;fixture.originalStudy=2;
    fixture.selected=1;fixture.palette=2;
    fixture.zoom=.98;
    for(int plate=0;plate<4;++plate) {
        auto body=specimen(plate%2?0:1);
        body.setExposure(true);
        if(plate==1 || plate==3) {
            expect(body.setReference(Reference::following,0),"fixture follows authored body");
            for(int i=0;i<4300;++i)expect(body.step(),"integrate moving-frame ink");
        }
        auto layer=captureLayer(body,plate);
        expect(layer.has_value(),"fixture layer has visible paths");
        layer->opacity=plate%2?.42:.20;
        fixture.layers.push_back(std::move(*layer));
    }
    auto edit=fixture.world.bodies()[1];
    edit.style.customRgb=rose; edit.style.width=1.5;edit.style.brightness=1.25;edit.style.opacity=.8;
    expect(fixture.world.edit(1,edit),"fixture inspector values");
    expect(saveGarden(archiveDirectory(),"Asterism of four illuminated engravings",fixture).has_value(),"write shared typography fixture");
    // All three sizes exercise the actual controls and views, not a separate
    // shell renderer. The last size invokes the app's clamped 1.35 UI scale.
    for(const auto [w,h]:std::array<std::pair<int,int>,3>{{{860,600},{1280,800},{1920,1080}}}) {
        const auto size=std::format("{}x{}",w,h);
        key(0,[=]{
            if(IsWindowMaximized())RestoreWindow();
            SetWindowSize(w,h);glfwMakeContextCurrent(glfwGetCurrentContext());
        });key(0,[=]{expect(GetRenderWidth()==w && GetRenderHeight()==h,"requested native drawable resolution");});
        loadRow(0);
        key(0,[=]{
            expect(labeled("Body inspector"),"selected-body inspector shown");
            if(w==1280)captureUi("type-inspector-"+size+".png");
        });
        inspect(Control::hex);type("ABCDEF");key(KEY_ESCAPE);
        key(KEY_H,[]{expect(labeled("FIELD GUIDE"),"free garden field guide shown");});
        key(KEY_H);
        key(KEY_Z,[=]{
            expect(labeled("ACTIVE DRAWING"),"layer stack visible");
            if(w==1920)captureUi("type-layers-"+size+".png");
        });
        artExport([=]{deliver(lastExport,("art-"+size+".png").c_str());});
        key(KEY_B,[]{expect(labeled("Change drawing frame?"),"frame modal shown");});key(KEY_ESCAPE);
        key(KEY_Z);
        key(KEY_O,[]{expect(labeled("Garden archive"),"archive shown");});
        type(std::string(40,'W'));key(0);key(KEY_ESCAPE);
        key(KEY_J,[]{expect(labeled("Constellations"),"challenge catalog shown");});
        key(KEY_ONE);
        key(KEY_H,[]{expect(labeled("CONSTELLATION GUIDE"),"challenge guide shown");});key(KEY_H);
        key(KEY_J);click([]{for(int y=4;y<GetScreenHeight();y+=8)for(int x=4;x<GetScreenWidth();x+=8) {
            Vector2 p{static_cast<float>(x),static_cast<float>(y)};if(catalogHit(p,true)==-3)return p;
        }expect(false,"return to fixture missing");return Vector2{};});
    }
}

// Read-only snapshot of what the actual App supplies to its Score HUD.
// The linker wrapper only observes; it does not call private App methods.
struct ScoreObservation {
    Score score;
    ScorePlayer player;
    int selected=-1;
    std::size_t first{};
    std::optional<ScoreEvent> draft;
    bool playing=false;
    std::optional<ScoreField> inputField;
    std::string input,message;
    ScoreHud hud() const {
        return {score,player,selected,first,draft?&*draft:nullptr,playing,inputField,input,message.c_str()};
    }
};
std::optional<ScoreObservation> scoreView;
struct PrintObservation {int width,height;bool heads;std::string message;};
std::optional<PrintObservation> printView;
Tick soughtTick{};
std::vector<unsigned char> freeArt, roseArt, stoppedArt;
GardenRecord savedScore;
void sameScore(const Score& a,const Score& b) {
    expect(a.events==b.events && a.palette==b.palette && a.duration==b.duration,"same score schedule");
    sameWorld(a.initial,b.initial);
}
void sameReplay(const ScorePlayer& a,const ScorePlayer& b) {
    expect(a.tick()==b.tick() && a.palette()==b.palette() && a.recording()==b.recording() &&
        a.finished()==b.finished() && a.failed()==b.failed() &&
        std::ranges::equal(a.ids(),b.ids()) && std::ranges::equal(a.eventResults(),b.eventResults()) &&
        a.layers()==b.layers() && a.stoppedInk()==b.stoppedInk(),"native transport equals deterministic replay");
    sameWorld(a.world(),b.world());
}
void verifyReplay() {
    expect(scoreView.has_value(),"real Score HUD visible");
    ScorePlayer ref;
    expect(ref.seek(scoreView->score,scoreView->player.tick()),"rebuild independent reference replay");
    sameReplay(scoreView->player,ref);
}
Vector2 scorePoint(const std::function<bool(const ScoreHit&)>& match) {
    expect(scoreView.has_value(),"Score view before interaction");
    const auto hud=scoreView->hud();
    for(int y=3;y<GetScreenHeight();y+=6)for(int x=3;x<GetScreenWidth();x+=6) {
        Vector2 p{static_cast<float>(x),static_cast<float>(y)};
        if(match(scoreHit(p,hud)))return p;
    }
    expect(false,"Score control has no usable hit region");return {};
}
void scoreClick(ScoreControl control,int index=0,ScoreField field=ScoreField::time,int value=0) {
    click([=]{return scorePoint([=](const ScoreHit& hit){
        return hit.control==control && ((control!=ScoreControl::demo&&control!=ScoreControl::selectEvent)||hit.index==index) &&
            ((control!=ScoreControl::editField&&control!=ScoreControl::stepField)||hit.field==field) &&
            (control!=ScoreControl::stepField||hit.value==value);
    });});
}
void seekTo(Tick desired,Check after={}) {
    click([=]{
        const auto first=scorePoint([](const ScoreHit& h){return h.control==ScoreControl::seek;});
        const auto hud=scoreView->hud();
        auto best=first;auto distance=std::numeric_limits<Tick>::max();
        for(int x=0;x<GetScreenWidth();++x) {
            Vector2 p{static_cast<float>(x),first.y};
            const auto h=scoreHit(p,hud);
            if(h.control!=ScoreControl::seek)continue;
            const auto d=h.tick>desired?h.tick-desired:desired-h.tick;
            if(d<distance) {distance=d;best=p;soughtTick=h.tick;}
            if(!d)break;
        }
        expect(distance!=std::numeric_limits<Tick>::max(),"timeline has reachable strip");
        if(distance && desired==hud.score.duration) {
            // At fractional UI scales the final timeline coordinate may fall
            // between physical pixels. An authored end event can be selected
            // on its marker (or list row) to reach that exact final tick.
            for(std::size_t n=0;n<hud.score.events.size();++n)if(hud.score.events[n].tick==desired) {
                soughtTick=desired;
                return scorePoint([=](const ScoreHit& h){return h.control==ScoreControl::selectEvent && h.index==static_cast<int>(n);});
            }
        }
        return best;
    });
    key(0,[=]{
        expect(scoreView && scoreView->player.tick()==soughtTick,"timeline seek reaches intended simulated tick");
        verifyReplay();if(after)after();
    });
}
void scoreDraftField(ScoreField field,std::string text) {
    scoreClick(ScoreControl::editField,0,field);type(std::move(text));key(KEY_ENTER);
}
Vector2 printPoint(PrintControl wanted) {
    for(int y=3;y<GetScreenHeight();y+=6)for(int x=3;x<GetScreenWidth();x+=6) {
        const Vector2 p{static_cast<float>(x),static_cast<float>(y)};
        if(printHit(p)==wanted)return p;
    }
    expect(false,"print control missing");return {};
}
void printClick(PrintControl control) {click([=]{return printPoint(control);});}
void printField(PrintControl control,std::string text) {
    printClick(control);type(std::move(text));key(KEY_ENTER);
}
void printHeads(bool heads) {
    click([=]{
        expect(printView.has_value(),"print dialog open");
        return printView->heads==heads?Vector2{}:printPoint(PrintControl::toggleHeads);
    });
}
std::vector<unsigned char> sizedArt;
void expectSimilarArt(std::span<const unsigned char> a,std::span<const unsigned char> b) {
    // Render-texture MSAA may differ from window framebuffer MSAA. Compare
    // real visible raster occupancy and tolerate edge coverage differences.
    expect(a.size()==b.size() && a.size()%4==0,"same drawable-sized art buffers");
    const auto pixelCount=a.size()/4;std::size_t changed=0,paintedA=0,paintedB=0,overlap=0;
    for(std::size_t i=0;i<a.size();i+=4) {
        bool differs=false,foregroundA=false,foregroundB=false;
        for(std::size_t j=0;j<3;++j) {
            differs|=std::abs(int(a[i+j])-int(b[i+j]))>12;
            foregroundA|=std::abs(int(a[i+j])-int(a[j]))>12;
            foregroundB|=std::abs(int(b[i+j])-int(b[j]))>12;
        }
        changed+=differs;paintedA+=foregroundA;paintedB+=foregroundB;overlap+=foregroundA&&foregroundB;
    }
    const auto painted=std::min(paintedA,paintedB);
    expect(painted>pixelCount/500 && changed<pixelCount/25 && overlap*10>=painted*7,
        "print re-renders same composition and orientation with no UI (allow edge differences)");
}
void prepareScore() {
    original=specimen(0);
    key(0,[]{if(IsWindowMaximized())RestoreWindow();SetWindowSize(1280,800);glfwMakeContextCurrent(glfwGetCurrentContext());});key(0);
    key(KEY_SPACE);
    artExport([]{freeArt=lastPng;});
    key(KEY_Y);key(0,[]{
        expect(scoreView && scoreView->player.tick()==0,"enter separate Score studio");
        expect(std::ranges::equal(scoreView->score.initial.bodies(),original.bodies()),"new score derives from current garden");
        verifyReplay();
    });
    scoreClick(ScoreControl::demo,0);
    key(0,[]{sameScore(scoreView->score,demoScore(0));verifyReplay();});
    scoreClick(ScoreControl::nextPage);
    key(0,[]{expect(scoreView->first>0,"seventh authored event accessible on next page");});
    scoreClick(ScoreControl::selectEvent,6);
    key(0,[]{expect(scoreView->player.finished()&&scoreView->selected==6,"event row seeks to exact end marker");verifyReplay();});
    scoreClick(ScoreControl::prevPage);key(KEY_R);
    key(KEY_SPACE);for(int i=0;i<10;++i)frames.push_back({0,{},{},{},.1f});
    key(KEY_SPACE,[]{expect(scoreView->player.tick()>0 && !scoreView->playing,"play and pause advance real fixed ticks");verifyReplay();});
    key(KEY_R,[]{expect(scoreView->player.tick()==0 && !scoreView->playing,"restart returns paused to tick zero");verifyReplay();});
    seekTo(demoScore(0).duration,[]{
        expect(scoreView->player.finished() && scoreView->player.layers().size()==3,"rose demo finished with three plates");
    });
    scoreClick(ScoreControl::prevPage);key(0,[]{captureUi("gravity-garden-5.3-score.png");});
    artExport([]{roseArt=lastPng;deliver(lastExport,"gravity-garden-5.3-rose-window.png");});
    key(KEY_R);seekTo(demoScore(0).duration);
    artExport([]{expect(lastPng==roseArt,"restart and seek repeat exactly the same artwork");});
    save("01 Rose Window",[](const GardenRecord& r){
        expect(r.score && r.scoreTick==r.score->duration,"archive contains the score and final transport");
        sameScore(*r.score,demoScore(0));verifyReplay();
    });

    scoreClick(ScoreControl::demo,1);
    key(0,[]{sameScore(scoreView->score,demoScore(1));verifyReplay();});
    scoreClick(ScoreControl::selectEvent,4);scoreClick(ScoreControl::edit);
    key(0,[]{expect(scoreView->draft && scoreView->draft->kind==EventKind::impulse,"edit the scheduled comet impulse");
        captureUi("gravity-garden-5.3-event-editor.png");});
    scoreDraftField(ScoreField::time,"35");
    scoreDraftField(ScoreField::deltaX,"0.9");
    scoreClick(ScoreControl::apply);
    key(0,[]{
        const auto event=std::ranges::find(scoreView->score.events,EventKind::impulse,&ScoreEvent::kind);
        expect(event!=scoreView->score.events.end() && event->tick==35*240 && event->delta.x==.9,"event editor commits numeric time and impulse");
        verifyReplay();
    });
    seekTo(demoScore(1).duration);
    artExport();
    key(KEY_U,[]{sameScore(scoreView->score,demoScore(1));verifyReplay();});
    scoreClick(ScoreControl::selectEvent,4);key(KEY_DELETE);
    key(0,[]{expect(scoreView->score.events.size()==demoScore(1).events.size()-1,"delete selected scheduled event");verifyReplay();});
    key(KEY_U,[]{sameScore(scoreView->score,demoScore(1));verifyReplay();});
    key(KEY_R);scoreClick(ScoreControl::add);
    key(0,[]{expect(scoreView->draft && scoreView->draft->kind==EventKind::create,"add event opens editable create draft");});
    scoreClick(ScoreControl::stepField,0,ScoreField::mass,1);
    scoreDraftField(ScoreField::positionX,"12.5");
    scoreClick(ScoreControl::apply);
    key(0,[]{
        const auto created=std::ranges::find_if(scoreView->score.events,[](const auto& event){return event.kind==EventKind::create && event.tick==0;});
        expect(scoreView->score.events.size()==demoScore(1).events.size()+1 && created!=scoreView->score.events.end() &&
            created->initial.mass>1 && created->initial.position.x==12.5,"add a scheduled body with numeric and stepper edits");
        verifyReplay();
    });
    key(KEY_U,[]{sameScore(scoreView->score,demoScore(1));verifyReplay();});

    scoreClick(ScoreControl::demo,2);
    key(0,[]{sameScore(scoreView->score,demoScore(2));verifyReplay();});
    seekTo(20*240,[]{expect(!scoreView->player.recording() && scoreView->player.stoppedInk().has_value(),"record stop preserves immutable ink while physics advances");});
    artExport([]{stoppedArt=lastPng;});
    save("02 Silk Loom midpoint",[](const GardenRecord& r){
        expect(r.score && r.scoreTick==scoreView->player.tick(),"archive retains paused playhead");
        sameScore(*r.score,demoScore(2));savedScore=r;
    });
    seekTo(demoScore(2).duration,[]{expect(scoreView->player.finished() && scoreView->player.layers().size()==2,"Silk score finishes its two separate impressions");});
    artExport([]{deliver(lastExport,"gravity-garden-5.3-silk-loom.png");});
    loadRow(1);
    key(0,[]{
        expect(scoreView->player.tick()==savedScore.scoreTick && !scoreView->player.recording() && !scoreView->playing,"reopen paused score transport");
        sameScore(scoreView->score,*savedScore.score);verifyReplay();
    });
    artExport([]{expect(lastPng==stoppedArt,"reload restores exact stopped-ink render");});
    key(KEY_Y);artExport([]{expect(lastPng==freeArt,"leaving Score restores untouched free garden");});
    key(KEY_Y);key(0,[]{expect(scoreView->player.tick()==savedScore.scoreTick,"resume the suspended Score");verifyReplay();});
    artExport([]{expect(lastPng==stoppedArt,"resumed score has unchanged paused artwork");});
    key(KEY_Y);loadRow(1);
    key(0,[]{expect(scoreView->player.tick()==savedScore.scoreTick,"open named Score directly from the free archive");verifyReplay();});
    artExport([]{expect(lastPng==stoppedArt,"free archive opens same exact Score artwork");});

    scoreClick(ScoreControl::exportImage);
    printField(PrintControl::width,"8192");printField(PrintControl::height,"8192");
    printClick(PrintControl::save);key(0,[]{
        expect(printView && printView->message.find("16,777,216")!=std::string::npos,"out-of-budget print rejected visibly");
        std::size_t files=0;for(auto& file:fs::directory_iterator(archiveDirectory()/"exports")) if(file.path().extension()==".png")++files;
        expect(files==exports.size(),"invalid print did not generate an image");
    });
    printField(PrintControl::width,"1000");printField(PrintControl::height,"640");printHeads(false);
    key(0,[]{captureUi("gravity-garden-5.5-print-options.png");});
    printClick(PrintControl::save);key(0,[]{readExport(1000,640);sizedArt=lastPng;});
    key(0,[]{SetWindowSize(1000,640);glfwMakeContextCurrent(glfwGetCurrentContext());});key(0);
    artExport([]{expectSimilarArt(lastPng,sizedArt);});
    scoreClick(ScoreControl::exportImage);printClick(PrintControl::current);printHeads(true);
    printClick(PrintControl::save);key(0,[]{readExport(1000,640);expect(lastPng!=sizedArt,"print head option changes rendered image");});
    scoreClick(ScoreControl::exportImage);printClick(PrintControl::uhd);printHeads(false);
    printClick(PrintControl::save);key(0,[]{
        readExport(3840,2160);
        deliver(lastExport,"gravity-garden-5.5-print-4k.png");
        expect(scoreView->player.tick()==savedScore.scoreTick,"print never advances paused simulation");
    });
    key(KEY_F11,[]{
        auto* window=glfwGetCurrentContext();auto* monitor=glfwGetWindowMonitor(window);
        expect(monitor!=nullptr,"F11 enters actual fullscreen monitor mode");
        glfwMakeContextCurrent(window);
        const auto* mode=glfwGetVideoMode(monitor);
        int framebufferWidth{},framebufferHeight{},windowWidth{},windowHeight{};
        glfwGetFramebufferSize(window,&framebufferWidth,&framebufferHeight);glfwGetWindowSize(window,&windowWidth,&windowHeight);
        std::fprintf(stderr,"Fullscreen: mode %dx%d, window %dx%d, framebuffer %dx%d, raylib %dx%d\n",
            mode?mode->width:0,mode?mode->height:0,windowWidth,windowHeight,framebufferWidth,framebufferHeight,
            GetRenderWidth(),GetRenderHeight());
        expect(mode && framebufferWidth==mode->width && framebufferHeight==mode->height,"GLFW fullscreen uses monitor drawable");
        // GLFW 3.4 Null fitToMonitor updates native width/height but emits no
        // window-size event. Exercise raylib's registered callback with the
        // actual new size, as a real window backend would notify it.
        if(GetRenderWidth()!=framebufferWidth || GetRenderHeight()!=framebufferHeight) {
            expect(glfwGetPlatform()==GLFW_PLATFORM_NULL,"only Null misses fullscreen size notification");
            auto callback=glfwSetWindowSizeCallback(window,nullptr);
            expect(callback!=nullptr,"raylib registered window-size callback");
            glfwSetWindowSizeCallback(window,callback);callback(window,windowWidth,windowHeight);
        }
    });
    key(0,[]{
        int width{},height{};glfwGetFramebufferSize(glfwGetCurrentContext(),&width,&height);
        expect(GetRenderWidth()==width && GetRenderHeight()==height,"raylib fullscreen drawable follows monitor dimensions");
    });
    artExport();
    key(KEY_F11,[]{
        expect(glfwGetWindowMonitor(glfwGetCurrentContext())==nullptr,"F11 exits true fullscreen monitor mode");glfwMakeContextCurrent(glfwGetCurrentContext());
    });key(0,[]{expect(GetRenderWidth()==1000&&GetRenderHeight()==640,"windowed dimensions restored");});


    key(0,[]{SetWindowSize(860,600);glfwMakeContextCurrent(glfwGetCurrentContext());});key(0);
    scoreClick(ScoreControl::demo,0);seekTo(demoScore(0).duration);
    key(0,[]{expect(GetRenderWidth()==860 && GetRenderHeight()==600,"Score controls at minimum drawable");});
    artExport();
    key(0,[]{SetWindowSize(1920,1080);glfwMakeContextCurrent(glfwGetCurrentContext());});key(0);
    scoreClick(ScoreControl::demo,0);seekTo(demoScore(0).duration);
    scoreClick(ScoreControl::prevPage);key(0,[]{captureUi("gravity-garden-5.3-score-large.png");});
    artExport();
    key(KEY_N,[]{
        expect(scoreView && scoreView->score.events.empty() && scoreView->player.tick()==0 &&
            std::ranges::equal(scoreView->score.initial.bodies(),original.bodies()),"New score uses free-garden source again");
        verifyReplay();
    });
    scoreDraftField(ScoreField::duration,"10");
    key(0,[]{expect(scoreView->score.duration==10*240,"new score duration editable numerically");verifyReplay();});
}

void prepareStress() {
    GardenRecord record;
    record.world.setExposure(true);
    expect(record.world.add({{},Vec{.02,0},maxMass,0}),"stress star");
    for(std::size_t i=1;i<maxBodies;++i) {
        const double r=7.6+1.3*i, theta=2*std::numbers::pi*i/(maxBodies-1);
        const Vec radial{std::cos(theta),std::sin(theta)};
        const double speed=std::sqrt(gravity*maxMass*r*r/std::pow(r*r+softening*softening,1.5));
        expect(record.world.add({radial*r,Vec{-radial.y*speed+.02,radial.x*speed},minMass,
                                 static_cast<unsigned>(i%inkCount)}),"stress planet");
    }
    for(std::size_t i=0;i<longTrailCapacity*8+32;++i)expect(record.world.step(),"stress prelude remains finite");
    expect(record.world.trail(0).size()==longTrailCapacity,"live cap filled");
    for(std::size_t i=0;i<maxFrozenLayers;++i) {
        auto layer=captureLayer(record.world,static_cast<int>(i));
        expect(layer && layer->traces.size()==maxBodies,"fully populated frozen layer");
        record.layers.push_back(std::move(*layer));
    }
    record.paused=true;record.study=-1;
    expect(saveGarden(archiveDirectory(),"00 Stress",record).has_value(),"save bounded stress fixture");
    key(0,[]{if(IsWindowMaximized())RestoreWindow();SetWindowSize(1280,800);glfwMakeContextCurrent(glfwGetCurrentContext());});
    loadRow(0);key(KEY_A);
    for(int i=0;i<6;++i)key(0,[]{auto image=LoadImageFromScreen();expect(image.data,"max-layer full framebuffer read");UnloadImage(image);});
}

}

extern "C++" void realScoreHud(const ScoreHud&) asm("__real__ZN2gg12drawScoreHudERKNS_8ScoreHudE");
extern "C++" void wrapScoreHud(const ScoreHud&) asm("__wrap__ZN2gg12drawScoreHudERKNS_8ScoreHudE");
void wrapScoreHud(const ScoreHud& hud) {
    if(scenario=="score")scoreView=ScoreObservation{hud.score,hud.player,hud.selected,hud.first,
        hud.draft?std::optional<ScoreEvent>{*hud.draft}:std::nullopt,hud.playing,hud.inputField,
        std::string{hud.input},hud.message};
    realScoreHud(hud);
}
extern "C++" void realPrintHud(const PrintHud&) asm("__real__ZN2gg12drawPrintHudERKNS_8PrintHudE");
extern "C++" void wrapPrintHud(const PrintHud&) asm("__wrap__ZN2gg12drawPrintHudERKNS_8PrintHudE");
void wrapPrintHud(const PrintHud& hud) {
    if(scenario=="score")printView=PrintObservation{hud.width,hud.height,hud.heads,hud.message};
    realPrintHud(hud);
}

extern "C" int __real_glfwInit();
extern "C" int __wrap_glfwInit() {
    if(frames.empty()) {
        auto path=(fs::temp_directory_path()/"gravity-garden-atelier-XXXXXX").string();
        expect(mkdtemp(path.data())!=nullptr,"make isolated archive");scratch=path;
        expect(setenv("XDG_DATA_HOME",path.c_str(),1)==0,"use isolated archive");
        if(const auto* chosen=std::getenv("GARDEN_NATIVE_SCENARIO"))scenario=chosen;
        if(scenario=="score")prepareScore();
        else if(typography())prepareTypography();
        else if(scenario=="layers")prepareLayers();
        else if(scenario=="stress")prepareStress();
        else prepareAtelier();
        std::atexit([]{
            if(tick!=frames.size()) {
                std::fprintf(stderr,"Atelier terminated early at frame %zu/%zu.\n",tick,frames.size());
                std::_Exit(1);
            }
        });
    }
    glfwInitHint(GLFW_PLATFORM,GLFW_PLATFORM_NULL);return __real_glfwInit();
}
extern "C" bool __wrap_WindowShouldClose(){return tick>=frames.size();}
extern "C" bool __wrap_IsWindowFocused(){return true;}
extern "C" float __wrap_GetFrameTime(){return tick<frames.size()?frames[tick].elapsed:0.f;} // integrates only during explicit motion checks
extern "C" bool __wrap_IsKeyPressed(int k){return tick<frames.size() && frames[tick].key==k;}
extern "C" int __wrap_GetCharPressed(){
    if(tick>=frames.size() || character==frames[tick].text.size())return 0;
    return frames[tick].text[character++];
}
extern "C" Vector2 __wrap_GetMousePosition() {
    static std::size_t old=~std::size_t{};
    static Vector2 point{};
    if(old!=tick) {old=tick;point=tick<frames.size()&&frames[tick].mouse?frames[tick].mouse():Vector2{32,168};}
    return point;
}
extern "C" bool __wrap_IsMouseButtonPressed(int b){return b==0 && tick<frames.size() && bool(frames[tick].mouse);}
extern "C" void __real_DrawTextEx(Font,const char*,Vector2,float,float,Color);
extern "C" void __wrap_DrawTextEx(Font f,const char* s,Vector2 p,float h,float t,Color c) {
    labels.emplace_back(s);
    if(typography()) {
        const auto size=MeasureTextEx(f,s,h,t);
        // Body-ID annotations live in the moving artwork and can legitimately
        // overlap when physical points meet; inspect fixed UI layout only.
        if(scenario!="score" || textCamera)drawnText.push_back({s,displayRect({p.x,p.y,size.x,size.y}),++drawOrder});
        if(*s) {
            const float scale=textCamera?textCamera->zoom:1.f;
            const float native=h*scale;
            ++rasterDraws;
            if(f.baseSize==std::lround(native) && std::abs(native-std::round(native))<.01f
                && f.texture.id!=GetFontDefault().texture.id)++rasterMatches;
            const auto aligned=[](float x){return std::abs(x-std::round(x))<.01f;};
            if(scenario=="type"||scenario=="score")expect(aligned(p.x*scale)&&aligned(p.y*scale),"native text origin snaps to actual pixel grid");
        }
    }
    __real_DrawTextEx(f,s,p,h,t,c);
}
extern "C" void __real_BeginMode2D(Camera2D);
extern "C" void __wrap_BeginMode2D(Camera2D camera) {
    if(typography())textCamera=camera;
    __real_BeginMode2D(camera);
}
extern "C" void __real_EndMode2D();
extern "C" void __wrap_EndMode2D() {
    textCamera.reset();__real_EndMode2D();
}
extern "C" void __real_DrawRectangleLinesEx(Rectangle,float,Color);
extern "C" void __wrap_DrawRectangleLinesEx(Rectangle rect,float width,Color color) {
    if(typography())outlined.push_back({displayRect(rect),++drawOrder});
    __real_DrawRectangleLinesEx(rect,width,color);
}
extern "C" void __real_EndDrawing();
extern "C" void __wrap_EndDrawing(){
    static auto previous=std::chrono::steady_clock::now();
    __real_EndDrawing();
    if(tick>=frames.size())return;
    if(typography())typographyLayout();
    if(frames[tick].after) frames[tick].after();
    if(scenario=="stress" && tick>=5) {
        const auto now=std::chrono::steady_clock::now();
        std::printf("Stress frame %zu (including framebuffer read): %.1f ms\n",tick,
            std::chrono::duration<double,std::milli>(now-previous).count());
    }
    previous=std::chrono::steady_clock::now();
    ++tick;character=0;labels.clear();drawnText.clear();outlined.clear();drawOrder=0;
    if(tick==frames.size()) {
        if(typography()) {
            std::printf("Typography: %zu distinct measured layout warnings.\n",typographyWarnings.size());
            std::printf("Typography: %zu/%zu text draws use native-size glyph atlases.\n",rasterMatches,rasterDraws);
            if(scenario=="type"||scenario=="score") {
                expect(typographyWarnings.empty(),"some measured text bounds overlap or exceed controls");
                expect(rasterDraws>0 && rasterMatches==rasterDraws,"each actual text draw uses a native-size, non-fallback glyph atlas");
            }
        }
        std::printf("%s: %zu native frames, %u clean PNGs, all assertions passed.\n",scenario.c_str(),tick,exportsRead);
        fs::remove_all(scratch); // only our mkdtemp test directory
    }
}
