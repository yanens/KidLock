#pragma once
#include "../../common/platform/pipe.h"
#include <atomic>
#include <thread>
#include <vector>
#include <algorithm>
#include <memory>
#include <optional>
#include "monitors.h"
#include "../scenes/scene_registry.h"
#include "../rendering/surfaces.h"
#include "../rendering/frame_pacer.h"
#include "../application/pin.h"
#include "../audio/audio.h"
#include "input_mapping.h"
#include "../../input-host/input/core.h"

namespace kidlock {
struct OverlayOptions {
    Mode mode=Mode::Keyboard;
    float sensitivity=0.8f;
    bool pointer=true,keyboardEffects=true,mouseEffects=true;
    bool supervised=true;
    uint32_t durationSeconds=300;
    Language language=Language::System;
    bool restartAllowed=true;
    SceneId scene=SceneId::BalloonGarden;
    Intensity intensity=Intensity::Gentle;
    AgeProfile age=AgeProfile::Baby;
    bool prompts=true;
    PointerStyle pointerStyle=PointerStyle::SoftCircle;
    unsigned pointerSize=1;
    audio::AudioSettings audio;     // disabled by default; never needed for safety
    DisplayMode display=DisplayMode::Primary;
    std::wstring monitor;
    std::optional<PinRecord> pin;   // Present only when the optional parent PIN is enabled.
};
// Protective display: one topmost window per monitor, owned by a dedicated display thread
// that stays responsive even if the parent UI thread stalls. Covering every monitor is a
// safety requirement; the display mode only chooses where the interactive scene appears.
// Emergency recovery never passes through this class: it lives in InputHost.
// Counts collected on the display thread for app.log. Never contents of input.
struct OverlayDiagnostics {
    uint64_t inputDropped=0,staleDropped=0,cuesDropped=0,targetsRecreated=0;
    bool audioRequested=false;
    audio::AudioStats audio;
    bool audioChanged=false;            // Ctrl + Shift + Up / Down changed the volume
    audio::AudioSettings finalAudio;    // settings at the end of the session
};
// Emergency recovery never passes through this class: it lives in InputHost. Animation
// and audio are owned by the display thread and are torn down when it stops; neither is
// on the path of any recovery deadline.
class Overlays final {
    struct Window {
        HWND hwnd{};
        Monitor monitor{};
        bool interactive=false;
        std::unique_ptr<Scene> scene;
        std::unique_ptr<HwndSurface> surface;
    };
    OverlayOptions options_;
    Handle stop_{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
    Handle ready_{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
    Handle inputReady_{CreateEventW(nullptr,FALSE,FALSE,nullptr)};
    SRWLOCK inputLock_=SRWLOCK_INIT;
    Queue<Input,128> input_;
    PlaySession play_;
    std::atomic<bool> parentToggle_{false};
    std::atomic<int> volumeDelta_{0};   // pending Ctrl + Shift + Up / Down steps
    std::atomic<bool> interacting_{false};
    std::atomic<uint64_t> frames_{0};
    std::atomic<bool> covered_{false},failed_{false},cancelled_{false},fellBack_{false};
    std::atomic<uint64_t> pulse_{Now()},displayPulse_{0};
    std::atomic<uint64_t> inputDropped_{0};
    OverlayDiagnostics diagnostics_;   // written by the display thread before it exits
    // Display-thread ownership only below this line.
    std::unique_ptr<GraphicsResources> graphics_;
    std::vector<Window> windows_;
    size_t focus_=0,pointerWindow_=0;
    PinPrompt pinPrompt_;
    PinBuffer pinDigits_;
    PinThrottle pinThrottle_;
    unsigned pendingAction_=0;
    FramePacer framePacer_;
    FrameTimer frameTimer_;
    int64_t lastFrame_=RenderNanoseconds();
    bool dirty_=true;
    std::unique_ptr<audio::AudioEngine> audio_;
    RandomInstrument instruments_{static_cast<uint32_t>(Now())};
    unsigned pendingNotes_=0;
    bool volumeChanged_=false;
    uint64_t volumeHudUntil_=0;
    static constexpr uint64_t volumeHudMs=1500;
    wchar_t volumeHud_[64]{};
    uint64_t staleDropped_=0;
    std::thread thread_;

    Window* Find(HWND hwnd) noexcept {
        for (auto& window:windows_) if (window.hwnd==hwnd) return &window;
        return nullptr;
    }
    Scene& Focus() noexcept { return *windows_[focus_].scene; }
    void Populate(Window& window) {
        const float width=DipExtent(window.monitor.width(),window.monitor.dpi);
        const float height=DipExtent(window.monitor.height(),window.monitor.dpi);
        window.scene=CreateScene(options_.scene,SceneConfig{options_.intensity,options_.age,options_.prompts});
        window.scene->Resize(width,height);
        if (window.interactive) window.scene->Seed();
    }
    void Silence() noexcept {
        pendingNotes_=0;
        if (audio_) audio_->Cancel();
        for (auto& window:windows_) if (window.scene) window.scene->cues().Clear();
    }
    void Execute(unsigned action) noexcept {
        if (action==1) {
            if (!play_.Restart(Now())) return;
            try { for (auto& window:windows_) if (window.interactive) Populate(window); }
            catch (...) { failed_.store(true); covered_.store(false); }
        }
        if (action==2) { Silence(); cancelled_.store(true); covered_.store(false); }
    }
    void ClosePin() noexcept { pinDigits_.Clear(); pinPrompt_=PinPrompt{}; }
    void ParentAction(unsigned action) noexcept {
        if (!play_.enabled(action)) return;
        dirty_=true;
        if (action==0) { play_.CloseMenu(); return; }
        if (options_.pin) {
            // The PIN guards only Restart and End. Suppression stays armed while it is typed.
            pendingAction_=action; ClosePin(); pinPrompt_.active=true;
            pinPrompt_.waitSeconds=pinThrottle_.WaitSeconds(Now());
            return;
        }
        Execute(action);
    }
    void PinKey(uint32_t vk) noexcept {
        if (vk==VK_ESCAPE) { ClosePin(); return; }
        if (vk==VK_BACK) { pinDigits_.Back(); pinPrompt_.wrong=false; }
        else if (vk==VK_RETURN) {
            const uint64_t now=Now();
            pinPrompt_.waitSeconds=pinThrottle_.WaitSeconds(now);
            if (pinPrompt_.waitSeconds) { pinDigits_.Clear(); pinPrompt_.digits=0; return; }
            const bool accepted=VerifyPin(*options_.pin,pinDigits_.view());
            pinDigits_.Clear();
            if (accepted) { pinThrottle_.Success(); ClosePin(); Execute(pendingAction_); return; }
            pinThrottle_.Failure(now);
            pinPrompt_.wrong=true;
            pinPrompt_.waitSeconds=pinThrottle_.WaitSeconds(now);
        } else if (const wchar_t digit=DigitFromKey(vk)) {
            if (!pinPrompt_.waitSeconds && pinDigits_.Add(digit)) pinPrompt_.wrong=false;
        }
        pinPrompt_.digits=static_cast<unsigned>(pinDigits_.size());
    }
    bool KeyDown(const Input& event) const noexcept {
        return (event.message==WM_KEYDOWN || event.message==WM_SYSKEYDOWN) && !event.repeat;
    }
    void PointerEvent(const Input& event) noexcept {
        const bool trail=options_.mouseEffects && !play_.menu();
        if (event.coordinateMode==1) {
            windows_[pointerWindow_].scene->Pointer(static_cast<float>(event.x)*options_.sensitivity,
                static_cast<float>(event.y)*options_.sensitivity,true,trail);
            return;
        }
        for (size_t i=0;i<windows_.size();++i) {
            auto& window=windows_[i];
            if (!window.interactive) continue;
            const auto point=ToSceneDip(event.x,event.y,window.monitor.bounds,window.monitor.dpi);
            if (!point.inside) continue;
            // The parent panel lives on the focus monitor; keep its pointer there while open.
            if (play_.menu() && i!=focus_) return;
            pointerWindow_=i;
            window.scene->Pointer(point.x,point.y,false,trail);
            return;
        }
    }
    // Pointer moves are coalesced: within one input frame only the latest absolute position
    // (or the summed relative motion) is applied, right before the next discrete event.
    struct PendingMove { Input event{}; bool pending=false; };
    void FlushMove(PendingMove& move) noexcept {
        if (move.pending) { PointerEvent(move.event); move.pending=false; }
    }
    InteractionOutcome Interact(const Interaction& interaction) noexcept {
        auto& scene=*windows_[pointerWindow_].scene;
        return windows_[pointerWindow_].interactive?scene.Interact(interaction):InteractionOutcome::None;
    }
    // Ctrl + Shift + Up / Down: the engine is created on first use even when sound was off,
    // because a raise turns sound on. The new value is saved by the UI thread afterwards.
    void Volume(int delta) noexcept {
        try { if (!audio_) audio_=std::make_unique<audio::AudioEngine>(options_.audio); }
        catch (...) { return; }
        options_.audio=audio_->AdjustVolume(delta);
        volumeChanged_=true; volumeHudUntil_=Now()+volumeHudMs; dirty_=true;
        if (options_.audio.Audible() && play_.animating()) ++pendingNotes_;   // confirmation note
    }
    void InputFrame() noexcept {
        if (parentToggle_.exchange(false) && interacting_.load() && !pinPrompt_.active) {
            play_.ToggleMenu(); pointerWindow_=focus_; dirty_=true;
            if (play_.menu()) Silence();
        }
        if (const int delta=volumeDelta_.exchange(0); delta && interacting_.load()) Volume(delta);
        if (!TryAcquireSRWLockExclusive(&inputLock_)) return;
        Input event{};
        PendingMove move;
        const uint64_t now=Now();
        for (int i=0;i<128 && input_.Pop(event);++i) {
            if (!interacting_.load()) continue;
            if (event.type==InputType::Key && play_.menu()) {
                if (KeyDown(event)) {
                    if (pinPrompt_.active) PinKey(event.vk);
                    else if (event.vk==VK_UP) play_.Step(-1);
                    else if (event.vk==VK_DOWN || event.vk==VK_TAB) play_.Step(1);
                    else if (event.vk==VK_ESCAPE) play_.CloseMenu();
                    else if (event.vk==VK_RETURN) ParentAction(play_.selection());
                    dirty_=true;
                }
                continue;
            }
            if (!play_.animating() && !play_.menu()) continue;
            dirty_=true;
            if (event.type==InputType::Move) {
                if (move.pending) CoalesceMove(move.event,move.pending,event); else { move.event=event; move.pending=true; }
                continue;
            }
            FlushMove(move);
            if (play_.menu()) {
                // Parent menu clicks are never treated as stale cosmetic input.
                if (event.type!=InputType::Button || event.message!=WM_LBUTTONDOWN || pinPrompt_.active) continue;
                auto& scene=Focus();
                const auto panel=ParentPanel::Center(scene.width(),scene.height());
                const int hit=panel.Hit(scene.pointerX(),scene.pointerY());
                if (hit>=0) ParentAction(static_cast<unsigned>(hit));
                continue;
            }
            const auto interaction=input_mapping::ToInteraction(event,now);
            if (!interaction) { if (input_mapping::Stale(event,now)) ++staleDropped_; continue; }
            // One instrument note per accepted key press or click, however many monitors.
            bool note=false;
            if (event.type==InputType::Key) {
                if (options_.keyboardEffects) for (auto& window:windows_) if (window.interactive)
                    note=PlaysNote(interaction->kind,window.scene->Interact(*interaction)) || note;
            } else if (options_.mouseEffects) note=PlaysNote(interaction->kind,Interact(*interaction));
            if (note) ++pendingNotes_;
        }
        FlushMove(move);
        ReleaseSRWLockExclusive(&inputLock_);
    }
    // Accepted key presses and clicks play one random instrument note through the optional
    // audio engine, only during active play. Scene cues are discarded so nothing doubles.
    // Audio failures are counted and never stop the session.
    void Sounds() noexcept {
        for (auto& window:windows_) if (window.scene) window.scene->cues().Clear();
        if (!audio_ || !play_.animating()) { pendingNotes_=0; return; }
        const uint64_t now=Now();
        for (unsigned i=0;i<pendingNotes_ && i<audio::SoundPolicy::queueLimit;++i)
            audio_->Request(instruments_.Next(),now);
        pendingNotes_=0;
        try { audio_->Pump(); } catch (...) { audio_.reset(); }
    }
    const wchar_t* VolumeHud() noexcept {
        if (!volumeHudUntil_) return nullptr;
        if (options_.audio.Audible()) swprintf_s(volumeHud_,Tr(Text::VolumeHud,options_.language),options_.audio.volume);
        else wcscpy_s(volumeHud_,Tr(Text::VolumeHudMuted,options_.language));
        return volumeHud_;
    }
    const wchar_t* Caption(size_t index) const noexcept {
        if (index==focus_) return options_.supervised?Tr(Text::TestOnly,options_.language):Tr(Text::SessionHint,options_.language);
        return windows_[index].interactive?nullptr:Tr(Text::SecondaryCaption,options_.language);
    }
    void Paint(Window& window) {
        if (!window.surface || !window.scene) return;
        const size_t index=static_cast<size_t>(&window-windows_.data());
        const bool focus=index==focus_;
        FrameView view;
        view.caption=Caption(index);
        view.objects=window.interactive;
        view.pointer=window.interactive && options_.mode!=Mode::Keyboard && options_.pointer && index==pointerWindow_;
        view.pointerStyle=options_.pointerStyle;
        view.pointerScale=PointerScale(options_.pointerSize);
        view.captionBottom=focus && !options_.supervised;
        view.session=focus?&play_:nullptr;
        view.pin=focus?&pinPrompt_:nullptr;
        view.language=options_.language;
        if (focus) view.volumeHud=VolumeHud();
        window.surface->Render(*window.scene,view);
        if (focus) frames_.store(window.surface->frames());
    }
    static LRESULT CALLBACK Procedure(HWND window,UINT message,WPARAM w,LPARAM l) noexcept {
        auto* self=reinterpret_cast<Overlays*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if (message==WM_NCCREATE) {
            self=static_cast<Overlays*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(window,message,w,l);
        switch (message) {
        case WM_SYSCOMMAND:
            if (!self->options_.supervised && self->interacting_.load() &&
                (w&0xFFF0)==SC_SCREENSAVE && !(w&SCF_ISSECURE)) return 0;
            break;
        case WM_CLOSE:
            self->cancelled_.store(true); self->covered_.store(false); return 0;
        case WM_LBUTTONUP:
            // Keyboard-only sessions leave the mouse free; a click ends the session.
            if (self->options_.mode==Mode::Keyboard) {
                self->cancelled_.store(true); self->covered_.store(false);
            }
            return 0;
        case WM_SETCURSOR:
            if (self->interacting_.load() && self->options_.mode!=Mode::Keyboard) {
                SetCursor(nullptr); return TRUE;
            }
            break;
        // Conservative topology handling: any display, DPI or session-end change during a
        // session ends it. The parent can start again on the new topology.
        case WM_DISPLAYCHANGE: case WM_DPICHANGED: case WM_ENDSESSION:
            self->failed_.store(true); self->covered_.store(false); return 0;
        case WM_QUERYENDSESSION:
            self->failed_.store(true); self->covered_.store(false); return TRUE;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT paint{}; BeginPaint(window,&paint);
            try { if (auto* surface=self->Find(window)) self->Paint(*surface); }
            catch (...) { self->failed_.store(true); self->covered_.store(false); }
            EndPaint(window,&paint); return 0;
        }
        default: break;
        }
        return DefWindowProcW(window,message,w,l);
    }
    bool Verify() {
        const auto monitors=Monitors();
        if (monitors.size()!=windows_.size()) return false;
        for (const auto& window:windows_) {
            RECT actual{};
            if (!IsWindowVisible(window.hwnd) || !GetWindowRect(window.hwnd,&actual) ||
                !SameRect(actual,window.monitor.bounds)) return false;
            if (std::none_of(monitors.begin(),monitors.end(),[&](const Monitor& monitor) {
                return SameRect(monitor.bounds,window.monitor.bounds) &&
                       monitor.primary==window.monitor.primary;
            })) return false;
        }
        const HWND foreground=GetForegroundWindow();
        return std::any_of(windows_.begin(),windows_.end(),
            [&](const Window& window) { return window.hwnd==foreground; });
    }
    bool AnyBusy() const noexcept {
        return std::any_of(windows_.begin(),windows_.end(),
            [](const Window& window) { return window.interactive && window.scene->Busy(); });
    }
    void Run() noexcept {
        struct DisplayPower {
            bool held=false;
            void Acquire() {
                if (!SetThreadExecutionState(ES_CONTINUOUS|ES_DISPLAY_REQUIRED|ES_SYSTEM_REQUIRED))
                    throw std::runtime_error("Display power request failed.");
                held=true;
            }
            ~DisplayPower() { if (held) SetThreadExecutionState(ES_CONTINUOUS); }
        } power;
        try {
            if (!SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
                throw std::runtime_error("Display DPI context failed.");
            graphics_=std::make_unique<GraphicsResources>();
            WNDCLASSEXW cls{}; cls.cbSize=sizeof(cls);
            cls.lpfnWndProc=Procedure; cls.hInstance=GetModuleHandleW(nullptr);
            cls.lpszClassName=L"KidLock.ProtectiveOverlay";
            cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
            if (!RegisterClassExW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
                throw std::runtime_error("Overlay class unavailable.");
            const auto monitors=Monitors();
            const auto plan=PlanInteractive(monitors,options_.display,options_.monitor);
            fellBack_.store(plan.fellBack);
            focus_=pointerWindow_=plan.focus;
            windows_.reserve(monitors.size());
            for (size_t i=0;i<monitors.size();++i) {
                const auto& monitor=monitors[i];
                if (!ValidRect(monitor.bounds)) throw std::runtime_error("Invalid monitor bounds.");
                const auto& r=monitor.bounds;
                HWND window=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,cls.lpszClassName,
                    L"KidLock Protective Display",WS_POPUP,r.left,r.top,r.right-r.left,r.bottom-r.top,
                    nullptr,nullptr,cls.hInstance,this);
                if (!window) throw std::runtime_error("Overlay creation failed.");
                Window entry;
                entry.hwnd=window;
                entry.monitor=monitor;
                entry.monitor.dpi=GetDpiForWindow(window);
                entry.interactive=plan.interactive[i];
                entry.surface=std::make_unique<HwndSurface>(window,*graphics_);
                Populate(entry);
                windows_.push_back(std::move(entry));
            }
            for (const auto& window:windows_) { ShowWindow(window.hwnd,SW_SHOWNOACTIVATE); UpdateWindow(window.hwnd); }
            if (!SetForegroundWindow(windows_[focus_].hwnd))
                throw std::runtime_error("Protective display focus unavailable.");
            covered_.store(Verify());
            displayPulse_.store(Now());
            // Lazy: the engine object exists only when enabled; the device opens on first sound.
            if (options_.audio.Audible()) audio_=std::make_unique<audio::AudioEngine>(options_.audio);
            if (!covered_.load()) throw std::runtime_error("Display coverage unavailable.");
            SetEvent(ready_.get());
            while (WaitForSingleObject(stop_.get(),0)==WAIT_TIMEOUT &&
                   !failed_.load() && !cancelled_.load()) {
                if (Now()-pulse_.load()>=1000 || !Verify()) { failed_.store(true); break; }
                displayPulse_.store(Now());
                if (interacting_.load()) {
                    play_.Activate(Now());
                    if (!options_.supervised && !power.held) power.Acquire();
                }
                if (play_.Update(Now())) { ClosePin(); Silence(); dirty_=true; }
                if (pinPrompt_.active) {
                    const auto wait=pinThrottle_.WaitSeconds(Now());
                    if (wait!=pinPrompt_.waitSeconds) { pinPrompt_.waitSeconds=wait; dirty_=true; }
                }
                if (!play_.menu() && pinPrompt_.active) ClosePin();
                if (volumeHudUntil_ && Now()>=volumeHudUntil_) { volumeHudUntil_=0; dirty_=true; }
                InputFrame();
                Sounds();
                const auto now=RenderNanoseconds();
                const bool playing=play_.animating();
                if (playing) {
                    const double elapsed=static_cast<double>(now-lastFrame_)/1000000000.0;
                    for (auto& window:windows_) if (window.interactive) window.scene->Update(elapsed);
                }
                lastFrame_=now;
                framePacer_.Rate(ChooseFrameRate(playing,AnyBusy()));
                if (framePacer_.Due(now) && (dirty_ || playing)) {
                    for (const auto& window:windows_) if (window.interactive || dirty_)
                        InvalidateRect(window.hwnd,nullptr,FALSE);
                    dirty_=false; framePacer_.Presented(now);
                }
                frameTimer_.Schedule(framePacer_.WaitNanoseconds(RenderNanoseconds(),playing || dirty_));
                const HANDLE events[]={stop_.get(),inputReady_.get(),frameTimer_.get()};
                const DWORD wait=MsgWaitForMultipleObjects(3,events,FALSE,100,QS_ALLINPUT);
                if (wait==WAIT_FAILED) throw std::runtime_error("Display wait failed.");
                MSG message{};
                for (int i=0;i<64 && PeekMessageW(&message,nullptr,0,0,PM_REMOVE);++i) {
                    if (message.message==WM_QUIT) { failed_.store(true); break; }
                    TranslateMessage(&message); DispatchMessageW(&message);
                }
            }
        } catch (...) { failed_.store(true); }
        covered_.store(false);
        // Audio stops first and immediately; it is never waited on by recovery.
        if (audio_) { audio_->Cancel(); diagnostics_.audio=audio_->stats(); }
        diagnostics_.audioRequested=options_.audio.Audible() || (audio_ && audio_->stats().started);
        audio_.reset();
        diagnostics_.audioChanged=volumeChanged_;
        diagnostics_.finalAudio=options_.audio;
        diagnostics_.inputDropped=inputDropped_.load();
        diagnostics_.staleDropped=staleDropped_;
        for (const auto& window:windows_) {
            if (window.scene) diagnostics_.cuesDropped+=window.scene->cues().dropped();
            if (window.surface) diagnostics_.targetsRecreated+=window.surface->recreated();
        }
        ClosePin();
        for (const auto& window:windows_) DestroyWindow(window.hwnd);
        windows_.clear();
        graphics_.reset();
        SetEvent(ready_.get());
    }
public:
    explicit Overlays(OverlayOptions options)
        :options_(std::move(options)),play_(options_.durationSeconds,options_.restartAllowed) {
        if (!stop_.valid() || !ready_.valid() || !inputReady_.valid()) throw std::runtime_error("Overlay events unavailable.");
        thread_=std::thread([this] { Run(); });
    }
    Overlays(const Overlays&)=delete;
    Overlays& operator=(const Overlays&)=delete;
    ~Overlays() { SetEvent(stop_.get()); if (thread_.joinable()) thread_.join(); }
    bool covered() const noexcept { return covered_.load() && !failed_.load() && !cancelled_.load() &&
        Now()-displayPulse_.load()<300; }
    bool failed() const noexcept { return failed_.load(); }
    bool cancelled() const noexcept { return cancelled_.load(); }
    bool fellBack() const noexcept { return fellBack_.load(); }
    bool initialized() const noexcept { return WaitForSingleObject(ready_.get(),0)==WAIT_OBJECT_0; }
    void Feed(const Input& event) noexcept {
        if (input_mapping::IsParentChord(event)) {
            parentToggle_.store(true); SetEvent(inputReady_.get()); return;
        }
        // Volume keys never reach a scene. The supervised Safety Check stays silent.
        if (const int step=input_mapping::VolumeStep(event)) {
            if (!options_.supervised) { volumeDelta_.fetch_add(step); SetEvent(inputReady_.get()); }
            return;
        }
        if (!TryAcquireSRWLockExclusive(&inputLock_)) { inputDropped_.fetch_add(1); return; }
        // Dropped animation input never changes suppression/recovery.
        if (!input_.Push(event)) inputDropped_.fetch_add(1);
        ReleaseSRWLockExclusive(&inputLock_);
        SetEvent(inputReady_.get());
    }
    // Stops the display thread (if still running) and returns its counters.
    OverlayDiagnostics Finish() noexcept {
        Stop();
        if (thread_.joinable()) thread_.join();
        return diagnostics_;
    }
    uint64_t frames() const noexcept { return frames_.load(); }
    void Interactive(bool value) noexcept { interacting_.store(value); }
    void Pulse() noexcept { pulse_.store(Now()); }
    void Stop() noexcept { covered_.store(false); SetEvent(stop_.get()); }
};
}
