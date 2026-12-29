#include "studio.hpp"
#include "score_demos.hpp"
#include <charconv>
#include <cstdio>
#include <limits>
#include <string_view>

namespace gg {
namespace {
constexpr Tick ticksPerSecond=240;
constexpr double coordinateLimit=1e12;
bool shift() {return IsKeyDown(KEY_LEFT_SHIFT)||IsKeyDown(KEY_RIGHT_SHIFT);}
bool parseDouble(std::string_view s,double& value) {
    if(s.empty())return false;
    const auto [end,error]=std::from_chars(s.data(),s.data()+s.size(),value);
    return error==std::errc{}&&end==s.data()+s.size()&&std::isfinite(value);
}
bool parseInteger(std::string_view s,int& value) {
    if(s.empty())return false;
    const auto [end,error]=std::from_chars(s.data(),s.data()+s.size(),value);
    return error==std::errc{}&&end==s.data()+s.size();
}
std::string pathText(const std::filesystem::path& p) {
    const auto utf8=p.u8string();return {reinterpret_cast<const char*>(utf8.data()),utf8.size()};
}
bool targetKind(EventKind kind) {
    return kind==EventKind::mass||kind==EventKind::impulse||kind==EventKind::remove||
        kind==EventKind::style||kind==EventKind::frame;
}
BodyStyle& styleOf(ScoreEvent& e) {return e.kind==EventKind::create?e.initial.style:e.style;}
unsigned& inkOf(ScoreEvent& e) {return e.kind==EventKind::create?e.initial.ink:e.ink;}
double& massOf(ScoreEvent& e) {return e.kind==EventKind::create?e.initial.mass:e.mass;}
void drawComposition(const World& world,std::span<const FrozenLayer> layers,const FrozenLayer* held,
                     bool recording,const View& view,int palette,bool heads,int selected=-1) {
    drawFrozenLayers(layers,view);
    if(held)drawFrozenLayers(std::span<const FrozenLayer>{held,1},view);
    if(recording)drawTrailsOnly(world,view,palette);
    if(heads)drawBodies(world,view,selected,palette);
}
std::string resultText(const std::expected<std::filesystem::path,std::string>& result) {
    return result?"PNG saved: "+result->filename().string():result.error();
}
}
void PrintOptions::begin(bool heads) {
    open_=true;focus_=0;heads_=heads;input_.clear();message_.clear();
    width_=GetRenderWidth();height_=GetRenderHeight();
    if(!validExportSize(width_,height_)){width_=1920;height_=1080;}
}
std::optional<PrintRequest> PrintOptions::input(Vector2 mouse,bool click) {
    auto action=click?printHit(mouse):PrintControl::none;
    if(action==PrintControl::cancel){open_=false;focus_=0;input_.clear();return std::nullopt;}
    if(IsKeyPressed(KEY_ESCAPE)) {
        if(focus_) {focus_=0;input_.clear();}
        else open_=false;
        return std::nullopt;
    }
    if(focus_) {
        while(int c=GetCharPressed())if(c>='0'&&c<='9'&&input_.size()<5)input_.push_back(static_cast<char>(c));
        if(IsKeyPressed(KEY_BACKSPACE)&&!input_.empty())input_.pop_back();
        if(IsKeyPressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER)||click) {
            if(!input_.empty()) {
                int n{};
                if(!parseInteger(input_,n)||n<1||n>8192) {
                    message_="Enter an integer from 1 to 8192";return std::nullopt;
                }
                (focus_==1?width_:height_)=n;
            }
            focus_=0;input_.clear();
        } else return std::nullopt;
    } else if(IsKeyPressed(KEY_ENTER)||IsKeyPressed(KEY_KP_ENTER))action=PrintControl::save;
    switch(action) {
        case PrintControl::width:focus_=1;input_.clear();break;
        case PrintControl::height:focus_=2;input_.clear();break;
        case PrintControl::current:width_=GetRenderWidth();height_=GetRenderHeight();break;
        case PrintControl::hd:width_=1920;height_=1080;break;
        case PrintControl::uhd:width_=3840;height_=2160;break;
        case PrintControl::toggleHeads:heads_=!heads_;break;
        case PrintControl::cancel:open_=false;break;
        case PrintControl::save:
            if(!validExportSize(width_,height_)) {message_="Maximum 8192 per side and 16,777,216 pixels";break;}
            open_=false;return PrintRequest{width_,height_,heads_};
        default:break;
    }
    return std::nullopt;
}
void PrintOptions::draw(int palette)const {
    drawPrintHud({width_,height_,heads_,focus_,input_,message_.c_str(),palette});
}
std::expected<std::filesystem::path,std::string> exportPrint(
    const std::filesystem::path& directory,const World& world,std::span<const FrozenLayer> layers,
    const FrozenLayer* held,bool recording,const View& view,int palette,PrintRequest request) {
    if(!validExportSize(request.width,request.height))return std::unexpected("Print dimensions exceed the pixel budget");
    auto target=LoadRenderTexture(request.width,request.height);
    if(!IsRenderTextureValid(target)) {
        if(target.id)UnloadRenderTexture(target);
        return std::unexpected("The graphics device cannot allocate this print size");
    }
    View print=view;print.width=request.width;print.height=request.height;
    BeginTextureMode(target);
    ClearBackground(field(palette));
    drawComposition(world,layers,held,recording,print,palette,request.heads);
    EndTextureMode();
    auto image=LoadImageFromTexture(target.texture);
    UnloadRenderTexture(target);
    if(!image.data)return std::unexpected("Could not read the print pixels");
    ImageFlipVertical(&image); // OpenGL render textures are bottom-first.
    if(image.format!=PIXELFORMAT_UNCOMPRESSED_R8G8B8A8)ImageFormat(&image,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    if(image.data&&image.format==PIXELFORMAT_UNCOMPRESSED_R8G8B8A8) {
        // Match quick export's opaque black paper, not the FBO's blend alpha.
        auto* rgba=static_cast<Color*>(image.data);
        for(std::size_t i=0,n=static_cast<std::size_t>(image.width)*image.height;i<n;++i)rgba[i].a=255;
    }
    auto result=exportImage(directory,image);UnloadImage(image);return result;
}
ScoreStudio::ScoreStudio(const World& world,const View& view,int palette) {
    setSource(world,view,palette);score_.initial=source_;score_.palette=sourcePalette_;view_=view;
    if(player_.reset(score_))say("A score starts with your garden's current arrangement. Add events, or try a study.");
    else {
        score_.initial={};player_.reset(score_);
        say("Garden exceeds score limits. Start with a demo or make a smaller garden.");
    }
}
void ScoreStudio::setSource(const World& world,const View& view,int palette) {
    source_=world;source_.clearTraces();sourceView_=view;sourcePalette_=palette;
}
ScoreHud ScoreStudio::hud()const {
    return {score_,player_,selected_,first_,draft_?&*draft_:nullptr,playing_,inputField_,input_,
            message_.c_str(),speeds_[rate_]};
}
bool ScoreStudio::replace(Score score,Tick at,bool remember) {
    sortEvents(score);
    ScorePlayer next;
    if(!validScore(score)) {say("Invalid score: check time, ID, or value");return false;}
    const bool ok=next.seek(score,std::min(at,score.duration));
    // A numerical failure is visible at its actual tick; the editable definition
    // remains useful rather than losing all the preceding events.
    if(!ok&&!next.failed()) {say("Could not prepare this score");return false;}
    if(remember)undo_=std::move(score_);
    score_=std::move(score);player_=std::move(next);playing_=false;clock_.reset();
    selected_=-1;first_=0;draft_.reset();inputField_.reset();input_.clear();
    if(!ok)say("Numerical limit: edit the arrangement or an earlier event");
    return true;
}
bool ScoreStudio::load(const GardenRecord& record) {
    if(!record.score)return false;
    Score next=*record.score;sortEvents(next);
    ScorePlayer replay;
    if(!replay.seek(next,record.scoreTick)||replay.tick()!=record.scoreTick)return false;
    score_=std::move(next);player_=std::move(replay);clock_.reset();
    draft_.reset();inputField_.reset();selected_=-1;first_=0;
    undo_.reset();view_={record.center,record.zoom};rate_=record.rate;
    playing_=false;archiveOpen_=false;artOnly_=false;practice_.clear(); // Loading is an explicit preview.
    say("Score restored at saved playhead");return true;
}
void ScoreStudio::seek(Tick tick) {
    playing_=false;clock_.reset();
    if(!player_.seek(score_,std::min(tick,score_.duration)))say("Numerical limit in replay");
}
void ScoreStudio::play() {
    if(draft_) {say("Apply or cancel the draft before playback");return;}
    if(player_.finished()||player_.failed())seek(0);
    if(!player_.failed())playing_=!playing_;
    clock_.reset();
}
void ScoreStudio::fit() {
    playing_=false;clock_.reset();view_={};
    std::optional<Vec> lo,hi;
    auto include=[&](Vec p){
        if(!std::isfinite(p.x)||!std::isfinite(p.y))return;
        if(!lo){lo=hi=p;return;}
        lo->x=std::min(lo->x,p.x);lo->y=std::min(lo->y,p.y);
        hi->x=std::max(hi->x,p.x);hi->y=std::max(hi->y,p.y);
    };
    const auto& w=player_.world();
    for(std::size_t i=0;i<w.bodies().size();++i) {
        include(w.relative(w.bodies()[i].position));
        if(player_.recording()&&w.bodies()[i].style.showTrail)
            for(std::size_t j=0;j<w.trail(i).size();++j)include(w.trail(i)[j]);
    }
    auto ink=[&](const FrozenLayer& layer){if(layer.visible&&layer.opacity>0)
        for(const auto& trace:layer.traces)for(Vec p:trace.samples)include(p);};
    for(const auto& layer:player_.layers())ink(layer);
    if(player_.stoppedInk())ink(*player_.stoppedInk());
    if(!lo)return;
    const auto span=*hi-*lo;
    view_.center=*lo*.5+*hi*.5;
    view_.zoom=std::clamp(std::min({1.6,90./std::max(1.,span.x),58./std::max(1.,span.y)}),.015,18.);
}
void ScoreStudio::select(int index) {
    if(index<0||index>=static_cast<int>(score_.events.size()))return;
    if(draft_) {say("Apply or cancel the draft first");return;}
    selected_=index;
    if(static_cast<std::size_t>(index)<first_||static_cast<std::size_t>(index)>=first_+scoreEventsPerPage)
        first_=static_cast<std::size_t>(index)/scoreEventsPerPage*scoreEventsPerPage;
    seek(score_.events[index].tick);
}
ScoreEvent ScoreStudio::makeEvent(EventKind kind,Tick tick,std::uint32_t order)const {
    ScoreEvent e;e.kind=kind;e.tick=tick;e.order=order;
    e.body=player_.ids().empty()?1:player_.ids().front();
    e.initial={{},{0,4},1,1};
    if(kind==EventKind::create)e.body=nextBodyId(score_);
    else if(!player_.world().bodies().empty()) {
        const auto& b=player_.world().bodies().front();
        e.mass=b.mass;e.ink=b.ink;e.style=b.style;
    }
    e.reference=Reference::barycentric;e.palette=player_.palette();
    return e;
}
void ScoreStudio::beginDraft(bool existing) {
    if(draft_)return;
    if(existing&&(selected_<0||selected_>=static_cast<int>(score_.events.size()))) {
        say("Select a timeline event first");return;
    }
    if(!existing&&score_.events.size()>=maxScoreEvents){say("Event limit reached");return;}
    playing_=false;clock_.reset();editingExisting_=existing;
    if(existing)draft_=score_.events[selected_];
    else {
        const auto order=nextEventOrder(score_);
        if(!order){say("Event ID limit");return;}
        draft_=makeEvent(EventKind::create,player_.tick(),order);
    }
    say("Edit the draft; apply to rebuild the deterministic preview");
}
void ScoreStudio::applyDraft() {
    if(!draft_)return;
    Score next=score_;const auto event=*draft_;
    if(editingExisting_)next.events[selected_]=event;
    else next.events.push_back(event);
    if(!replace(std::move(next),event.tick,true))return;
    const auto it=std::ranges::find(score_.events,event.order,&ScoreEvent::order);
    if(it!=score_.events.end()) {
        selected_=static_cast<int>(it-score_.events.begin());
        first_=static_cast<std::size_t>(selected_)/scoreEventsPerPage*scoreEventsPerPage;
        const auto results=player_.eventResults();
        if(static_cast<std::size_t>(selected_)<results.size())
            say(std::string("Event saved: ")+eventResultText(results[selected_]));
    }
}
void ScoreStudio::deleteEvent() {
    if(draft_||selected_<0||selected_>=static_cast<int>(score_.events.size()))return;
    Score next=score_;next.events.erase(next.events.begin()+selected_);
    if(replace(std::move(next),player_.tick(),true))say("Event removed. U restores the score.");
}
bool ScoreStudio::setNumber(ScoreField field,double value) {
    if(!std::isfinite(value))return false;
    if(field==ScoreField::duration) {
        if(value<1./ticksPerSecond||value>static_cast<double>(maxScoreTicks)/ticksPerSecond)return false;
        Score next=score_;next.duration=static_cast<Tick>(std::llround(value*ticksPerSecond));
        if(std::ranges::any_of(next.events,[&](const auto& event){return event.tick>next.duration;})) {
            say("Duration must include the final event");return false;
        }
        if(!replace(std::move(next),player_.tick(),true))return false;
        say("Duration updated");return true;
    }
    if(!draft_)return false;
    auto& e=*draft_;auto& s=styleOf(e);
    switch(field) {
        case ScoreField::time:
            if(value<0||value>static_cast<double>(score_.duration)/ticksPerSecond)return false;
            e.tick=static_cast<Tick>(std::llround(value*ticksPerSecond));return true;
        case ScoreField::body:
            if(value<1||value>std::numeric_limits<BodyId>::max()||std::floor(value)!=value)return false;
            e.body=static_cast<BodyId>(value);return true;
        case ScoreField::mass: if(value<minMass||value>maxMass)return false;massOf(e)=value;return true;
        case ScoreField::width:if(value<BodyStyle::minWidth||value>BodyStyle::maxWidth)return false;s.width=value;return true;
        case ScoreField::brightness:if(value<BodyStyle::minBrightness||value>BodyStyle::maxBrightness)return false;s.brightness=value;return true;
        case ScoreField::opacity:if(value<0||value>1)return false;s.opacity=value;return true;
        default:break;
    }
    if(std::abs(value)>coordinateLimit)return false;
    switch(field) {
        case ScoreField::positionX:e.initial.position.x=value;return true;
        case ScoreField::positionY:e.initial.position.y=value;return true;
        case ScoreField::velocityX:e.initial.velocity.x=value;return true;
        case ScoreField::velocityY:e.initial.velocity.y=value;return true;
        case ScoreField::deltaX:e.delta.x=value;return true;
        case ScoreField::deltaY:e.delta.y=value;return true;
        default:return false;
    }
}
void ScoreStudio::stepField(ScoreField field,int d) {
    if(!d)return;
    if(field==ScoreField::duration) {
        if(draft_){say("Apply or cancel the draft before changing duration");return;}
        const auto seconds=std::clamp(static_cast<double>(score_.duration)/ticksPerSecond+5*d,1.,240.);
        setNumber(field,seconds);return;
    }
    if(!draft_)return;
    auto& e=*draft_;auto& s=styleOf(e);
    switch(field) {
        case ScoreField::kind:{
            const int kinds=static_cast<int>(EventKind::palette)+1;
            const auto k=static_cast<EventKind>((static_cast<int>(e.kind)+d+kinds)%kinds);
            e=makeEvent(k,e.tick,e.order);break;}
        case ScoreField::time:
            e.tick=static_cast<Tick>(std::clamp(static_cast<std::int64_t>(e.tick)+d*static_cast<int>(ticksPerSecond),
                std::int64_t{0},static_cast<std::int64_t>(score_.duration)));break;
        case ScoreField::body:{
            if(e.kind==EventKind::create){
                const auto n=std::clamp<std::int64_t>(static_cast<std::int64_t>(e.body)+d,
                    1,std::numeric_limits<BodyId>::max());e.body=static_cast<BodyId>(n);break;
            }
            std::vector<BodyId> ids;
            for(std::size_t i=0;i<score_.initial.bodies().size();++i)ids.push_back(static_cast<BodyId>(i+1));
            for(const auto& event:score_.events)if(event.kind==EventKind::create)ids.push_back(event.body);
            std::ranges::sort(ids);
            if(ids.empty())break;
            const auto it=std::ranges::find(ids,e.body);
            const auto n=static_cast<int>(ids.size());
            const int i=it==ids.end()?0:(static_cast<int>(it-ids.begin())+d+n)%n;
            e.body=ids[i];break;}
        case ScoreField::mass:massOf(e)=std::clamp(massOf(e)*std::pow(1.5,d),minMass,maxMass);break;
        case ScoreField::positionX:e.initial.position.x+=d;break;
        case ScoreField::positionY:e.initial.position.y+=d;break;
        case ScoreField::velocityX:e.initial.velocity.x+=.25*d;break;
        case ScoreField::velocityY:e.initial.velocity.y+=.25*d;break;
        case ScoreField::deltaX:e.delta.x+=.25*d;break;
        case ScoreField::deltaY:e.delta.y+=.25*d;break;
        case ScoreField::reference:e.reference=static_cast<Reference>((static_cast<int>(e.reference)+d+3)%3);break;
        case ScoreField::ink:inkOf(e)=static_cast<unsigned>((static_cast<int>(inkOf(e))+d+static_cast<int>(inkCount))%static_cast<int>(inkCount));s.customRgb.reset();break;
        case ScoreField::width:s.width=std::clamp(s.width+.25*d,BodyStyle::minWidth,BodyStyle::maxWidth);break;
        case ScoreField::brightness:s.brightness=std::clamp(s.brightness+.25*d,BodyStyle::minBrightness,BodyStyle::maxBrightness);break;
        case ScoreField::opacity:s.opacity=std::clamp(std::round((s.opacity+.1*d)*1000)/1000,0.,1.);break;
        case ScoreField::showBody:s.showBody=!s.showBody;break;
        case ScoreField::showTrail:s.showTrail=!s.showTrail;break;
        case ScoreField::customRgb:if(d<0)s.customRgb.reset();else s.customRgb=paletteRgb(inkOf(e),player_.palette());break;
        case ScoreField::palette:e.palette=(e.palette+d+4)%4;break;
        default:break;
    }
}
void ScoreStudio::fieldInput() {
    if(IsKeyPressed(KEY_ESCAPE)){inputField_.reset();input_.clear();return;}
    while(int c=GetCharPressed())if(input_.size()<32) {
        if((*inputField_==ScoreField::customRgb&&((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')||c=='#'))||
           (*inputField_!=ScoreField::customRgb&&((c>='0'&&c<='9')||c=='.'||c=='-'||c=='+'||c=='e'||c=='E')))
            input_.push_back(static_cast<char>(c));
    }
    if(IsKeyPressed(KEY_BACKSPACE)&&!input_.empty())input_.pop_back();
    if(!IsKeyPressed(KEY_ENTER)&&!IsKeyPressed(KEY_KP_ENTER))return;
    bool ok=false;
    if(*inputField_==ScoreField::customRgb&&draft_) {
        std::string_view hex=input_;
        if(hex.starts_with('#'))hex.remove_prefix(1);
        unsigned value{};
        const auto [end,error]=std::from_chars(hex.data(),hex.data()+hex.size(),value,16);
        if(hex.size()==6&&error==std::errc{}&&end==hex.data()+hex.size()) {styleOf(*draft_).customRgb=value;ok=true;}
        else if(hex.empty()){styleOf(*draft_).customRgb.reset();ok=true;}
    } else {
        double value{};ok=parseDouble(input_,value)&&setNumber(*inputField_,value);
    }
    if(ok){inputField_.reset();input_.clear();}
    else say("Invalid field value. Enter a valid number or Esc.");
}
void ScoreStudio::newScore() {
    if(draft_){say("Apply or cancel the draft first");return;}
    Score next;next.initial=source_;next.palette=sourcePalette_;
    if(replace(std::move(next),0,true)){view_=sourceView_;practice_.clear();say("New score from the suspended garden. Add an event.");}
}
void ScoreStudio::loadDemo(int index) {
    if(draft_){say("Apply or cancel the draft first");return;}
    if(index<0||index>=static_cast<int>(scoreDemoCount))return;
    if(replace(demoScore(static_cast<std::size_t>(index)),0,true)){
        view_={};practice_=scoreDemos[index].practice;say(practice_);
    }
}
void ScoreStudio::refreshArchive() {
    const auto list=listGardens(directory_);
    if(!list){names_.clear();archiveSelected_=-1;archiveMessage_=list.error();return;}
    names_=*list;
    archiveSelected_=names_.empty()?-1:std::clamp(archiveSelected_,0,static_cast<int>(names_.size())-1);
    archiveFirst_=std::clamp(archiveFirst_,0,std::max(0,static_cast<int>(names_.size())-5));
}
void ScoreStudio::openArchive() {
    if(draft_){say("Apply or cancel the draft before saving");return;}
    archiveOpen_=true;playing_=false;clock_.reset();archiveName_.clear();archiveMessage_.clear();
    archiveSelected_=-1;archiveFirst_=0;refreshArchive();
}
void ScoreStudio::save() {
    GardenRecord r;r.world=player_.world();r.center=view_.center;r.zoom=view_.zoom;r.study=-1;
    r.rate=rate_;r.palette=player_.palette();r.paused=true;r.layers=player_.layers();
    r.score=score_;r.scoreTick=player_.tick();
    const auto result=saveGarden(directory_,archiveName_,r);
    if(!result){archiveMessage_=result.error();return;}
    archiveMessage_="Saved score: "+archiveName_;refreshArchive();
    const auto it=std::ranges::find(names_,archiveName_);
    if(it!=names_.end()) {archiveSelected_=static_cast<int>(it-names_.begin());
        archiveFirst_=std::clamp(archiveSelected_-2,0,std::max(0,static_cast<int>(names_.size())-5));}
}
void ScoreStudio::archiveInput(Vector2 mouse,bool click,Soundscape& sound) {
    if(IsKeyPressed(KEY_ESCAPE)){archiveOpen_=false;return;}
    while(int c=GetCharPressed())if(archiveName_.size()<40&&
        ((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c==' '||c=='_'||c=='-'))
        archiveName_.push_back(static_cast<char>(c));
    if(IsKeyPressed(KEY_BACKSPACE)&&!archiveName_.empty())archiveName_.pop_back();
    auto action=click?archiveHit(mouse):ArchiveAction::none;
    if(action==ArchiveAction::none&&IsKeyPressed(KEY_ENTER)&&!archiveName_.empty())action=ArchiveAction::save;
    switch(action) {
        case ArchiveAction::save:save();break;
        case ArchiveAction::load:
            if(archiveSelected_>=0&&archiveSelected_<static_cast<int>(names_.size())) {
                const auto result=loadGarden(directory_,names_[archiveSelected_]);
                if(!result)archiveMessage_=result.error();
                else if(!load(*result))archiveMessage_="This file has no score; open it in the free garden";
            } else archiveMessage_="Select a named score";
            break;
        case ArchiveAction::exportImage:print_.begin(!artOnly_);break;
        case ArchiveAction::sound:sound.toggle();break;
        case ArchiveAction::close:archiveOpen_=false;break;
        case ArchiveAction::previousPage:archiveFirst_-=5;break;
        case ArchiveAction::nextPage:archiveFirst_+=5;break;
        default:
            if(click){const auto row=archiveRowHit(mouse);
                if(row>=0&&archiveFirst_+row<static_cast<int>(names_.size()))archiveSelected_=archiveFirst_+row;}
            break;
    }
    if(GetMouseWheelMove()>0)--archiveFirst_;
    if(GetMouseWheelMove()<0)++archiveFirst_;
    archiveFirst_=std::clamp(archiveFirst_,0,std::max(0,static_cast<int>(names_.size())-5));
}
void ScoreStudio::quickExport() {
    exportPending_=false;
    if(directory_.empty()){say("No print directory");return;}
    const auto result=exportDrawing(directory_/"exports");say(resultText(result));
    if(result)std::printf("Exported PNG: %s\n",pathText(*result).c_str());
}
void ScoreStudio::customExport(PrintRequest request) {
    if(directory_.empty()){say("No print directory");return;}
    const auto& held=player_.stoppedInk();
    const auto result=exportPrint(directory_/"exports",player_.world(),player_.layers(),
        held?&*held:nullptr,player_.recording(),view_,player_.palette(),request);
    const auto text=resultText(result);
    if(archiveOpen_)archiveMessage_=text;else say(text);
    if(result)std::printf("Exported PNG: %s\n",pathText(*result).c_str());
}
int ScoreStudio::selectedBody()const {
    if(!draft_||!targetKind(draft_->kind))return -1;
    const auto ids=player_.ids();
    const auto it=std::ranges::find(ids,draft_->body);
    return it==ids.end()?-1:static_cast<int>(it-ids.begin());
}
void ScoreStudio::navigate(Vector2 mouse) {
    if(const auto wheel=GetMouseWheelMove();wheel!=0)view_.zoomAt(mouse,wheel);
    if(IsMouseButtonDown(MOUSE_BUTTON_RIGHT)){
        const auto d=GetMouseDelta();view_.center=view_.center+Vec{-d.x,d.y}*(1/view_.scale());
    }
}
void ScoreStudio::input(ScoreHit hit,Vector2 mouse,bool click) {
    switch(hit.control) {
        case ScoreControl::play:play();break;
        case ScoreControl::restart:if(!draft_)seek(0);break;
        case ScoreControl::seek:if(!draft_)seek(hit.tick);break;
        case ScoreControl::duration:stepField(ScoreField::duration,hit.value);break;
        case ScoreControl::rate:rate_=(rate_+1)%5;break;
        case ScoreControl::newScore:newScore();break;
        case ScoreControl::demo:loadDemo(hit.index);break;
        case ScoreControl::archive:openArchive();break;
        case ScoreControl::exportImage:playing_=false;print_.begin(!artOnly_);break;
        case ScoreControl::selectEvent:select(hit.index);break;
        case ScoreControl::prevPage:first_=first_>scoreEventsPerPage?first_-scoreEventsPerPage:0;break;
        case ScoreControl::nextPage:
            if(first_+scoreEventsPerPage<score_.events.size())first_+=scoreEventsPerPage;
            break;
        case ScoreControl::add:beginDraft(false);break;
        case ScoreControl::edit:beginDraft(true);break;
        case ScoreControl::deleteEvent:deleteEvent();break;
        case ScoreControl::apply:applyDraft();break;
        case ScoreControl::cancelDraft:draft_.reset();say("Draft discarded");break;
        case ScoreControl::stepField:stepField(hit.field,hit.value);break;
        case ScoreControl::editField:
            if(hit.field==ScoreField::duration&&draft_){say("Apply or cancel the draft first");break;}
            playing_=false;inputField_=hit.field;input_.clear();break;
        default:break;
    }
    if(hit.control!=ScoreControl::none||scoreOccludes(mouse))return;
    navigate(mouse);
    if(!draft_||!click)return;
    if(draft_->kind==EventKind::create) {
        draft_->initial.position=view_.world(mouse)+player_.world().origin();
    } else if(targetKind(draft_->kind)) {
        float closest=15*15;
        for(std::size_t i=0;i<player_.world().bodies().size();++i) {
            const auto& b=player_.world().bodies()[i];if(!b.style.showBody)continue;
            const auto p=view_.screen(player_.world().relative(b.position));
            const float dx=p.x-mouse.x,dy=p.y-mouse.y,r2=dx*dx+dy*dy;
            if(r2<closest){closest=r2;draft_->body=player_.ids()[i];}
        }
    }
}
bool ScoreStudio::frame(Soundscape& sound) {
    const auto mouse=GetMousePosition();const bool click=IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    ScoreHit hit;
    if(print_.open()) {
        if(auto request=print_.input(mouse,click))customExport(*request);
    } else if(archiveOpen_)archiveInput(mouse,click,sound);
    else if(inputField_)fieldInput();
    else if(artOnly_) {
        if(IsKeyPressed(KEY_ESCAPE)||IsKeyPressed(KEY_A))artOnly_=false;
        else {
            if(IsKeyPressed(KEY_SPACE))play();
            if(IsKeyPressed(KEY_X)) {
                if(shift()){playing_=false;print_.begin(false);}
                else exportPending_=true;
            }
            navigate(mouse);
        }
    } else {
        hit=scoreHit(mouse,hud());
        if(IsKeyPressed(KEY_Y)||(click&&hit.control==ScoreControl::exit)){
            playing_=false;clock_.reset();return false;
        }
        if(IsKeyPressed(KEY_ESCAPE)&&draft_){draft_.reset();say("Draft discarded");}
        else if(IsKeyPressed(KEY_A)&&!draft_)artOnly_=true;
        else if(IsKeyPressed(KEY_O))openArchive();
        else if(IsKeyPressed(KEY_X)) {
            if(shift()){playing_=false;print_.begin(true);}
            else exportPending_=true;
        } else if(IsKeyPressed(KEY_SPACE))play();
        else if(IsKeyPressed(KEY_R)&&!draft_)seek(0);
        else if(IsKeyPressed(KEY_N))newScore();
        else if(IsKeyPressed(KEY_E))beginDraft(selected_>=0);
        else if(IsKeyPressed(KEY_DELETE)&&!draft_)deleteEvent();
        else if(IsKeyPressed(KEY_U)&&undo_&&!draft_) {
            auto previous=std::move(*undo_);undo_.reset();
            if(replace(std::move(previous),player_.tick(),false)){practice_.clear();say("Last schedule edit undone");}
        } else if(IsKeyPressed(KEY_ENTER)&&draft_)applyDraft();
        else if(IsKeyPressed(KEY_F))fit();
        else if(IsKeyPressed(KEY_EQUAL)||IsKeyPressed(KEY_KP_ADD))rate_=std::min(4,rate_+1);
        else if(IsKeyPressed(KEY_MINUS)||IsKeyPressed(KEY_KP_SUBTRACT))rate_=std::max(0,rate_-1);
        else input(click?hit:ScoreHit{},mouse,click);
    }
    if(playing_&&!archiveOpen_&&!print_.open()&&!draft_&&!inputField_) {
        if(!player_.advance(static_cast<Tick>(clock_.consume(GetFrameTime(),speeds_[rate_])))) {
            playing_=false;say("Numerical limit. Edit an earlier event or restart");
        } else if(player_.finished()){playing_=false;say(practice_.empty()?
            "Score complete. Scrub or restart to review.":"Complete. "+practice_);}
    }
    SetMouseCursor(inputField_||print_.editing()?MOUSE_CURSOR_IBEAM:
        hit.control!=ScoreControl::none?MOUSE_CURSOR_POINTING_HAND:MOUSE_CURSOR_DEFAULT);
    BeginDrawing();ClearBackground(field(player_.palette()));
    const auto& held=player_.stoppedInk();
    drawComposition(player_.world(),player_.layers(),held?&*held:nullptr,player_.recording(),
                    view_,player_.palette(),!artOnly_,exportPending_?-1:selectedBody());
    if(exportPending_)quickExport();
    if(!artOnly_) {
        if(draft_&&!archiveOpen_)drawScoreIds(player_,view_);
        drawScoreHud(hud());
    }
    if(archiveOpen_) {
        const auto where=directory_.empty()?std::string("No archive directory"):"Local: "+pathText(directory_);
        drawArchive({names_,archiveSelected_,archiveFirst_,archiveName_.c_str(),where.c_str(),
                     archiveMessage_.c_str(),sound.enabled(),player_.palette()});
    }
    if(print_.open())print_.draw(player_.palette());
    EndDrawing();return true;
}
} // namespace gg
