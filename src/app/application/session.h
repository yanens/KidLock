#pragma once
#include "../../common/protocol/protocol.h"

namespace kidlock {
// Display-thread-owned monotonic interaction timer. Safety belongs to InputHost.
// Restart is unavailable in Bounded sessions: the host safety deadline is fixed when the
// session is armed, so restarting play could not extend it. Start a new session instead.
class PlaySession final {
    uint32_t seconds_=300;
    uint64_t started_=0;
    bool active_=false,rest_=false,menu_=false,restartAllowed_=true;
    unsigned selection_=0;
    bool Enabled(unsigned index) const noexcept { return index<3 && (index!=1 || restartAllowed_); }
public:
    explicit PlaySession(uint32_t seconds=300,bool restartAllowed=true)
        :seconds_(seconds),restartAllowed_(restartAllowed) {}
    bool restartAllowed() const noexcept { return restartAllowed_; }
    bool enabled(unsigned index) const noexcept { return Enabled(index); }
    uint32_t seconds() const noexcept { return seconds_; }
    void Activate(uint64_t now) noexcept { if (!active_) { active_=true; started_=now; } }
    bool Update(uint64_t now) noexcept {
        if (active_ && !rest_ && seconds_ && now-started_>=uint64_t(seconds_)*1000) {
            rest_=true; return true;
        }
        return false;
    }
    void ToggleMenu() noexcept { menu_=!menu_; selection_=0; }
    void CloseMenu() noexcept { menu_=false; }
    void Select(unsigned index) noexcept { if (Enabled(index)) selection_=index; }
    void Step(int step) noexcept {
        for (int i=0;i<3;++i) {
            selection_=static_cast<unsigned>((static_cast<int>(selection_)+step+3)%3);
            if (Enabled(selection_)) return;
        }
    }
    bool Restart(uint64_t now) noexcept {
        if (!restartAllowed_) return false;
        started_=now; rest_=false; menu_=false; return true;
    }
    bool rest() const noexcept { return rest_; }
    bool menu() const noexcept { return menu_; }
    bool animating() const noexcept { return active_ && !rest_ && !menu_; }
    unsigned selection() const noexcept { return selection_; }
};
// What the parent panel shows while a PIN is being entered. Never holds the digits.
struct PinPrompt {
    bool active=false,wrong=false;
    unsigned digits=0;
    uint32_t waitSeconds=0;
};
// Parent menu card geometry shared by drawing and hit testing.
struct ParentPanel {
    struct Box { float left,top,right,bottom; };
    static constexpr float cardWidth=460,cardHeight=316;
    float left,top,width=cardWidth,height=cardHeight;
    static ParentPanel Center(float width,float height) noexcept {
        return {(width-cardWidth)*0.5f,(height-cardHeight)*0.5f};
    }
    Box Button(unsigned index) const noexcept {
        const float y=top+76+static_cast<float>(index)*58;
        return {left+28,y,left+width-28,y+46};
    }
    int Hit(float x,float y) const noexcept {
        for (unsigned i=0;i<3;++i) {
            const auto b=Button(i);
            if (x>=b.left && x<=b.right && y>=b.top && y<=b.bottom) return static_cast<int>(i);
        }
        return -1;
    }
};
}