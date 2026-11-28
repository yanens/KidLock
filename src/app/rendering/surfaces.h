#pragma once
#include "scene_renderer.h"
#include <wincodec.h>
#include <filesystem>
#include <algorithm>

namespace kidlock {
// Window surface: lazily created device-dependent target, recreated after device loss.
class HwndSurface final {
    const GraphicsResources& resources_;
    ComPtr<ID2D1HwndRenderTarget> target_;
    ComPtr<ID2D1SolidColorBrush> brush_;
    BrushCache cache_;
    HWND window_; uint64_t frames_=0,recreated_=0;
    void Target() {
        if (target_) return;
        RECT rect{}; GetClientRect(window_,&rect);
        auto props=D2D1::RenderTargetProperties();
        props.dpiX=props.dpiY=static_cast<float>(GetDpiForWindow(window_));
        // Frames are paced by FramePacer; presenting without waiting for vertical blank keeps
        // the display thread from blocking (DWM composition still prevents tearing).
        if (FAILED(resources_.factory()->CreateHwndRenderTarget(props,
                D2D1::HwndRenderTargetProperties(window_,D2D1::SizeU(
                    static_cast<UINT32>(std::max(1L,rect.right)),static_cast<UINT32>(std::max(1L,rect.bottom))),
                    D2D1_PRESENT_OPTIONS_IMMEDIATELY),&target_)) ||
            FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White),&brush_))) {
            brush_.Reset(); target_.Reset();
            throw std::runtime_error("Direct2D render target unavailable.");
        }
    }
public:
    HwndSurface(HWND window,const GraphicsResources& resources):resources_(resources),window_(window) {}
    void Resize() {
        if (!target_) return;
        RECT rect{}; GetClientRect(window_,&rect);
        const auto dpi=static_cast<float>(GetDpiForWindow(window_));
        target_->SetDpi(dpi,dpi);
        if (FAILED(target_->Resize(D2D1::SizeU(static_cast<UINT32>(std::max(1L,rect.right)),
                static_cast<UINT32>(std::max(1L,rect.bottom)))))) DiscardTarget();
    }
    void DiscardTarget() noexcept { cache_.Reset(); brush_.Reset(); if (target_) ++recreated_; target_.Reset(); }
    uint64_t frames() const noexcept { return frames_; }
    uint64_t recreated() const noexcept { return recreated_; }
    const BrushCache& cache() const noexcept { return cache_; }
    void Render(const Scene& scene,const FrameView& view) {
        Target();
        target_->BeginDraw();
        Painter painter(target_.Get(),brush_.Get(),resources_,&cache_);
        DrawFrame(painter,scene,view);
        const HRESULT result=target_->EndDraw();
        if (result==D2DERR_RECREATE_TARGET) DiscardTarget();
        else if (FAILED(result)) throw std::runtime_error("Direct2D drawing failed.");
        else ++frames_;
    }
};
// Static still frame drawn into a GDI device context (main-window preview).
class DcSurface final {
    const GraphicsResources& resources_;
    ComPtr<ID2D1DCRenderTarget> target_;
    ComPtr<ID2D1SolidColorBrush> brush_;
    BrushCache cache_;
    void Discard() noexcept { cache_.Reset(); brush_.Reset(); target_.Reset(); }
public:
    explicit DcSurface(const GraphicsResources& resources):resources_(resources) {}
    bool Render(HDC dc,const RECT& rect,UINT dpi,const Scene& scene,const FrameView& view) noexcept {
        if (!target_) {
            const auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),
                static_cast<float>(dpi),static_cast<float>(dpi));
            if (FAILED(resources_.factory()->CreateDCRenderTarget(&props,&target_)) ||
                FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White),&brush_))) {
                Discard(); return false;
            }
        }
        target_->SetDpi(static_cast<float>(dpi),static_cast<float>(dpi));
        if (FAILED(target_->BindDC(dc,&rect))) { Discard(); return false; }
        target_->BeginDraw();
        Painter painter(target_.Get(),brush_.Get(),resources_,&cache_);
        DrawFrame(painter,scene,view);
        if (FAILED(target_->EndDraw())) { Discard(); return false; }
        return true;
    }
};
// Offscreen software surface for visual QA and benchmarks. Requires COM on the calling
// thread (WIC). No window is created; the target and brush cache persist across frames.
class BitmapSurface final {
    const GraphicsResources& resources_;
    ComPtr<IWICImagingFactory> wic_;
    ComPtr<IWICBitmap> bitmap_;
    ComPtr<ID2D1RenderTarget> target_;
    ComPtr<ID2D1SolidColorBrush> brush_;
    BrushCache cache_;
    UINT width_,height_;
public:
    BitmapSurface(const GraphicsResources& resources,UINT width,UINT height,float dpi)
        :resources_(resources),width_(width),height_(height) {
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic_))) ||
            FAILED(wic_->CreateBitmap(width,height,GUID_WICPixelFormat32bppPBGRA,WICBitmapCacheOnLoad,&bitmap_)))
            throw std::runtime_error("Offscreen bitmap unavailable.");
        const auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),dpi,dpi);
        if (FAILED(resources_.factory()->CreateWicBitmapRenderTarget(bitmap_.Get(),props,&target_)) ||
            FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White),&brush_)))
            throw std::runtime_error("Offscreen render target unavailable.");
    }
    const BrushCache& cache() const noexcept { return cache_; }
    void Render(const Scene& scene,const FrameView& view) {
        target_->BeginDraw();
        Painter painter(target_.Get(),brush_.Get(),resources_,&cache_);
        DrawFrame(painter,scene,view);
        if (FAILED(target_->EndDraw())) throw std::runtime_error("Offscreen drawing failed.");
    }
    void SavePng(const std::filesystem::path& path) {
        std::filesystem::create_directories(path.parent_path());
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        WICPixelFormatGUID format=GUID_WICPixelFormat32bppPBGRA;
        if (FAILED(wic_->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE)) ||
            FAILED(wic_->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder)) ||
            FAILED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache)) ||
            FAILED(encoder->CreateNewFrame(&frame,nullptr)) || FAILED(frame->Initialize(nullptr)) ||
            FAILED(frame->SetSize(width_,height_)) || FAILED(frame->SetPixelFormat(&format)) ||
            FAILED(frame->WriteSource(bitmap_.Get(),nullptr)) || FAILED(frame->Commit()) || FAILED(encoder->Commit()))
            throw std::runtime_error("Offscreen PNG encoding failed.");
    }
};
inline void RenderScenePng(const GraphicsResources& resources,const Scene& scene,const FrameView& view,
    UINT width,UINT height,float dpi,const std::filesystem::path& path) {
    BitmapSurface surface(resources,width,height,dpi);
    surface.Render(scene,view);
    surface.SavePng(path);
}
}
