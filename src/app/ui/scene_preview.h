#pragma once
#include "../scenes/scene_registry.h"
#include "../rendering/surfaces.h"
#include "../rendering/frame_pacer.h"
#include "../display/monitors.h"
#include "../audio/audio.h"
#include "../../common/platform/files.h"
#include <fstream>
#include <psapi.h>
#include <windowsx.h>
#include <memory>

namespace kidlock {
inline Text SceneTitleText(SceneId id) noexcept {
    switch (id) {
    case SceneId::AnimalForest: return Text::SceneForest;
    case SceneId::OceanWorld: return Text::SceneOcean;
    default: return Text::SceneBalloon;
    }
}
inline Text SceneDescriptionText(SceneId id) noexcept {
    switch (id) {
    case SceneId::AnimalForest: return Text::DescForest;
    case SceneId::OceanWorld: return Text::DescOcean;
    default: return Text::DescBalloon;
    }
}
inline Text IntensityText(Intensity intensity) noexcept {
    switch (intensity) {
    case Intensity::Normal: return Text::Normal;
    case Intensity::Lively: return Text::Lively;
    default: return Text::Gentle;
    }
}
inline Text AgeText(AgeProfile age) noexcept {
    switch (age) {
    case AgeProfile::Toddler: return Text::AgeToddler;
    case AgeProfile::Explorer: return Text::AgeExplorer;
    default: return Text::AgeBaby;
    }
}
// Presentation choices shared by the windowed preview and Child Mode.
struct PreviewOptions {
    bool pointer=true,keyboardEffects=true,mouseEffects=true;
    PointerStyle pointerStyle=PointerStyle::SoftCircle;
    unsigned pointerSize=1;
    audio::AudioSettings audio;     // the preview may play sounds only for the parent's own input
};
// Windowed scene preview. It never installs hooks or registers raw input: it only reacts
// to ordinary window messages, so the desktop stays fully usable.
class ScenePreview final {
    HWND window_=nullptr;
    SceneId id_=SceneId::BalloonGarden;
    SceneConfig config_{};
    Language language_=Language::System;
    PreviewOptions options_;
    std::unique_ptr<GraphicsResources> graphics_;
    std::unique_ptr<Scene> scene_;
    std::unique_ptr<HwndSurface> surface_;
    std::unique_ptr<audio::AudioEngine> audio_;
    RandomInstrument instruments_{static_cast<uint32_t>(GetTickCount64())};
    bool visible_=false;
    uint64_t volumeHudUntil_=0;
    wchar_t volumeHud_[64]{};
    uint64_t previous_=GetTickCount64();
    bool failed_=false; UINT interval_=33;
    // Scene cues are discarded; an accepted key press or click plays one instrument note.
    void Sounds(bool note) noexcept {
        scene_->cues().Clear();
        if (!audio_ || !note) return;
        audio_->Request(instruments_.Next(),GetTickCount64());
        try { audio_->Pump(); } catch (...) { audio_.reset(); }
    }
    // Ctrl + Shift + Up / Down in a visible preview changes only this preview's volume;
    // the saved setting is changed in Settings or by a Child Mode session.
    void Volume(int delta) {
        if (!visible_) return;
        if (!audio_) audio_=std::make_unique<audio::AudioEngine>(options_.audio);
        options_.audio=audio_->AdjustVolume(delta);
        volumeHudUntil_=GetTickCount64()+1500;
        Sounds(options_.audio.Audible());
    }
    const wchar_t* VolumeHud() noexcept {
        if (!volumeHudUntil_ || GetTickCount64()>=volumeHudUntil_) { volumeHudUntil_=0; return nullptr; }
        if (options_.audio.Audible()) swprintf_s(volumeHud_,Tr(Text::VolumeHud,language_),options_.audio.volume);
        else wcscpy_s(volumeHud_,Tr(Text::VolumeHudMuted,language_));
        return volumeHud_;
    }
    void Resize() {
        RECT client{}; GetClientRect(window_,&client);
        const auto dpi=GetDpiForWindow(window_);
        scene_->Resize(DipExtent(client.right,dpi),DipExtent(client.bottom,dpi));
        if (surface_) surface_->Resize();
    }
    void Pointer(LPARAM position) noexcept {
        const float scale=96.0f/static_cast<float>(GetDpiForWindow(window_));
        scene_->Pointer(static_cast<float>(GET_X_LPARAM(position))*scale,
                        static_cast<float>(GET_Y_LPARAM(position))*scale,false,options_.mouseEffects);
    }
    void Render(const wchar_t* caption) {
        FrameView view;
        view.caption=caption; view.pointer=options_.pointer; view.language=language_;
        view.pointerStyle=options_.pointerStyle; view.pointerScale=PointerScale(options_.pointerSize);
        view.volumeHud=VolumeHud();
        surface_->Render(*scene_,view);
    }
    void Pace(HWND window,UINT desired) noexcept {
        if (desired!=interval_) { interval_=desired; SetTimer(window,1,desired,nullptr); }
    }
    static LRESULT CALLBACK Procedure(HWND window,UINT message,WPARAM w,LPARAM l) noexcept {
        auto* self=reinterpret_cast<ScenePreview*>(GetWindowLongPtrW(window,GWLP_USERDATA));
        if (message==WM_NCCREATE) {
            self=static_cast<ScenePreview*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
            self->window_=window;
            SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(window,message,w,l);
        try {
            if (message==WM_KEYDOWN || message==WM_MOUSEMOVE || message==WM_LBUTTONDOWN ||
                message==WM_RBUTTONDOWN || message==WM_MOUSEWHEEL || message==WM_MOUSEHWHEEL) self->Pace(window,33);
            switch (message) {
            case WM_CREATE:
                self->graphics_=std::make_unique<GraphicsResources>();
                self->scene_=CreateScene(self->id_,self->config_);
                self->surface_=std::make_unique<HwndSurface>(window,*self->graphics_);
                self->Resize();
                self->scene_->Seed();
                if (!SetTimer(window,1,33,nullptr)) throw std::runtime_error("Scene timer failed.");
                return 0;
            case WM_SIZE: if (w!=SIZE_MINIMIZED) self->Resize(); return 0;
            case WM_DPICHANGED: {
                const auto& r=*reinterpret_cast<RECT*>(l);
                SetWindowPos(window,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,
                    SWP_NOACTIVATE|SWP_NOZORDER); self->Resize(); return 0;
            }
            case WM_TIMER: {
                const auto now=GetTickCount64();
                if (IsIconic(window)) { self->previous_=now; self->Pace(window,250); return 0; }
                self->scene_->Update(static_cast<double>(now-self->previous_)/1000.0);
                self->previous_=now;
                InvalidateRect(window,nullptr,FALSE);
                // Same targets as the protective display: ~30 FPS busy, ~8 FPS ambient.
                self->Pace(window,self->scene_->Busy()?33u:125u);
                return 0;
            }
            case WM_KEYDOWN: {
                if (w==VK_ESCAPE) { DestroyWindow(window); return 0; }
                const bool repeat=(l&(LPARAM(1)<<30))!=0;
                if ((w==VK_UP || w==VK_DOWN) && GetKeyState(VK_CONTROL)<0 && GetKeyState(VK_SHIFT)<0) {
                    if (!repeat) self->Volume(w==VK_UP?1:-1);
                    InvalidateRect(window,nullptr,FALSE); return 0;
                }
                bool note=false;
                if (self->options_.keyboardEffects)
                    note=PlaysNote(InteractionKind::KeyPress,self->scene_->Key(static_cast<uint32_t>(w),true,repeat));
                self->Sounds(note); InvalidateRect(window,nullptr,FALSE); return 0;
            }
            case WM_MOUSEMOVE: self->Pointer(l); return 0;
            case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: {
                self->Pointer(l);
                const auto kind=message==WM_LBUTTONDOWN?InteractionKind::PrimaryClick:InteractionKind::SecondaryClick;
                bool note=false;
                if (self->options_.mouseEffects)
                    note=PlaysNote(kind,self->scene_->Click(message==WM_LBUTTONDOWN?1u:2u));
                self->Sounds(note); InvalidateRect(window,nullptr,FALSE); return 0;
            }
            case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
                if (self->options_.mouseEffects) self->scene_->Wheel(GET_WHEEL_DELTA_WPARAM(w));
                self->Sounds(false); return 0;
            case WM_SETCURSOR:
                if (self->options_.pointer && LOWORD(l)==HTCLIENT) { SetCursor(nullptr); return TRUE; }
                break;
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: {
                PAINTSTRUCT paint{}; BeginPaint(window,&paint);
                try { self->Render(Tr(Text::PreviewCaption,self->language_)); }
                catch (...) { EndPaint(window,&paint); throw; }
                EndPaint(window,&paint); return 0;
            }
            case WM_CLOSE: DestroyWindow(window); return 0;
            case WM_DESTROY:
                KillTimer(window,1);
                self->audio_.reset();
                self->surface_.reset(); self->scene_.reset(); self->graphics_.reset();
                self->window_=nullptr; return 0;
            default: break;
            }
        } catch (...) {
            self->failed_=true;
            PostMessageW(window,WM_CLOSE,0,0);
            if (message==WM_CREATE) return -1;
        }
        return DefWindowProcW(window,message,w,l);
    }
public:
    explicit ScenePreview(PreviewOptions options={}):options_(options) {}
    ScenePreview(const ScenePreview&)=delete;
    ScenePreview& operator=(const ScenePreview&)=delete;
    ~ScenePreview() { if (window_) DestroyWindow(window_); }
    bool open() const noexcept { return window_!=nullptr; }
    void Close() noexcept { if (window_) DestroyWindow(window_); }
    void Open(HWND parent,SceneId id,SceneConfig config,Language language,bool visible=true) {
        if (window_ && (id!=id_ || config.intensity!=config_.intensity || config.age!=config_.age ||
            config.prompts!=config_.prompts || language!=language_)) DestroyWindow(window_);
        if (window_) { if (visible) SetForegroundWindow(window_); return; }
        id_=id; config_=config; language_=language;
        // Sound only in a visible preview the parent opened; never in hidden checks.
        audio_.reset(); visible_=visible; volumeHudUntil_=0;
        if (visible && options_.audio.Audible()) audio_=std::make_unique<audio::AudioEngine>(options_.audio);
        WNDCLASSEXW cls{}; cls.cbSize=sizeof(cls);
        cls.lpfnWndProc=Procedure; cls.hInstance=GetModuleHandleW(nullptr);
        cls.lpszClassName=L"KidLock.ScenePreview"; cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        if (!RegisterClassExW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            throw std::runtime_error("Preview class unavailable.");
        previous_=GetTickCount64();
        const UINT dpi=GetDpiForWindow(parent);
        RECT bounds{0,0,MulDiv(960,static_cast<int>(dpi),96),MulDiv(600,static_cast<int>(dpi),96)};
        AdjustWindowRectExForDpi(&bounds,WS_OVERLAPPEDWINDOW,FALSE,0,dpi);
        wchar_t title[160]{};
        swprintf_s(title,Tr(Text::PreviewTitle,language),Tr(SceneTitleText(id),language));
        if (!CreateWindowExW(0,cls.lpszClassName,title,WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,
            bounds.right-bounds.left,bounds.bottom-bounds.top,parent,nullptr,cls.hInstance,this) || !scene_)
            throw std::runtime_error("Preview window unavailable.");
        if (visible) { ShowWindow(window_,SW_SHOW); UpdateWindow(window_); }
    }
    // Hidden, unarmed pacing benchmark: completed EndDraw calls in a hidden window.
    void Benchmark(HWND parent,SceneId id=SceneId::BalloonGarden) {
        Open(parent,id,SceneConfig{},Language::English,false);
        KillTimer(window_,1);
        RECT bounds{0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
        AdjustWindowRectExForDpi(&bounds,WS_OVERLAPPEDWINDOW,FALSE,0,GetDpiForWindow(window_));
        SetWindowPos(window_,nullptr,0,0,bounds.right-bounds.left,bounds.bottom-bounds.top,
            SWP_NOZORDER|SWP_NOACTIVATE);
        Resize();
        FrameTimer timer;
        FramePacer pacer;
        const int64_t start=RenderNanoseconds();
        int64_t previous=start;
        const auto first=surface_->frames();
        uint32_t key=0;
        int64_t renderTotal=0,renderWorst=0;
        while (RenderNanoseconds()-start<3000000000LL) {
            const auto now=RenderNanoseconds();
            scene_->Update(static_cast<double>(now-previous)/1000000000.0); previous=now;
            scene_->Key('A'+(key++%26),true,false); // Keep the scene busy: worst-case active rate.
            scene_->cues().Clear();
            if (pacer.Due(now)) {
                const auto before=RenderNanoseconds();
                Render(L"Hidden unarmed pacing benchmark");
                const auto spent=RenderNanoseconds()-before;
                renderTotal+=spent; renderWorst=std::max(renderWorst,spent);
                pacer.Presented(RenderNanoseconds());
            }
            timer.Schedule(pacer.WaitNanoseconds(RenderNanoseconds(),true));
            if (WaitForSingleObject(timer.get(),1000)!=WAIT_OBJECT_0)
                throw std::runtime_error("Benchmark frame wait failed.");
        }
        const auto elapsed=RenderNanoseconds()-start;
        const auto count=surface_->frames()-first;
        const auto directory=DiagnosticsDirectory();
        std::filesystem::create_directories(directory);
        const auto path=directory/(L"render-benchmark-"+std::to_wstring(GetCurrentProcessId())+L".txt");
        std::ofstream output(path);
        output<<"visibility=hidden\nhooks_installed=0\nraw_input_registered=0\n"
            <<"scene="<<static_cast<unsigned>(id)
            <<"\nwidth_dip="<<scene_->width()<<"\nheight_dip="<<scene_->height()
            <<"\nframes="<<count<<"\nelapsed_seconds="<<static_cast<double>(elapsed)/1.0e9
            <<"\nfps="<<static_cast<double>(count)*1.0e9/static_cast<double>(elapsed)
            <<"\nrender_avg_ms="<<(count?static_cast<double>(renderTotal)/1.0e6/static_cast<double>(count):0)
            <<"\nrender_max_ms="<<static_cast<double>(renderWorst)/1.0e6
            <<"\nmethod=completed EndDraw calls paced by monotonic deadlines and a high-resolution waitable timer\n"
            <<"physical_fullscreen_equivalence=not established\n";
        if (!output) throw std::runtime_error("Cannot write benchmark.");
    }
    // Offscreen (software WIC) cost of every scene x intensity x age profile, plus Rest Mode.
    // Each case simulates busy play for a fixed number of frames at 30 FPS steps.
    static void OffscreenBenchmark(const std::filesystem::path& path) {
        GraphicsResources resources;
        BitmapSurface surface(resources,1280,720,96);
        std::ofstream output(path);
        output<<"method=software WIC render target 1280x720 at 96 DPI, 90 frames per case, scene stepped 1/30 s per frame\n"
            <<"hooks_installed=0\nraw_input_registered=0\naudio=disabled\n"
            <<"scene,intensity,age,state,frames,avg_ms,max_ms,particles_peak,brushes_created_in_case\n";
        for (unsigned s=0;s<sceneCount;++s)
            for (unsigned i=0;i<static_cast<unsigned>(Intensity::Count);++i)
                for (unsigned a=0;a<static_cast<unsigned>(AgeProfile::Count);++a)
                    for (const bool rest:{false,true}) {
                        if (rest && (i!=0 || a!=0)) continue;   // Rest Mode is static: one case per scene
                        auto scene=CreateScene(static_cast<SceneId>(s),SceneConfig{static_cast<Intensity>(i),static_cast<AgeProfile>(a)});
                        scene->Resize(1280,720); scene->Seed();
                        PlaySession play(1,true); play.Activate(1);
                        if (rest) play.Update(5000);
                        FrameView view; view.pointer=!rest; view.language=Language::English; view.session=&play;
                        constexpr int frames=90;
                        double total=0,worst=0; size_t peak=0; const size_t brushes=surface.cache().created();
                        for (int f=0;f<frames;++f) {
                            if (!rest) {
                                scene->Pointer(200.0f+static_cast<float>(f*9%880),200.0f+static_cast<float>(f*5%300));
                                scene->Key('A'+static_cast<uint32_t>(f%26),true,false);
                                if (f%3==0) scene->Click(1);
                                scene->Update(1.0/30.0);
                                scene->cues().Clear();
                            }
                            const auto start=RenderNanoseconds();
                            surface.Render(*scene,view);
                            const double ms=static_cast<double>(RenderNanoseconds()-start)/1.0e6;
                            total+=ms; worst=std::max(worst,ms); peak=std::max(peak,scene->ParticleCount());
                        }
                        output<<s<<','<<i<<','<<a<<','<<(rest?"rest":"play")<<','<<frames<<','
                            <<total/frames<<','<<worst<<','<<peak<<','<<surface.cache().created()-brushes<<'\n';
                    }
        if (!output) throw std::runtime_error("Cannot write offscreen benchmark.");
    }
    // Lifecycle endurance (unarmed, offscreen): repeatedly create, render and dispose every
    // scene and age profile at changing aspect ratios, recreating the render target as a
    // device-loss stand-in. Fails if process handles, GDI/USER objects or private bytes keep
    // growing after warm-up. Writes a CSV report; never touches input or audio devices.
    static bool Endurance(const std::filesystem::path& path) {
        struct Usage { DWORD handles=0,gdi=0,user=0; double privateMiB=0; };
        auto sample=[] {
            Usage u; const HANDLE self=GetCurrentProcess();
            GetProcessHandleCount(self,&u.handles);
            u.gdi=GetGuiResources(self,GR_GDIOBJECTS); u.user=GetGuiResources(self,GR_USEROBJECTS);
            PROCESS_MEMORY_COUNTERS_EX memory{};
            if (K32GetProcessMemoryInfo(self,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory)))
                u.privateMiB=static_cast<double>(memory.PrivateUsage)/(1024.0*1024.0);
            return u;
        };
        GraphicsResources resources;
        constexpr struct { UINT w,h; } sizes[]={{960,600},{1280,720},{1920,1080},{2560,1080},{1080,1920}};
        auto cycle=[&](unsigned round) {
            const auto& size=sizes[round%std::size(sizes)];
            BitmapSurface surface(resources,size.w/2,size.h/2,48);   // half size keeps the test quick
            for (unsigned s=0;s<sceneCount;++s)
                for (unsigned a=0;a<static_cast<unsigned>(AgeProfile::Count);++a) {
                    auto scene=CreateScene(static_cast<SceneId>(s),SceneConfig{static_cast<Intensity>(round%3),static_cast<AgeProfile>(a)});
                    scene->Resize(static_cast<float>(size.w),static_cast<float>(size.h)); scene->Seed();
                    PlaySession play(1,true); play.Activate(1);
                    FrameView view; view.session=&play; view.language=static_cast<Language>(1+round%3);
                    for (int f=0;f<4;++f) {
                        scene->Pointer(static_cast<float>((f*211+round*37)%size.w),static_cast<float>((f*97+round*13)%size.h));
                        scene->Key('A'+static_cast<uint32_t>((f+round)%26),true,false);
                        scene->Click(f%2?2u:1u); scene->Wheel(f%2?120:-120);
                        scene->Update(1.0/30.0); scene->cues().Clear();
                        surface.Render(*scene,view);
                    }
                }
        };
        constexpr unsigned warmup=10,rounds=400;
        for (unsigned r=0;r<warmup;++r) cycle(r);
        const auto before=sample();
        std::vector<double> trace;
        for (unsigned r=0;r<rounds;++r) { cycle(warmup+r); if ((r+1)%25==0) trace.push_back(sample().privateMiB); }
        const auto after=sample();
        // Private bytes swing by several MiB as large offscreen bitmaps are freed and reused,
        // so growth compares the mean of the last four samples with samples 2-5 (rounds
        // 50-125); a real per-round leak shows as a steady rise between those windows.
        auto mean=[&](size_t first) { double sum=0; for (size_t i=first;i<first+4;++i) sum+=trace[i]; return sum/4; };
        const double early=mean(1),late=mean(trace.size()-4);
        const bool ok=after.handles<=before.handles+8 && after.gdi<=before.gdi+2 && after.user<=before.user+2 &&
            late<=early+6.0;
        std::ofstream output(path);
        output<<"method=offscreen software target; "<<rounds<<" rounds after "<<warmup<<" warm-up rounds; each round recreates the target and every scene x age profile, 4 frames each\n"
              <<"hooks_installed=0\nraw_input_registered=0\naudio=disabled\n"
              <<"metric,before,after\nhandles,"<<before.handles<<','<<after.handles<<"\ngdi,"<<before.gdi<<','<<after.gdi
              <<"\nuser,"<<before.user<<','<<after.user<<"\nprivate_mib,"<<before.privateMiB<<','<<after.privateMiB
              <<"\nprivate_mib_every_25_rounds";
        for (const auto value:trace) output<<','<<value;
        output<<"\nprivate_mib_mean_early_late,"<<early<<','<<late<<"\nresult,"<<(ok?"pass":"fail")<<'\n';
        if (!output) throw std::runtime_error("Cannot write endurance report.");
        return ok;
    }
    // Hidden render of every scene, intensity, language and panel state, plus target loss.
    bool GraphicsSmoke(HWND parent) {
        for (unsigned s=0;s<sceneCount;++s) {
            const auto id=static_cast<SceneId>(s);
            Open(parent,id,SceneConfig{Intensity::Lively,AgeProfile::Explorer},Language::English,false);
            if (failed_ || !surface_) return false;
            for (uint32_t key=0;key<40;++key) scene_->Key('A'+key%26,true,false);
            scene_->Click(1); scene_->Click(2); scene_->Wheel(120); scene_->Update(0.5);
            Render(L"Hidden graphics smoke check");
            surface_->Resize();
            surface_->DiscardTarget();
            Render(L"Target recreation smoke check");
            for (auto language:{Language::English,Language::Chinese,Language::Japanese}) {
                PlaySession timed(180,s!=1); timed.Activate(1000); timed.Update(181000);
                FrameView view; view.language=language; view.session=&timed;
                view.caption=Tr(Text::SessionHint,language);
                surface_->Render(*scene_,view);
                timed.ToggleMenu();
                for (unsigned selected=0;selected<3;++selected) {
                    timed.Select(selected); view.pointer=true;
                    surface_->Render(*scene_,view);
                }
                PinPrompt pin{true,true,4,0};
                view.pin=&pin; surface_->Render(*scene_,view);
                pin.wrong=false; pin.waitSeconds=12; surface_->Render(*scene_,view);
                view.objects=false; view.pin=nullptr; view.session=nullptr;
                view.caption=Tr(Text::SecondaryCaption,language);
                surface_->Render(*scene_,view);
            }
            Close();
        }
        return !failed_;
    }
};
}
