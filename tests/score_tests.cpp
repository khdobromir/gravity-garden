#include "score.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

using namespace gg;
namespace {
void require(bool ok,std::string_view message) {
    if(!ok) {std::cerr<<"FAILED: "<<message<<'\n';std::exit(1);}
}
Score one(Tick length=240) {
    Score score;
    score.duration=length;
    require(score.initial.add({{0,0},{1,0},1,1}),"make moving initial body");
    return score;
}
ScoreEvent event(Tick tick,std::uint32_t order,EventKind kind,BodyId body=0) {
    ScoreEvent e;e.tick=tick;e.order=order;e.kind=kind;e.body=body;return e;
}
void sameWorld(const World& a,const World& b) {
    require(std::ranges::equal(a.bodies(),b.bodies()),"body state exact");
    require(a.reference()==b.reference()&&a.followed()==b.followed()&&a.longExposure()==b.longExposure()&&a.phase()==b.phase(),
            "sampling and reference exact");
    for(std::size_t n=0;n<a.bodies().size();++n) {
        const auto& ta=a.trail(n);const auto& tb=b.trail(n);
        require(ta.capacity()==tb.capacity()&&ta.size()==tb.size(),"trail counts exact");
        for(std::size_t j=0;j<ta.size();++j)require(ta[j]==tb[j],"all sampled points exact");
    }
}
void samePlayer(const ScorePlayer& a,const ScorePlayer& b) {
    sameWorld(a.world(),b.world());
    require(std::ranges::equal(a.ids(),b.ids())&&a.tick()==b.tick()&&a.layers()==b.layers()&&
            a.stoppedInk()==b.stoppedInk()&&a.recording()==b.recording()&&a.palette()==b.palette()&&
            a.finished()==b.finished()&&a.failed()==b.failed()&&std::ranges::equal(a.eventResults(),b.eventResults()),
            "all replay state and event outcomes exact");
}
void boundaries() {
    auto score=one(8);
    auto first=event(0,0,EventKind::mass,1);first.mass=2;
    auto impulse=event(1,2,EventKind::impulse,1);impulse.delta={2,0};
    auto mass=event(1,1,EventKind::mass,1);mass.mass=4;
    auto last=event(8,3,EventKind::palette);last.palette=3;
    score.events={last,impulse,first,mass}; // intentionally not ordered
    require(validScore(score),"unsorted input has structurally valid events");
    ScorePlayer p;
    require(!p.advance(1)&&!p.finished(),"a fresh player is not running");
    require(p.reset(score) && p.tick()==0 && p.world().bodies()[0].mass==2,"tick zero applies at reset");
    require(p.eventResults()[0]==EventResult::applied&&p.eventResults()[1]==EventResult::pending,"zero and pending outcomes");
    require(p.advance(0)&&p.tick()==0,"no elapsed ticks does not advance");
    require(p.advance(1)&&p.tick()==1 && p.world().bodies()[0].position.x==dt &&
            p.world().bodies()[0].mass==4 && p.world().bodies()[0].velocity.x==3,
            "tick-one events apply after step, in stable order");
    require(p.advance(1)&&p.world().bodies()[0].position.x==dt+3*dt,"impulse changes subsequent integration");
    require(p.advance(std::numeric_limits<Tick>::max())&&p.finished()&&p.tick()==8&&p.palette()==3,
            "clamp even enormous advance to final tick and execute final event");
    require(p.advance(100)&&p.tick()==8,"finished score does not progress");
    auto invalid=score;invalid.duration=0;
    require(!p.reset(invalid)&&p.finished()&&p.tick()==8,"invalid reset leaves original valid replay untouched");
}
void tieOrder() {
    Score score;score.duration=5;
    auto create=event(2,2,EventKind::create,9);create.initial={{},{1,0},10,1};
    auto kick=event(2,3,EventKind::impulse,9);kick.delta={1,-2};
    auto early=event(2,1,EventKind::remove,9);
    auto irrelevant=event(2,4,EventKind::palette,999);irrelevant.palette=2;
    score.events={kick,irrelevant,early,create};
    ScorePlayer p;
    require(p.seek(score,2)&&p.ids().size()==1&&p.ids()[0]==9&&p.world().bodies()[0].velocity==Vec{2,-2}&&
            p.eventResults()[0]==EventResult::missingBody&&p.eventResults()[2]==EventResult::applied,
            "same-tick execution uses stable tie order, not original vector order or event type");
    require(nextBodyId(score)==10,"unused payload fields do not reserve body IDs");
    std::swap(score.events[0].order,score.events[3].order);
    require(p.seek(score,2)&&p.world().bodies()[0].velocity==Vec{1,0}&&p.eventResults()[1]==EventResult::missingBody,
            "changing same-tick order changes conditional applicability");
}
void identities() {
    auto score=one(10);
    require(score.initial.add({{20,0},{1,0},2,2}),"second body");
    require(score.initial.setReference(Reference::following,1),"starting follows id two");
    auto creation=event(1,4,EventKind::create,9);creation.initial={{-9,3},{0,1},2,3};
    auto mass=event(1,3,EventKind::mass,2);mass.mass=7;
    auto style=event(2,7,EventKind::style,9);style.ink=5;style.style={0x99ccdd,2,1.5,.4,false,true};
    auto followMissing=event(2,8,EventKind::frame,9);followMissing.reference=Reference::following;
    auto second=event(3,9,EventKind::create,10);second.initial={{5,8},{0,0},1,4};
    score.events={followMissing,second,event(1,2,EventKind::remove,1),event(0,1,EventKind::remove,9),
                  mass,creation,event(2,6,EventKind::remove,9),style};
    ScorePlayer p;
    require(p.reset(score)&&p.eventResults().front()==EventResult::missingBody,"target before creation is skipped");
    require(p.advance(1)&&p.ids().size()==2&&p.ids()[0]==2&&p.ids()[1]==9&&p.world().followed()==0&&
            p.world().bodies()[0].mass==7,"removal reindexes following body but stable target still works");
    require(p.advance(2)&&p.ids().size()==2&&p.ids()[1]==10&&p.world().followed()==0,"later body never inherits deleted ID");
    auto results=p.eventResults();
    require(results[4]==EventResult::applied && results[5]==EventResult::missingBody && results[6]==EventResult::missingBody,
            "style/follow after removal are skipped");
    require(nextBodyId(score)==11&&nextEventOrder(score)==10,"ID allocators are monotonic among all retained references");
    auto changed=score;
    changed.events.erase(std::ranges::find(changed.events,std::uint32_t{4},&ScoreEvent::order));
    require(nextBodyId(changed)==11&&validScore(changed),"removing creation leaves temporal dangling references allowed");
    auto orderCollision=score;orderCollision.events.back().order=orderCollision.events.front().order;
    require(!validScore(orderCollision),"duplicate order forbidden anywhere");
    auto duplicate=score;auto again=creation;again.tick=7;again.order=20;duplicate.events.push_back(again);
    require(!validScore(duplicate),"body ID cannot be created twice");
    duplicate=score;duplicate.events.back().kind=EventKind::create;duplicate.events.back().initial={{},{},1,1};duplicate.events.back().body=2;
    require(!validScore(duplicate),"initial ID cannot be reused");
    auto dangling=score;
    dangling.events.push_back(event(9,std::numeric_limits<std::uint32_t>::max(),EventKind::remove,std::numeric_limits<BodyId>::max()));
    require(validScore(dangling)&&nextBodyId(dangling)==0&&nextEventOrder(dangling)==0,"counter exhaustion cannot wrap");
}
void recording() {
    auto score=one(80);
    score.initial.setExposure(true);
    for(int tick=0;tick<17;++tick)require(score.initial.step(),"pre-roll initial state");
    require(score.initial.trail(0).size()==3,"initial source includes prior history");
    auto palette=event(12,4,EventKind::palette);palette.palette=2;
    auto style=event(16,5,EventKind::style,1);style.ink=4;style.style={0,2,1.5,.5,false,true};
    auto frame=event(18,6,EventKind::frame);frame.reference=Reference::barycentric;
    auto inertial=event(40,11,EventKind::frame);inertial.reference=Reference::inertial;
    score.events={event(8,1,EventKind::freeze),event(10,2,EventKind::recordStop),
                  event(11,3,EventKind::recordStop),palette,style,frame,
                  event(20,7,EventKind::freeze),event(21,8,EventKind::freeze),
                  event(30,9,EventKind::recordStart),event(31,10,EventKind::recordStart),inertial,
                  event(48,12,EventKind::recordStop),event(56,13,EventKind::recordStart),event(64,14,EventKind::freeze)};
    ScorePlayer p;
    require(p.reset(score)&&p.world().trail(0).size()==1&&p.world().phase()==0&&
            p.world().bodies()[0]==score.initial.bodies()[0]&&score.initial.trail(0).size()==3,
            "reset clears inherited history without mutating score or coordinates");
    require(p.advance(8)&&p.layers().size()==1&&p.world().trail(0).size()==1,"freeze active ink resets recording");
    const auto frozen=p.layers().front();
    require(frozen.longExposure&&frozen.traces[0].samples.size()==3&&
            frozen.traces[0].samples[1]==frozen.traces[0].samples.back(),"exact sampled tick includes duplicate endpoint");
    require(p.advance(2)&&!p.recording()&&p.stoppedInk()&&p.stoppedInk()->traces[0].samples.size()==2,
            "stop holds visible pending ink and endpoint between ticks");
    const auto held=*p.stoppedInk();
    require(held.traces[0].rgb==paletteRgb(1,0),"held ink fixes original pigment");
    require(p.advance(8)&&p.stoppedInk()==held&&p.layers().front()==frozen&&
            p.palette()==2&&p.world().reference()==Reference::barycentric&&p.world().phase()==0,
            "stopped ink remains fixed during motion, frame, palette and style changes");
    require(p.eventResults()[2]==EventResult::invalidState,"stop while already stopped skips");
    require(p.advance(3)&&!p.stoppedInk()&&p.layers().size()==2&&p.layers()[1]==held&&
            p.eventResults()[7]==EventResult::noInk,"freezing held ink leaves recorder stopped; repeated empty freeze skip");
    require(p.advance(19)&&p.recording()&&p.world().reference()==Reference::inertial,"start again opens clean active recording");
    require(p.advance(8)&&p.stoppedInk()&&p.stoppedInk()->traces[0].rgb==0&&
            p.stoppedInk()->traces[0].opacity==.5&&!p.recording(),"new stroke reflects new fixed RGB and style");
    require(p.advance(8)&&p.recording()&&!p.stoppedInk()&&p.layers().size()==2&&p.world().trail(0).size()==1,
            "restarting discards pending without altering frozen layers");
    require(p.advance(24)&&p.finished()&&p.layers().size()==3&&p.layers()[0]==frozen&&p.layers()[1]==held,
            "later engraving independent of earlier prints");
    auto bare=score;bare.events.clear();
    ScorePlayer motion;require(motion.seek(bare,80),"control take.");
    require(p.world().bodies()[0].position==motion.world().bodies()[0].position&&
            p.world().bodies()[0].velocity==motion.world().bodies()[0].velocity,
            "recording/frame/palette/freeze/style never change dynamics");
    ScorePlayer replay;require(replay.seek(score,80),"seek end");
    samePlayer(p,replay);
    require(replay.seek(score,10)&&!replay.recording()&&replay.stoppedInk()==held&&replay.layers().size()==1,
            "seek backward is exact fresh replay");
}
void partitions() {
    Score score;score.duration=720;score.initial=specimen(1);
    auto impulse=event(37,1,EventKind::impulse,2);impulse.delta={.5,-.2};
    auto mass=event(37,2,EventKind::mass,2);mass.mass=75;
    auto creation=event(41,3,EventKind::create,nextBodyId(score));creation.initial={{20,30},{-2,1},1,3};
    auto style=event(97,5,EventKind::style,creation.body);style.ink=3;style.style.customRgb=0xddaaff;
    auto follow=event(432,10,EventKind::frame,creation.body);follow.reference=Reference::following;
    score.events={creation,impulse,mass,event(96,4,EventKind::remove,1),style,event(151,6,EventKind::freeze),
                  event(278,7,EventKind::recordStop),event(350,8,EventKind::freeze),event(431,9,EventKind::recordStart),follow};
    ScorePlayer a,b,c;require(a.reset(score)&&b.reset(score)&&c.reset(score),"reset frame partitions");
    Clock fast,slow;
    for(int frame=0;frame<180;++frame)require(a.advance(static_cast<Tick>(fast.consume(1.0/60,1))),"60Hz");
    for(int frame=0;frame<90;++frame)require(b.advance(static_cast<Tick>(slow.consume(1.0/30,1))),"30Hz");
    require(c.advance(maxScoreTicks)&&a.finished()&&b.finished()&&c.finished(),"finished all frame partitions");
    samePlayer(a,b);samePlayer(a,c);

    // Copy-edit changes timing, not event identity. Undo with the original
    // value restores exactly the old replay; ongoing players own their take.
    auto edited=score;
    auto moved=std::ranges::find(edited.events,std::uint32_t{1},&ScoreEvent::order);moved->tick=500;
    sortEvents(edited);
    require(std::ranges::find(edited.events,std::uint32_t{1},&ScoreEvent::order)->tick==500,
            "moving event retains stable tie-order");
    ScorePlayer original;require(original.reset(score),"original take");
    score=edited;require(original.advance(maxScoreTicks),"running player isolated from source edits");
    samePlayer(a,original);
    ScorePlayer changed;require(changed.seek(edited,edited.duration),"edited replay");
    require(!std::ranges::equal(changed.world().bodies(),a.world().bodies()),"moving impulse changes actual motion");
}
void limits() {
    auto score=one(100);
    for(std::uint32_t i=1;i<=5;++i)score.events.push_back(event(i*10,i,EventKind::freeze));
    ScorePlayer p;require(p.seek(score,50)&&p.layers().size()==maxFrozenLayers&&
                          p.eventResults()[4]==EventResult::limitReached&&hasLayerInk(p.world()),
                          "freeze at layer cap does not erase live ink");
    score.events.push_back(event(60,6,EventKind::recordStop));
    score.events.push_back(event(70,7,EventKind::freeze));
    require(p.seek(score,60)&&p.stoppedInk(),"stop with layers already at cap");
    const auto held=*p.stoppedInk();
    require(p.advance(10)&&p.stoppedInk()==held&&p.eventResults()[6]==EventResult::limitReached,
            "freeze at layer cap does not erase held ink");
    score.events.clear();
    for(std::size_t n=1;n<maxBodies;++n)require(score.initial.add({{static_cast<double>(n),0},{},1,1}),"fill initial bodies");
    auto create=event(0,1,EventKind::create,maxBodies+1);create.initial={{},{},1,1};
    score.events={create,event(0,2,EventKind::remove,maxBodies+1),event(0,3,EventKind::remove,1)};
    auto newBody=create;newBody.order=4;newBody.body=maxBodies+2;score.events.push_back(newBody);
    require(p.reset(score)&&p.ids().size()==maxBodies&&p.ids().back()==maxBodies+2&&
            p.eventResults()[0]==EventResult::limitReached&&p.eventResults()[1]==EventResult::missingBody,
            "capacity skip has no accidental ID and later creation works after removal");

    score=one(100);
    auto invalid=event(0,1,EventKind::impulse,1);invalid.delta.x=std::numeric_limits<double>::quiet_NaN();
    score.events={invalid};require(!validScore(score),"NaN impulse rejected");
    invalid=event(101,1,EventKind::remove,1);score.events={invalid};require(!validScore(score),"event after duration rejected");
    score.events={event(1,1,EventKind::remove)};require(!validScore(score),"target zero rejected");
    score.events={event(1,1,static_cast<EventKind>(100))};require(!validScore(score),"unknown event kind rejected");
    invalid=event(0,1,EventKind::style,1);invalid.style.width=4;score.events={invalid};require(!validScore(score),"bad style rejected");
    invalid=event(0,1,EventKind::frame);invalid.reference=Reference::following;score.events={invalid};require(!validScore(score),"follow without target rejected");
    invalid=event(0,1,EventKind::palette);invalid.palette=99;score.events={invalid};require(!validScore(score),"bad palette rejected");
    invalid=event(0,1,EventKind::mass,1);invalid.mass=-1;score.events={invalid};require(!validScore(score),"bad mass rejected");
    invalid=event(0,1,EventKind::create,2);invalid.initial={{1e13,0},{},1,1};
    score.events={invalid};require(!validScore(score),"input coordinates bounded");
    score.events.clear();
    for(std::size_t n=0;n<maxScoreEvents;++n)score.events.push_back(event(50,static_cast<std::uint32_t>(n),EventKind::remove,42));
    require(validScore(score),"accept maximum event count");
    score.events.push_back(event(50,static_cast<std::uint32_t>(maxScoreEvents),EventKind::recordStop));
    require(!validScore(score),"event limit");
    score.events.clear();score.duration=maxScoreTicks;require(validScore(score),"duration cap inclusive");
    ++score.duration;require(!validScore(score),"duration cap enforced");
    std::cout<<"bounded score: "<<maxScoreTicks<<" ticks, "<<maxScoreEvents<<" events, "<<maxBodies<<" bodies, "<<maxFrozenLayers<<" frozen layers\n";
}
} // namespace
int main() {
    boundaries();tieOrder();identities();recording();partitions();limits();
    std::cout<<"passed: exact tick/tie ordering, stable IDs, physical events, recording, freeze, palette/frame/style, partition invariance, seek and limits\n";
}
