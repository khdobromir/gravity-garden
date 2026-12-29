#include "archive.hpp"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <system_error>

namespace gg {
namespace {
namespace fs=std::filesystem;
constexpr auto extension=".garden";
constexpr int formatVersion=4;
constexpr double coordinateLimit=1e12;
constexpr double minZoom=.015,maxZoom=18;
constexpr int paletteCount=4,rateCount=5;
std::string canonical(std::string_view s) {
    std::string result(s);
    for(auto& c:result) if(c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a');
    return result;
}
bool safeName(std::string_view name) {
    if(name.empty()||name.size()>40||name.front()==' '||name.back()==' ') return false;
    for(char c:name) if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c==' '||c=='_'||c=='-')) return false;
    const auto lower=canonical(name);
    if(lower=="con"||lower=="prn"||lower=="aux"||lower=="nul") return false;
    if(lower.size()==4 && (lower.starts_with("com")||lower.starts_with("lpt")) && lower.back()>='0' && lower.back()<='9') return false;
    return true;
}
constexpr const char* invalidName="Use 1-40 letters, digits, spaces, _ or -; no edge spaces or reserved names";
fs::path location(const fs::path& directory,std::string_view name) {return directory/(canonical(name)+extension);}
bool bounded(double value,double low,double high) {return std::isfinite(value)&&value>=low&&value<=high;}
bool validVector(Vec v) {return bounded(v.x,-coordinateLimit,coordinateLimit)&&bounded(v.y,-coordinateLimit,coordinateLimit);}
bool validBody(const Body& body) {
    return validVector(body.position)&&validVector(body.velocity)&&bounded(body.mass,minMass,maxMass)&&body.ink<inkCount&&body.style.valid();
}
bool validRecord(const GardenRecord& r) {
    const auto bodies=r.world.bodies();
    if(!validVector(r.center)||!bounded(r.zoom,minZoom,maxZoom)||
       r.study< -1||r.study>=static_cast<int>(titles.size())||r.originalStudy<0||r.originalStudy>=static_cast<int>(titles.size())||
       r.selected< -1||r.selected>=static_cast<int>(bodies.size())||r.rate<0||r.rate>=rateCount||r.palette<0||r.palette>=paletteCount||
       !bounded(r.plantMass,minMass,maxMass)||r.nextInk<1||r.nextInk>5||bodies.size()>maxBodies||r.world.phase()>=8) return false;
    if(r.world.reference()==Reference::following) {
        if(!r.world.followed()||*r.world.followed()>=bodies.size()) return false;
    } else if((r.world.reference()!=Reference::inertial&&r.world.reference()!=Reference::barycentric)||r.world.followed()) return false;
    const auto cap=r.world.longExposure()?longTrailCapacity:trailCapacity;
    for(std::size_t i=0;i<bodies.size();++i) {
        if(!validBody(bodies[i])) return false;
        const auto& trace=r.world.trail(i);
        if(!trace.size()||trace.size()>cap||trace.capacity()!=cap) return false;
        for(std::size_t j=0;j<trace.size();++j) if(!validVector(trace[j])) return false;
    }
    if(r.baseline) {
        if(r.baseline->size()>maxBodies) return false;
        for(const auto& b:*r.baseline) if(!validBody(b)) return false;
    }
    if(r.layers.size()>maxFrozenLayers) return false;
    for(const auto& layer:r.layers) {
        if(!validLayer(layer)) return false;
        for(const auto& trace:layer.traces)
            if(!std::ranges::all_of(trace.samples,validVector)) return false;
    }
    return r.score ? r.scoreTick<=r.score->duration && validScore(*r.score) : r.scoreTick==0;
}
void writeStyle(std::ostream& out,const BodyStyle& s) {
    out<<"STYLE "<<(s.customRgb?static_cast<int>(*s.customRgb):-1)<<' '<<s.width<<' '<<s.brightness<<' '<<s.opacity<<' '
       <<static_cast<int>(s.showBody)<<' '<<static_cast<int>(s.showTrail)<<'\n';
}
void writeBody(std::ostream& out,const Body& b) {
    out<<"BODY "<<b.position.x<<' '<<b.position.y<<' '<<b.velocity.x<<' '<<b.velocity.y<<' '<<b.mass<<' '<<b.ink<<'\n';
    writeStyle(out,b.style);
}

// Stable textual event tags, independent of the C++ enum's numeric values.
// Only the payload used by the event is part of the archive.
void writeEvent(std::ostream& out,const ScoreEvent& e) {
    out<<"EVENT "<<e.tick<<' '<<e.order<<' ';
    switch(e.kind) {
    case EventKind::create: out<<"CREATE "<<e.body<<'\n';writeBody(out,e.initial);return;
    case EventKind::mass: out<<"MASS "<<e.body<<' '<<e.mass;break;
    case EventKind::impulse: out<<"IMPULSE "<<e.body<<' '<<e.delta.x<<' '<<e.delta.y;break;
    case EventKind::remove: out<<"REMOVE "<<e.body;break;
    case EventKind::recordStart: out<<"RECORD_START";break;
    case EventKind::recordStop: out<<"RECORD_STOP";break;
    case EventKind::frame: out<<"FRAME "<<static_cast<int>(e.reference)<<' '<<e.body;break;
    case EventKind::style: out<<"INK "<<e.body<<' '<<e.ink<<'\n';writeStyle(out,e.style);return;
    case EventKind::freeze: out<<"FREEZE";break;
    case EventKind::palette: out<<"PALETTE "<<e.palette;break;
    }
    out<<'\n';
}
void writeScore(std::ostream& out,const GardenRecord& record) {
    if(!record.score) {out<<"SCORE 0\n";return;}
    const auto& s=*record.score;
    const auto& w=s.initial;
    // The transport always resets to a fresh trace. Storing initial motion,
    // frame, optics and the schedule fully specifies even a stopped take.
    out<<"SCORE 1 "<<record.scoreTick<<' '<<s.duration<<' '<<s.palette<<' '
       <<static_cast<int>(w.reference())<<' '<<(w.followed()?static_cast<int>(*w.followed()):-1)<<' '
       <<static_cast<int>(w.longExposure())<<' '<<w.bodies().size()<<' '<<s.events.size()<<'\n';
    for(const auto& body:w.bodies()) writeBody(out,body);
    for(const auto& event:s.events) writeEvent(out,event);
}
void write(std::ostream& out,std::string_view name,const GardenRecord& r) {
    out.imbue(std::locale::classic());
    out<<std::setprecision(std::numeric_limits<double>::max_digits10);
    out<<"GRAVITY_GARDEN "<<formatVersion<<"\nNAME "<<std::quoted(std::string(name))<<'\n';
    out<<"VIEW "<<r.center.x<<' '<<r.center.y<<' '<<r.zoom<<' '<<r.study<<' '<<r.originalStudy<<' '<<r.selected<<' '
       <<r.rate<<' '<<r.palette<<' '<<r.plantMass<<' '<<r.nextInk<<' '<<static_cast<int>(r.paused)<<'\n';
    const auto& w=r.world;
    const int followed=w.followed()?static_cast<int>(*w.followed()):-1;
    out<<"WORLD "<<static_cast<int>(w.reference())<<' '<<followed<<' '<<static_cast<int>(w.longExposure())<<' '
       <<w.phase()<<' '<<w.bodies().size()<<'\n';
    for(std::size_t i=0;i<w.bodies().size();++i) {
        writeBody(out,w.bodies()[i]);
        const auto& trace=w.trail(i);out<<"TRAIL "<<trace.size()<<'\n';
        for(std::size_t j=0;j<trace.size();++j) {auto p=trace[j];out<<p.x<<' '<<p.y<<'\n';}
    }
    out<<"BASELINE "<<(r.baseline?static_cast<int>(r.baseline->size()):-1)<<'\n';
    if(r.baseline) for(const auto& b:*r.baseline) writeBody(out,b);
    out<<"LAYERS "<<r.layers.size()<<'\n';
    for(const auto& layer:r.layers) {
        out<<"LAYER "<<static_cast<int>(layer.longExposure)<<' '<<static_cast<int>(layer.reference)<<' '
           <<static_cast<int>(layer.visible)<<' '<<layer.opacity<<' '<<layer.traces.size()<<'\n';
        for(const auto& trace:layer.traces) {
            out<<"STROKE "<<trace.rgb<<' '<<trace.width<<' '<<trace.brightness<<' '<<trace.opacity<<' '<<trace.samples.size()<<'\n';
            for(const auto point:trace.samples) out<<point.x<<' '<<point.y<<'\n';
        }
    }
    writeScore(out,r);
    out<<"END\n";
}
bool tag(std::istream& in,std::string_view expected) {
    // Tags cannot be arbitrarily large, even within the archive byte limit.
    std::string value;in>>std::setw(32)>>value;
    return in&&value==expected;
}
// The formatted unsigned extractor accepts negative spellings modulo 2^N.
// Stable IDs/order keys must not be silently reinterpreted in this way.
bool readU32(std::istream& in,std::uint32_t& result) {
    std::int64_t n;
    if(!(in>>n) || n<0 || n>std::numeric_limits<std::uint32_t>::max()) return false;
    result=static_cast<std::uint32_t>(n);
    return true;
}
bool readStyle(std::istream& in,BodyStyle& style) {
    int rgb=-1,showBody=0,showTrail=0;
    if(!tag(in,"STYLE") || !(in>>rgb>>style.width>>style.brightness>>style.opacity>>showBody>>showTrail)
       || rgb< -1 || rgb>static_cast<int>(BodyStyle::maxRgb)
       || (showBody!=0 && showBody!=1) || (showTrail!=0 && showTrail!=1)) return false;
    style.customRgb=rgb>=0?std::optional{static_cast<unsigned>(rgb)}:std::nullopt;
    style.showBody=showBody!=0; style.showTrail=showTrail!=0;
    return style.valid();
}
bool readBody(std::istream& in,Body& b,int version) {
    int ink;
    if(!tag(in,"BODY") || !(in>>b.position.x>>b.position.y>>b.velocity.x>>b.velocity.y>>b.mass>>ink)
       || ink<0 || ink>=static_cast<int>(inkCount)) return false;
    b.ink=static_cast<unsigned>(ink);
    b.style={}; // v1 only stored the palette slot.
    return (version<2 || readStyle(in,b.style)) && validBody(b);
}
bool readEvent(std::istream& in,ScoreEvent& e) {
    std::string kind;
    if(!tag(in,"EVENT") || !readU32(in,e.tick) || !readU32(in,e.order) || !(in>>std::setw(20)>>kind)) return false;
    if(kind=="CREATE") {
        e.kind=EventKind::create;return readU32(in,e.body) && readBody(in,e.initial,formatVersion);
    }
    if(kind=="MASS") {
        e.kind=EventKind::mass;return readU32(in,e.body) && (in>>e.mass);
    }
    if(kind=="IMPULSE") {
        e.kind=EventKind::impulse;return readU32(in,e.body) && (in>>e.delta.x>>e.delta.y) && validVector(e.delta);
    }
    if(kind=="REMOVE") {e.kind=EventKind::remove;return readU32(in,e.body);}
    if(kind=="RECORD_START") {e.kind=EventKind::recordStart;return true;}
    if(kind=="RECORD_STOP") {e.kind=EventKind::recordStop;return true;}
    if(kind=="FRAME") {
        int reference;
        if(!(in>>reference) || reference<0 || reference>2 || !readU32(in,e.body)) return false;
        e.kind=EventKind::frame;e.reference=static_cast<Reference>(reference);return true;
    }
    if(kind=="INK") {
        int ink;
        if(!readU32(in,e.body) || !(in>>ink) || ink<0 || ink>=static_cast<int>(inkCount)) return false;
        e.kind=EventKind::style;e.ink=static_cast<unsigned>(ink);return readStyle(in,e.style);
    }
    if(kind=="FREEZE") {e.kind=EventKind::freeze;return true;}
    if(kind=="PALETTE") {e.kind=EventKind::palette;return static_cast<bool>(in>>e.palette);}
    return false;
}
bool readScore(std::istream& in,GardenRecord& record) {
    int present=0;
    if(!tag(in,"SCORE") || !(in>>present) || (present!=0 && present!=1)) return false;
    if(!present) return true;
    auto& score=record.score.emplace();
    int reference,follow,exposure,bodies,events;
    if(!readU32(in,record.scoreTick) || !readU32(in,score.duration) ||
       !(in>>score.palette>>reference>>follow>>exposure>>bodies>>events) ||
       record.scoreTick>score.duration || score.duration>maxScoreTicks ||
       score.palette<0 || score.palette>=paletteCount || reference<0 || reference>2 ||
       (exposure!=0 && exposure!=1) || bodies<0 || bodies>static_cast<int>(maxBodies) ||
       events<0 || events>static_cast<int>(maxScoreEvents)) return false;
    const auto ref=static_cast<Reference>(reference);
    if(ref==Reference::following ? (follow<0 || follow>=bodies) : follow!=-1) return false;
    score.initial.setExposure(exposure!=0);
    for(int i=0;i<bodies;++i) {
        Body b;if(!readBody(in,b,formatVersion) || !score.initial.add(b)) return false;
    }
    if(!score.initial.setReference(ref,follow<0?0:static_cast<std::size_t>(follow))) return false;
    score.events.reserve(static_cast<std::size_t>(events));
    for(int i=0;i<events;++i) if(!readEvent(in,score.events.emplace_back())) return false;
    return true; // validRecord validates schedule semantics after parsing.
}
bool readLayer(std::istream& in,FrozenLayer& layer) {
    int exposure=0,reference=0,visible=0,count=0;
    if(!tag(in,"LAYER")||!(in>>exposure>>reference>>visible>>layer.opacity>>count)
       ||(exposure!=0&&exposure!=1)||reference<0||reference>2||(visible!=0&&visible!=1)
       ||!bounded(layer.opacity,0,1)||count<1||count>static_cast<int>(maxBodies)) return false;
    layer.longExposure=exposure!=0;
    layer.reference=static_cast<Reference>(reference);
    layer.visible=visible!=0;
    const auto cap=layer.longExposure?longTrailCapacity:trailCapacity;
    layer.traces.reserve(static_cast<std::size_t>(count));
    for(int i=0;i<count;++i) {
        FrozenTrace trace;
        int rgb=0,points=0;
        if(!tag(in,"STROKE")||!(in>>rgb>>trace.width>>trace.brightness>>trace.opacity>>points)
           ||rgb<0||rgb>static_cast<int>(BodyStyle::maxRgb)
           ||points<2||points>static_cast<int>(cap+1)
           ||!bounded(trace.width,BodyStyle::minWidth,BodyStyle::maxWidth)
           ||!bounded(trace.brightness,BodyStyle::minBrightness,BodyStyle::maxBrightness)
           ||!bounded(trace.opacity,0,1)||trace.opacity==0) return false;
        trace.rgb=static_cast<unsigned>(rgb);
        trace.samples.reserve(static_cast<std::size_t>(points));
        for(int j=0;j<points;++j) {
            Vec p;
            if(!(in>>p.x>>p.y)||!validVector(p)) return false;
            trace.samples.push_back(p);
        }
        layer.traces.push_back(std::move(trace));
    }
    return true;
}
struct Header {std::string name; int version;};
std::expected<Header,std::string> readHeader(std::istream& in,std::string_view lookup) {
    constexpr const char* malformed="Invalid or incomplete garden file";
    int version=0;
    if(!tag(in,"GRAVITY_GARDEN")||!(in>>version)) return std::unexpected(malformed);
    if(version<1 || version>formatVersion) return std::unexpected("Unsupported garden file version");
    std::string name;
    if(!tag(in,"NAME")) return std::unexpected(malformed);
    in>>std::ws;
    if(in.peek()!='"'||!(in>>std::quoted(name))||!safeName(name)||canonical(name)!=canonical(lookup)) return std::unexpected(malformed);
    return Header{std::move(name),version};
}
struct Parsed { std::string name; GardenRecord record; };
std::expected<Parsed,std::string> parse(std::string data,std::string_view lookup) {
    const auto bytes=data.size();
    std::istringstream in(std::move(data));in.imbue(std::locale::classic());
    auto malformed=[] {return std::unexpected<std::string>("Invalid or incomplete garden file");};
    auto header=readHeader(in,lookup);
    if(!header) return std::unexpected(header.error());
    if(header->version<3 && bytes>legacyArchiveBytes) return std::unexpected("Legacy garden file exceeds size limit");
    Parsed parsed{std::move(header->name),{}};auto& r=parsed.record;
    int paused=0;
    if(!tag(in,"VIEW")||!(in>>r.center.x>>r.center.y>>r.zoom>>r.study>>r.originalStudy>>r.selected>>r.rate>>r.palette>>r.plantMass>>r.nextInk>>paused)
       ||(paused!=0&&paused!=1)) return malformed();
    r.paused=paused!=0;
    int reference=0,follow=-1,exposure=0,phase=0,count=0;
    if(!tag(in,"WORLD")||!(in>>reference>>follow>>exposure>>phase>>count)||reference<0||reference>2||
        (exposure!=0&&exposure!=1)||phase<0||phase>=8||count<0||count>static_cast<int>(maxBodies)) return malformed();
    const auto ref=static_cast<Reference>(reference);
    if(ref==Reference::following?(follow<0||follow>=count):follow!=-1) return malformed();
    r.world.setExposure(exposure!=0);
    std::vector<Trail> traces;traces.reserve(static_cast<std::size_t>(count));
    const auto cap=exposure?longTrailCapacity:trailCapacity;
    for(int i=0;i<count;++i) {
        Body b;int points=0;
        if(!readBody(in,b,header->version)||!r.world.add(b)||!tag(in,"TRAIL")||!(in>>points)||points<1||points>static_cast<int>(cap)) return malformed();
        traces.emplace_back(exposure!=0);
        for(int j=0;j<points;++j) {Vec p;if(!(in>>p.x>>p.y)||!validVector(p)) return malformed();traces.back().append(p);}
    }
    if(!r.world.setReference(ref,follow<0?0:static_cast<std::size_t>(follow))||!r.world.restoreTrails(static_cast<unsigned>(phase),std::move(traces))) return malformed();
    int baseline=0;
    if(!tag(in,"BASELINE")||!(in>>baseline)||baseline<-1||baseline>static_cast<int>(maxBodies)) return malformed();
    if(baseline>=0) {
        r.baseline.emplace();r.baseline->reserve(static_cast<std::size_t>(baseline));
        for(int i=0;i<baseline;++i) {Body b;if(!readBody(in,b,header->version)) return malformed();r.baseline->push_back(b);}
    }
    if(header->version>=3) {
        int layers=0;
        if(!tag(in,"LAYERS")||!(in>>layers)||layers<0||layers>static_cast<int>(maxFrozenLayers)) return malformed();
        r.layers.reserve(static_cast<std::size_t>(layers));
        for(int i=0;i<layers;++i) {
            FrozenLayer layer;
            if(!readLayer(in,layer)) return malformed();
            r.layers.push_back(std::move(layer));
        }
    }
    if(header->version>=4 && !readScore(in,r)) return malformed();
    if(!tag(in,"END")) return malformed();
    in>>std::ws;
    if(!in.eof()||!validRecord(r)) return malformed();
    return parsed;
}
std::expected<std::uintmax_t,std::string> archiveSize(const fs::path& p) {
    std::error_code ec;
    const auto status=fs::symlink_status(p,ec);
    if(status.type()==fs::file_type::not_found||ec==std::errc::no_such_file_or_directory) return std::unexpected("Garden not found");
    if(ec||!fs::is_regular_file(status)) return std::unexpected("Garden file is not a regular file");
    const auto size=fs::file_size(p,ec);
    if(ec) return std::unexpected("Cannot read garden file size");
    if(size>maxArchiveBytes) return std::unexpected("Garden file exceeds size limit");
    return size;
}
std::expected<Parsed,std::string> readFile(const fs::path& p,std::string_view lookup) {
    const auto size=archiveSize(p);
    if(!size) return std::unexpected(size.error());
    std::ifstream input(p,std::ios::binary);
    if(!input) return std::unexpected("Cannot open garden file");
    std::string contents(static_cast<std::size_t>(*size),'\0');
    if(!input.read(contents.data(),static_cast<std::streamsize>(contents.size()))||input.get()!=std::char_traits<char>::eof()||input.bad())
        return std::unexpected("Garden file changed during reading");
    return parse(std::move(contents),lookup);
}
// The catalogue reads only a fixed-size prefix of each regular archive. World
// and trail validation is deferred until load, so opening the list never parses
// the accumulated history of all saved gardens.
std::expected<std::string,std::string> catalogueName(const fs::path& p,std::string_view lookup) {
    const auto size=archiveSize(p);
    if(!size) return std::unexpected(size.error());
    std::ifstream input(p,std::ios::binary);
    if(!input) return std::unexpected("Cannot open garden file");
    std::array<char,256> head{};
    input.read(head.data(),static_cast<std::streamsize>(head.size()));
    if(input.bad()) return std::unexpected("Cannot read garden header");
    std::istringstream in(std::string(head.data(),static_cast<std::size_t>(input.gcount())));
    in.imbue(std::locale::classic());
    auto header=readHeader(in,lookup);
    if(!header) return std::unexpected(header.error());
    if(header->version<3 && *size>legacyArchiveBytes) return std::unexpected("Legacy garden file exceeds size limit");
    if(!tag(in,"VIEW")) return std::unexpected("Missing garden view data");
    return std::move(header->name);
}
// Unique directory creation is atomic. The temporary file is fully written and
// closed before a hard link publishes it; a link can never replace a destination.
struct Temporary {
    fs::path directory;
    ~Temporary() {if(!directory.empty()){std::error_code ec;fs::remove(directory/"record.tmp",ec);fs::remove(directory,ec);}}
};
std::expected<fs::path,std::string> temporaryDirectory(const fs::path& parent) {
    static std::atomic_uint sequence{};
    for(int attempt=0;attempt<32;++attempt) {
        const auto now=std::chrono::steady_clock::now().time_since_epoch().count();
        auto p=parent/(".gg-write-"+std::to_string(now)+"-"+std::to_string(sequence.fetch_add(1)));
        std::error_code ec;
        if(fs::create_directory(p,ec)) return p;
        if(ec&&ec!=std::errc::file_exists) return std::unexpected("Cannot create temporary garden file: "+ec.message());
    }
    return std::unexpected("Cannot allocate unique temporary garden file");
}
template<class Writer>
std::expected<fs::path,std::string> publishNewFile(const fs::path& destination,Writer writer,
    std::optional<std::uintmax_t> limit=std::nullopt) {
    if(destination.empty()||destination.filename().empty()) return std::unexpected("No destination file specified");
    const auto directory=destination.parent_path().empty()?fs::path("."):destination.parent_path();
    std::error_code ec;
    fs::create_directories(directory,ec);
    if(ec) return std::unexpected("Cannot create data directory: "+ec.message());
    const auto existing=fs::symlink_status(destination,ec);
    if(existing.type()!=fs::file_type::not_found&&ec!=std::errc::no_such_file_or_directory)
        return std::unexpected(ec?"Cannot determine whether destination exists: "+ec.message():"A file with this name already exists");
    auto dir=temporaryDirectory(directory);
    if(!dir) return std::unexpected(dir.error());
    Temporary temporary{std::move(*dir)};
    const auto path=temporary.directory/"record.tmp";
    {
        std::ofstream out(path,std::ios::binary|std::ios::trunc);
        if(!out) return std::unexpected("Cannot open temporary file");
        writer(out);out.close();
        if(!out) return std::unexpected("Cannot finish writing file");
    }
    if(limit) {
        const auto bytes=fs::file_size(path,ec);
        if(ec||bytes>*limit) return std::unexpected("Written file exceeded size limit or could not be checked");
    }
    fs::create_hard_link(path,destination,ec);
    if(ec) return std::unexpected(ec==std::errc::file_exists?"A file with this name already exists":"Cannot publish file safely: "+ec.message());
    return destination;
}

}
fs::path archiveDirectory() {
#ifdef _WIN32
    if(const auto* local=_wgetenv(L"LOCALAPPDATA");local&&*local) {fs::path p(local);if(p.is_absolute()) return p/L"gravity-garden";}
    if(const auto* home=_wgetenv(L"USERPROFILE");home&&*home) {fs::path p(home);if(p.is_absolute()) return p/L"AppData"/L"Local"/L"gravity-garden";}
#else
    if(const auto* data=std::getenv("XDG_DATA_HOME");data&&*data) {fs::path p(data);if(p.is_absolute()) return p/"gravity-garden";}
    if(const auto* home=std::getenv("HOME");home&&*home) {fs::path p(home);if(p.is_absolute()) return p/".local"/"share"/"gravity-garden";}
#endif
    return {};
}
std::expected<std::vector<std::string>,std::string> listGardens(const fs::path& directory) {
    if(directory.empty()) return std::unexpected("No garden data directory available");
    std::vector<std::string> names;
    std::error_code ec;
    fs::directory_iterator it(directory,ec),end;
    if(ec==std::errc::no_such_file_or_directory) return names;
    if(ec) return std::unexpected("Cannot list saved gardens: "+ec.message());
    std::size_t entries=0;
    while(it!=end) {
        if(++entries>4096) return std::unexpected("Garden directory contains too many entries (limit 4096)");
        const auto path=it->path();
        if(path.extension()==extension) {
            // Valid filenames are ASCII. Avoid native encoding conversion for
            // unrelated unicode filenames, including those on Windows.
            const auto nativeStem=path.stem().native();
            std::string stem;stem.reserve(nativeStem.size());
            for(auto c:nativeStem) {if(static_cast<unsigned long>(c)>127){stem.clear();break;}stem.push_back(static_cast<char>(c));}
            if(safeName(stem)&&stem==canonical(stem)) if(auto name=catalogueName(path,stem)) {
                if(names.size()>=512) return std::unexpected("Too many saved gardens to list (limit 512)");
                names.push_back(std::move(*name));
            }
        }
        it.increment(ec);
        if(ec) return std::unexpected("Cannot finish listing gardens: "+ec.message());
    }
    std::ranges::sort(names,{},[](const std::string& a){return canonical(a);});
    return names;
}
std::expected<fs::path,std::string> saveGarden(const fs::path& directory,std::string_view name,const GardenRecord& record) {
    if(!safeName(name)) return std::unexpected(invalidName);
    if(directory.empty()) return std::unexpected("No garden data directory available");
    if(!validRecord(record)) return std::unexpected("Current garden contains invalid or out-of-range data");
    return publishNewFile(location(directory,name),[&](std::ostream& out){write(out,name,record);},maxArchiveBytes);

}
std::expected<fs::path,std::string> writeNewFile(const fs::path& destination,std::span<const char> bytes) {
    if(bytes.size()>static_cast<std::size_t>(std::numeric_limits<std::streamsize>::max())) return std::unexpected("Encoded file is too large");
    return publishNewFile(destination,[&](std::ostream& out){out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));});
}

std::expected<GardenRecord,std::string> loadGarden(const fs::path& directory,std::string_view name) {
    if(!safeName(name)) return std::unexpected(invalidName);
    if(directory.empty()) return std::unexpected("No garden data directory available");
    auto parsed=readFile(location(directory,name),name);
    if(!parsed) return std::unexpected(parsed.error());
    return std::move(parsed->record);
}
} // namespace gg
