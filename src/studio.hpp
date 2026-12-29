#pragma once

#include "archive.hpp"
#include "canvas.hpp"
#include "export.hpp"
#include "sound.hpp"

namespace gg {

struct PrintRequest { int width,height; bool heads; };
class PrintOptions {
    bool open_{};
    int width_=1920,height_=1080,focus_{};
    bool heads_=true;
    std::string input_,message_;
public:
    void begin(bool heads);
    [[nodiscard]] bool open()const {return open_;}
    [[nodiscard]] bool editing()const {return focus_!=0;}
    std::optional<PrintRequest> input(Vector2 mouse,bool click);
    void draw(int palette)const;
    void report(std::string message) {message_=std::move(message);}
};

// Redraw vector geometry at the requested dimensions, never upscale the
// window framebuffer. A held (stopped) recording is separate from live ink.
std::expected<std::filesystem::path,std::string> exportPrint(
    const std::filesystem::path& directory,const World& world,std::span<const FrozenLayer> layers,
    const FrozenLayer* held,bool recording,const View& view,int palette,PrintRequest request);

class ScoreStudio {
    World source_;
    View sourceView_;
    int sourcePalette_{};
    Score score_;
    ScorePlayer player_;
    View view_;
    Clock clock_;
    std::optional<Score> undo_;
    std::optional<ScoreEvent> draft_;
    bool editingExisting_{},playing_{},artOnly_{},exportPending_{};
    int selected_=-1,rate_=2;
    std::size_t first_{};
    std::optional<ScoreField> inputField_;
    std::string input_,message_,practice_;
    bool archiveOpen_{};
    std::vector<std::string> names_;
    int archiveSelected_=-1,archiveFirst_{};
    std::string archiveName_,archiveMessage_;
    const std::filesystem::path directory_=archiveDirectory();
    PrintOptions print_;
    static constexpr std::array<double,5> speeds_{.25,.5,1,2,4};

    [[nodiscard]] ScoreHud hud()const;
    void say(std::string text) {message_=std::move(text);}
    bool replace(Score score,Tick at,bool remember);
    void seek(Tick tick);
    void play();
    void fit();
    void select(int index);
    [[nodiscard]] ScoreEvent makeEvent(EventKind kind,Tick tick,std::uint32_t order)const;
    void beginDraft(bool existing);
    void applyDraft();
    void deleteEvent();
    void stepField(ScoreField field,int direction);
    bool setNumber(ScoreField field,double value);
    void fieldInput();
    void newScore();
    void loadDemo(int index);
    void refreshArchive();
    void openArchive();
    void archiveInput(Vector2 mouse,bool click,Soundscape& sound);
    void save();
    void quickExport();
    void customExport(PrintRequest request);
    void input(ScoreHit hit,Vector2 mouse,bool click);
    void navigate(Vector2 mouse);
    [[nodiscard]] int selectedBody()const;
public:
    ScoreStudio(const World& world,const View& view,int palette);
    void setSource(const World& world,const View& view,int palette);
    bool load(const GardenRecord& record);
    void resume() {clock_.reset();}
    [[nodiscard]] bool textFocused()const {return archiveOpen_||inputField_.has_value()||print_.open();}
    // false means return to the suspended free garden, not quit the client.
    bool frame(Soundscape& sound);
};
} // namespace gg
