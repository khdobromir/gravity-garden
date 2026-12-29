// Optional Linux native regression. The executable starts at the real desktop
// main(); only input/time and the window backend are substituted by the linker.
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "archive.hpp"
#include "canvas.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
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
fs::path scratch;
std::vector<std::string> labels;
World original;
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
std::vector<unsigned char> pixels(Image image) {
    expect(image.data && image.width==1280 && image.height==800,"read full native drawable");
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
fs::path readExport() {
    fs::path fresh;
    for(const auto& item:fs::directory_iterator(archiveDirectory()/"exports")) {
        if(item.path().extension()==".png" && exports.insert(item.path()).second) {
            expect(fresh.empty(),"one new export per X press");fresh=item.path();
        }
    }
    expect(!fresh.empty(),"X created a real PNG");
    lastPng=pixels(LoadImage(fresh.c_str()));++exportsRead;return fresh;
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
void prepare() {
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
    key(KEY_I);key(KEY_G);inspect(Control::showTrail);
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
}

extern "C" int __real_glfwInit();
extern "C" int __wrap_glfwInit() {
    if(frames.empty()) {
        auto path=(fs::temp_directory_path()/"gravity-garden-atelier-XXXXXX").string();
        expect(mkdtemp(path.data())!=nullptr,"make isolated archive");scratch=path;
        expect(setenv("XDG_DATA_HOME",path.c_str(),1)==0,"use isolated archive");
        prepare();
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
    labels.emplace_back(s);__real_DrawTextEx(f,s,p,h,t,c);
}
extern "C" void __real_EndDrawing();
extern "C" void __wrap_EndDrawing(){
    __real_EndDrawing();
    if(tick>=frames.size())return;
    if(frames[tick].after) frames[tick].after();
    ++tick;character=0;labels.clear();
    if(tick==frames.size()) {
        std::printf("Atelier: %zu native frames, %u clean PNGs, all assertions passed.\n",tick,exportsRead);
        fs::remove_all(scratch); // only our mkdtemp test directory
    }
}
