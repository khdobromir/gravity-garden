#include "archive.hpp"
#include <bit>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <string_view>

namespace fs=std::filesystem;
using namespace gg;
namespace {
void require(bool ok,std::string_view reason) {
    if(!ok){std::cerr<<"FAILED: "<<reason<<'\n';std::exit(1);}
}
struct Sandbox {
    fs::path path;
    Sandbox() {
        const auto token=std::chrono::steady_clock::now().time_since_epoch().count();
        for(unsigned i=0;i<32;++i) {
            path=fs::temp_directory_path()/("gravity-garden-archive-test-"+std::to_string(token)+"-"+std::to_string(i));
            if(fs::create_directory(path)) return;
        }
        require(false,"create unique test directory");
    }
    ~Sandbox(){std::error_code ec;fs::remove_all(path,ec);}
};
void writeFixture(const fs::path& path,std::string_view contents) {
    std::ofstream out(path,std::ios::binary);out.write(contents.data(),static_cast<std::streamsize>(contents.size()));out.close();
    require(static_cast<bool>(out),"write fixture");
}
std::string readFixture(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    require(static_cast<bool>(in),"read fixture");
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
void sameWorld(const World& a,const World& b) {
    require(std::ranges::equal(a.bodies(),b.bodies()),"all body fields roundtrip exactly");
    require(a.reference()==b.reference()&&a.followed()==b.followed()&&a.longExposure()==b.longExposure()&&a.phase()==b.phase(),"world frame/exposure/sample phase roundtrip");
    for(std::size_t i=0;i<a.bodies().size();++i) {
        const auto& ta=a.trail(i);const auto& tb=b.trail(i);
        require(ta.capacity()==tb.capacity()&&ta.size()==tb.size(),"trail capacity and count roundtrip");
        for(std::size_t j=0;j<ta.size();++j) require(ta[j]==tb[j],"chronological trail samples roundtrip exactly");
    }
}
GardenRecord populated() {
    GardenRecord r;
    const double m=45,sep=14;
    const auto v=std::sqrt(gravity*m*sep*sep/(2*std::pow(sep*sep+softening*softening,1.5)));
    require(r.world.add({{-sep/2,0},{0,-v},m,0}),"binary start body 0");
    require(r.world.add({{sep/2,0},{0,v},m,1}),"binary start body 1");
    require(r.world.restyle(0,0,{0x000000,3,.25,0,true,false}),"baseline keeps black distinct from palette ink");
    r.baseline.emplace(r.world.bodies().begin(),r.world.bodies().end());
    require(r.world.restyle(0,2,{0xd7b5ca,.6,1.37,.43,false,true}),"custom ink in current snapshot");
    require(r.world.restyle(1,1,{std::nullopt,.5,2,1,true,false}),"hidden trail follows palette without losing history");
    r.world.setExposure(true);r.world.setReference(Reference::following,1);
    for(std::size_t i=0;i<(longTrailCapacity+15)*8+3;++i) require(r.world.step(),"advance wrapping long trace");
    require(r.world.phase()==3&&r.world.trail(0).size()==longTrailCapacity,"wrap history and nonzero sample phase");
    r.study=-1;r.originalStudy=3;r.selected=1;r.rate=4;r.palette=2;
    r.center={-12.345678912345,0.000000000022222222};r.zoom=.647120912345;r.plantMass=22.56789;r.nextInk=5;r.paused=true;
    return r;
}
void roundtrip(const fs::path& dir) {
    auto r=populated();
    auto path=saveGarden(dir,"My Garden",r);
    require(path.has_value(),path?"":path.error());
    require(path->filename()=="my garden.garden","canonical case-safe file path");
    require(fs::file_size(*path)<maxArchiveBytes,"long exposure archive below size cap");
    auto loaded=loadGarden(dir,"MY GARDEN");
    require(loaded.has_value(),loaded?"":loaded.error());
    sameWorld(r.world,loaded->world);
    require(r.baseline==loaded->baseline&&r.center==loaded->center&&r.zoom==loaded->zoom&&r.study==loaded->study&&
        r.originalStudy==loaded->originalStudy&&r.selected==loaded->selected&&r.rate==loaded->rate&&r.palette==loaded->palette&&
        r.plantMass==loaded->plantMass&&r.nextInk==loaded->nextInk&&r.paused==loaded->paused,"all editor metadata roundtrip exactly");
    // Restoring the ring in chronological order must not alter future append
    // timing, ring wrap, reference origin or integration results.
    for(int tick=0;tick<45;++tick) {
        require(r.world.step()&&loaded->world.step(),"original and restored integrators remain finite");
        sameWorld(r.world,loaded->world);
    }
    const auto before=readFixture(*path);
    require(before.starts_with("GRAVITY_GARDEN 2\n"),"new archives identify their format");
    require(!saveGarden(dir,"my garden",GardenRecord{}),"case-insensitive collision never overwrites");
    require(readFixture(*path)==before,"existing file unchanged after duplicate save");
    GardenRecord empty;empty.study=-1;empty.baseline.emplace();empty.world.setReference(Reference::barycentric);
    require(saveGarden(dir,"A Blank",empty).has_value(),"save empty garden and present empty baseline");
    auto blank=loadGarden(dir,"A Blank");
    require(blank&&blank->world.bodies().empty()&&blank->baseline&&blank->baseline->empty(),"empty checkpoint distinct from absent checkpoint");
    GardenRecord tiny;tiny.world.add({{std::numeric_limits<double>::denorm_min(),-0.0},{},1,2});
    require(saveGarden(dir,"Tiny",tiny).has_value(),"encode smallest finite subnormal");
    auto denorm=loadGarden(dir,"Tiny");
    require(denorm.has_value(),denorm?"":denorm.error());
    const auto p=denorm->world.bodies()[0].position;
    require(p.x==std::numeric_limits<double>::denorm_min()&&std::signbit(p.y),"finite subnormal and signed zero roundtrip");
    require(!denorm->baseline,"absent checkpoint remains absent");
    auto names=listGardens(dir);
    require(names&&*names==std::vector<std::string>{"A Blank","My Garden","Tiny"},"list sorted display names");
    std::cout<<"Roundtrip: "<<before.size()<<" bytes, two wrapped long-exposure trails; 45 subsequent ticks matched exactly\n";
}
void styleVersions(const fs::path& dir) {
    fs::create_directory(dir);
    // Handwritten v1 input, independent of the current writer. Live ink and
    // rewind ink intentionally differ to catch a parser copying one to both.
    const std::string v1="GRAVITY_GARDEN 1\nNAME \"Legacy\"\nVIEW 0 0 1 -1 0 0 2 2 1 1 1\n"
        "WORLD 2 0 0 5 1\nBODY 2 -3 1 -1 1 5\nTRAIL 2\n0 0\n0 0\n"
        "BASELINE 1\nBODY -1 2 -2 1 3 2\nEND\n";
    const auto path=dir/"legacy.garden";writeFixture(path,v1);
    auto legacy=loadGarden(dir,"Legacy");
    require(legacy && legacy->world.bodies().size()==1 && legacy->baseline && legacy->baseline->size()==1,
            "legacy current and checkpoint bodies load");
    require(legacy->world.bodies()[0]==Body{{2,-3},{1,-1},1,5,{}} &&
            legacy->baseline->at(0)==Body{{-1,2},{-2,1},3,2,{}} &&
            legacy->world.followed()==0 && legacy->world.phase()==5 && legacy->world.trail(0).size()==2,
            "legacy palette slots keep default width, brightness, opacity and visibility in both snapshots");
    require(saveGarden(dir,"Modern",*legacy).has_value(),"legacy record can be resaved as v2");
    auto modern=loadGarden(dir,"Modern");require(modern.has_value(),"upgraded archive opens");
    sameWorld(modern->world,legacy->world);
    require(modern->baseline==legacy->baseline,"upgraded checkpoint equals legacy checkpoint");
    const auto names=listGardens(dir);
    require(names && *names==std::vector<std::string>{"Legacy","Modern"},"catalogue lists both versions");

    auto bytes=readFixture(dir/"modern.garden");
    const std::string normal="STYLE -1 1 1 1 1 1";
    require(bytes.find(normal)!=bytes.rfind(normal) && bytes.rfind(normal)!=std::string::npos,"separate live/checkpoint styles written");
    for(auto offset:{bytes.find(normal),bytes.rfind(normal)}) {
        for(auto replacement:{"", "STYL 0 1 1 1 1 1", "STYLE -2 1 1 1 1 1","STYLE 16777216 1 1 1 1 1",
                              "STYLE 0 3.01 1 1 1 1","STYLE -1 1 .24 1 1 1","STYLE -1 1 nan 1 1 1",
                              "STYLE -1 1 1 1.01 1 1","STYLE -1 1 1 1 2 1","STYLE -1 1 1 1 1 -1"}) {
            auto bad=bytes;bad.replace(offset,normal.size(),replacement);
            writeFixture(dir/"modern.garden",bad);require(!loadGarden(dir,"Modern"),"invalid or missing v2 style rejected");
        }
    }
    legacy->baseline->at(0).style.width=0;
    require(!saveGarden(dir,"Invalid",*legacy) && !fs::exists(dir/"invalid.garden"),"invalid in-memory checkpoint style cannot be published");
}
void malformed(const fs::path& dir) {
    const std::string valid="GRAVITY_GARDEN 1\nNAME \"Broken\"\nVIEW 0 0 1 -1 0 0 2 0 1 1 1\nWORLD 0 -1 0 0 1\nBODY 0 0 0 0 1 0\nTRAIL 1\n0 0\nBASELINE -1\nEND\n";
    const auto path=dir/"broken.garden";
    writeFixture(path,valid);require(loadGarden(dir,"Broken").has_value(),"well-formed fixture recognized");
    auto altered=[&](std::string_view from,std::string_view to) {
        auto text=valid;const auto where=text.find(from);require(where!=std::string::npos,"fixture target exists");text.replace(where,from.size(),to);return text;
    };
    const std::vector<std::string> bad{
        altered("GRAVITY_GARDEN 1","GRAVITY_GARDEN 99"),
        altered("NAME \"Broken\"","NAME \"Other\""),
        altered("VIEW 0 0 1","VIEW nan 0 1"),
        altered("VIEW 0 0 1","VIEW 0 0 0"),
        altered("VIEW 0 0 1","VIEW 1e300 0 1"),
        altered("-1 0 0 2 0 1 1 1","-1 0 99 2 0 1 1 1"),
        altered("-1 0 0 2 0 1 1 1","-1 0 0 2 99 1 1 1"),
        altered("-1 0 0 2 0 1 1 1","-1 0 0 2 0 1 1 2"),
        altered("WORLD 0 -1 0 0 1","WORLD 2 1 0 0 1"),
        altered("WORLD 0 -1 0 0 1","WORLD 7 -1 0 0 1"),
        altered("WORLD 0 -1 0 0 1","WORLD 0 -1 0 8 1"),
        altered("WORLD 0 -1 0 0 1","WORLD 0 -1 0 0 25"),
        altered("BODY 0 0 0 0 1 0","BODY 0 0 0 0 -1 0"),
        altered("BODY 0 0 0 0 1 0","BODY 0 0 0 0 1 100"),
        altered("TRAIL 1","TRAIL 0"),altered("TRAIL 1","TRAIL 961"),
        altered("TRAIL 1\n0 0","TRAIL 1\n1e100 0"),
        altered("BASELINE -1","BASELINE 999"),
        valid.substr(0,valid.size()-3),valid+"junk\n"};
    for(const auto& text:bad) {writeFixture(path,text);require(!loadGarden(dir,"Broken"),"invalid archive rejected");}
    writeFixture(path,valid.substr(0,valid.size()-3));
    auto headerOnly=listGardens(dir);
    require(headerOnly&&headerOnly->size()==4,"catalogue reads header only, deferring body validation to load");
    require(!loadGarden(dir,"Broken"),"listed garden with corrupt body still rejected on load");
    writeFixture(path,valid);fs::resize_file(path,maxArchiveBytes+1);
    require(!loadGarden(dir,"Broken"),"oversize archive rejected before parsing");
    require(!loadGarden(dir,"Missing"),"missing file reported");
    auto names=listGardens(dir);require(names&&names->size()==3,"invalid/oversize file excluded from listing");
    GardenRecord invalid;invalid.palette=99;
    require(!saveGarden(dir,"Invalid",invalid)&&!fs::exists(dir/"invalid.garden"),"invalid in-memory editor data rejected before writing");
    invalid.palette=0;invalid.world.add({{1e300,0},{},1,0});
    require(!saveGarden(dir,"Invalid",invalid),"unsupported extreme finite coordinates rejected");
}
void namesAndPublication(const fs::path& dir) {
    GardenRecord empty;
    constexpr std::array invalid{"",".","..","../x","a/b","a\\b","Con","PRN","aUx","NUL","COM1","lPt9","a "," a","a.b","a:b","a\t","aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
    for(auto name:invalid) require(!saveGarden(dir,name,empty)&&!loadGarden(dir,name),"unsafe name rejected");
    require(!listGardens({})&&!saveGarden({},"Safe",empty)&&!loadGarden({},"Safe"),"missing data directory reported");
    auto listed=listGardens(dir/"not-created");require(listed&&listed->empty(),"missing directory lists no gardens");
    const auto many=dir/"many";fs::create_directory(many);
    for(int i=0;i<513;++i) {
        const auto name="garden-"+std::to_string(i);
        writeFixture(many/(name+".garden"),"GRAVITY_GARDEN 1\nNAME \""+name+"\"\nVIEW ");
    }
    require(!listGardens(many),"catalogue count cap enforced");
    const std::array<char,5> bytes{'\0','\x11','P','N','G'};
    const auto png=dir/"exports"/"plate.png";
    auto written=writeNewFile(png,bytes);require(written&&*written==png,"binary publication creates parent directory");
    require(readFixture(png)==std::string(bytes.begin(),bytes.end()),"binary contents preserved exactly");
    require(!writeNewFile(png,std::span<const char>{})&&readFixture(png)==std::string(bytes.begin(),bytes.end()),"binary publication never clobbers");
    std::error_code ec;
    fs::create_symlink(dir/"my garden.garden",dir/"linked.garden",ec);
    if(!ec) {
        require(!loadGarden(dir,"Linked"),"symlink garden not opened");
        require(!saveGarden(dir,"Linked",empty),"symlink destination not overwritten");
    }
    for(const auto& entry:fs::directory_iterator(dir))
        require(!entry.path().filename().string().starts_with(".gg-write-"),"no staging files left behind");
}
void trailRestoreValidation() {
    World world;world.add({{}, {},1,0});
    const auto original=world.trail(0)[0];
    require(!world.restoreTrails(8,{}),"invalid phase refused");
    require(!world.restoreTrails(1,{}),"invalid trail count refused");
    std::vector<Trail> empty{Trail{}};
    require(!world.restoreTrails(1,empty),"empty body trail refused");
    empty[0].append({std::numeric_limits<double>::infinity(),0});
    require(!world.restoreTrails(1,std::move(empty)),"nonfinite trail refused");
    require(world.phase()==0&&world.trail(0).size()==1&&world.trail(0)[0]==original,"failed restore leaves original history unchanged");
}
}
int main() {
    Sandbox sandbox;
    const auto dir=sandbox.path/"gardens";
    roundtrip(dir);styleVersions(dir/"versions");malformed(dir);namesAndPublication(dir);trailRestoreValidation();
    std::cout<<"passed: exact styled archive roundtrip, v1 compatibility, continuation, malformed and oversized files, safe paths, sorted listing, no-clobber saves/exports and atomic trail validation\n";
}
