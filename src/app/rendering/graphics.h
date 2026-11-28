#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <stdexcept>
#include "../ui/strings.h"

namespace kidlock {
using Microsoft::WRL::ComPtr;
// Packed 8-bit RGBA colour used by the art palette and the gradient brush cache.
struct Rgba {
    float r=1,g=1,b=1,a=1;
    constexpr Rgba() noexcept=default;
    constexpr Rgba(float red,float green,float blue,float alpha=1) noexcept:r(red),g(green),b(blue),a(alpha) {}
    constexpr Rgba Alpha(float value) const noexcept { return {r,g,b,a*value}; }
    constexpr Rgba Mix(const Rgba& o,float t) const noexcept {
        return {r+(o.r-r)*t,g+(o.g-g)*t,b+(o.b-b)*t,a+(o.a-a)*t};
    }
    uint32_t Key() const noexcept {
        auto q=[](float v) { return static_cast<uint32_t>(std::lround(std::fmin(1.0f,std::fmax(0.0f,v))*255)); };
        return q(r)<<24|q(g)<<16|q(b)<<8|q(a);
    }
    D2D1_COLOR_F D2D() const noexcept { return D2D1::ColorF(r,g,b,a); }
};
enum class GeometryId : unsigned { Star, Heart, Leaf, Tail, Paw, Count };
// Device-independent Direct2D/DirectWrite resources. Created once per owning thread and
// shared by every surface on that thread (the factory is single-threaded on purpose).
// Unit-size shape geometries are built once here and drawn through transforms, so no
// geometry is created per frame.
class GraphicsResources final {
    ComPtr<ID2D1Factory> factory_;
    ComPtr<IDWriteFactory> write_;
    std::array<ComPtr<IDWriteTextFormat>,3> body_,title_;
    std::array<ComPtr<ID2D1PathGeometry>,static_cast<size_t>(GeometryId::Count)> shapes_;
    static size_t Slot(Language language) noexcept {
        const auto resolved=ResolveLanguage(language);
        return resolved==Language::Chinese?1:(resolved==Language::Japanese?2:0);
    }
    template<class F> void Build(GeometryId id,F&& figure) {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(factory_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink)))
            throw std::runtime_error("Scene geometry unavailable.");
        figure(sink.Get());
        if (FAILED(sink->Close())) throw std::runtime_error("Scene geometry unavailable.");
        shapes_[static_cast<size_t>(id)]=path;
    }
    void Shapes() {
        Build(GeometryId::Star,[](ID2D1GeometrySink* s) {
            for (int i=0;i<10;++i) {
                const float angle=-1.5708f+static_cast<float>(i)*0.6283f,radius=i%2?0.5f:1.0f;
                const auto point=D2D1::Point2F(std::cos(angle)*radius,std::sin(angle)*radius);
                if (i==0) s->BeginFigure(point,D2D1_FIGURE_BEGIN_FILLED); else s->AddLine(point);
            }
            s->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
        Build(GeometryId::Heart,[](ID2D1GeometrySink* s) {
            s->BeginFigure(D2D1::Point2F(0,1),D2D1_FIGURE_BEGIN_FILLED);
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(-0.55f,0.62f),D2D1::Point2F(-1.15f,0.15f),D2D1::Point2F(-1,-0.38f)));
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(-0.85f,-1.0f),D2D1::Point2F(-0.12f,-1.0f),D2D1::Point2F(0,-0.42f)));
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(0.12f,-1.0f),D2D1::Point2F(0.85f,-1.0f),D2D1::Point2F(1,-0.38f)));
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(1.15f,0.15f),D2D1::Point2F(0.55f,0.62f),D2D1::Point2F(0,1)));
            s->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
        Build(GeometryId::Leaf,[](ID2D1GeometrySink* s) {
            s->BeginFigure(D2D1::Point2F(0,-1),D2D1_FIGURE_BEGIN_FILLED);
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(0.7f,-0.5f),D2D1::Point2F(0.7f,0.5f),D2D1::Point2F(0,1)));
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(-0.7f,0.5f),D2D1::Point2F(-0.7f,-0.5f),D2D1::Point2F(0,-1)));
            s->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
        Build(GeometryId::Tail,[](ID2D1GeometrySink* s) {
            s->BeginFigure(D2D1::Point2F(0,0),D2D1_FIGURE_BEGIN_FILLED);
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(-0.4f,-0.2f),D2D1::Point2F(-0.8f,-0.9f),D2D1::Point2F(-1,-0.9f)));
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(-0.8f,-0.3f),D2D1::Point2F(-0.8f,0.3f),D2D1::Point2F(-1,0.9f)));
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(-0.8f,0.9f),D2D1::Point2F(-0.4f,0.2f),D2D1::Point2F(0,0)));
            s->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
        Build(GeometryId::Paw,[](ID2D1GeometrySink* s) {
            // Main pad as a rounded triangle; toes are drawn as ellipses by the renderer.
            s->BeginFigure(D2D1::Point2F(0,-0.15f),D2D1_FIGURE_BEGIN_FILLED);
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(0.55f,-0.15f),D2D1::Point2F(0.75f,0.65f),D2D1::Point2F(0.3f,0.75f)));
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(0.1f,0.8f),D2D1::Point2F(-0.1f,0.8f),D2D1::Point2F(-0.3f,0.75f)));
            s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(-0.75f,0.65f),D2D1::Point2F(-0.55f,-0.15f),D2D1::Point2F(0,-0.15f)));
            s->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
    }
public:
    GraphicsResources() {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory_.GetAddressOf())) ||
            FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(write_.GetAddressOf()))))
            throw std::runtime_error("Native graphics resources unavailable.");
        const Language languages[]={Language::English,Language::Chinese,Language::Japanese};
        for (const auto language:languages) {
            const auto slot=Slot(language);
            if (FAILED(write_->CreateTextFormat(L"Segoe UI",nullptr,DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,
                    DWRITE_FONT_STRETCH_NORMAL,17,LocaleName(language),&body_[slot])) ||
                FAILED(write_->CreateTextFormat(L"Segoe UI",nullptr,DWRITE_FONT_WEIGHT_SEMI_BOLD,DWRITE_FONT_STYLE_NORMAL,
                    DWRITE_FONT_STRETCH_NORMAL,24,LocaleName(language),&title_[slot])))
                throw std::runtime_error("Text formats unavailable.");
            body_[slot]->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
            title_[slot]->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        }
        Shapes();
    }
    ID2D1Factory* factory() const noexcept { return factory_.Get(); }
    IDWriteTextFormat* Body(Language language) const noexcept { return body_[Slot(language)].Get(); }
    IDWriteTextFormat* Title(Language language) const noexcept { return title_[Slot(language)].Get(); }
    ID2D1Geometry* Shape(GeometryId id) const noexcept { return shapes_[static_cast<size_t>(id)].Get(); }
};
// Device-dependent gradient brushes, owned by one render target and cached by their two
// stop colours. Fixed capacity with round-robin replacement, so the cache never grows;
// cleared together with the target after device loss.
class BrushCache final {
public:
    static constexpr size_t capacity=48;
private:
    struct Entry { uint64_t key=0; bool radial=false; ComPtr<ID2D1LinearGradientBrush> linear; ComPtr<ID2D1RadialGradientBrush> round; };
    std::array<Entry,capacity> entries_{};
    size_t next_=0,created_=0;
    ID2D1RenderTarget* owner_=nullptr;
    Entry* Find(uint64_t key,bool radial) noexcept {
        for (auto& e:entries_) if ((e.linear || e.round) && e.key==key && e.radial==radial) return &e;
        return nullptr;
    }
    Entry* Make(ID2D1RenderTarget* target,const Rgba& a,const Rgba& b,bool radial) noexcept {
        const uint64_t key=static_cast<uint64_t>(a.Key())<<32|b.Key();
        if (auto* found=Find(key,radial)) return found;
        const D2D1_GRADIENT_STOP stops[]={{0,a.D2D()},{1,b.D2D()}};
        ComPtr<ID2D1GradientStopCollection> collection;
        if (FAILED(target->CreateGradientStopCollection(stops,2,&collection))) return nullptr;
        Entry entry; entry.key=key; entry.radial=radial;
        const HRESULT result=radial?
            target->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(D2D1::Point2F(),D2D1::Point2F(),1,1),
                collection.Get(),&entry.round):
            target->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(),D2D1::Point2F(0,1)),
                collection.Get(),&entry.linear);
        if (FAILED(result)) return nullptr;
        auto& slot=entries_[next_]; next_=(next_+1)%capacity; ++created_;
        slot=std::move(entry);
        return &slot;
    }
public:
    void Reset() noexcept { for (auto& e:entries_) e=Entry{}; next_=0; owner_=nullptr; }
    void Bind(ID2D1RenderTarget* target) noexcept { if (owner_!=target) { Reset(); owner_=target; } }
    size_t created() const noexcept { return created_; }
    size_t size() const noexcept {
        size_t n=0; for (const auto& e:entries_) if (e.linear || e.round) ++n; return n;
    }
    ID2D1LinearGradientBrush* Linear(ID2D1RenderTarget* target,const Rgba& a,const Rgba& b) noexcept {
        auto* e=Make(target,a,b,false); return e?e->linear.Get():nullptr;
    }
    ID2D1RadialGradientBrush* Radial(ID2D1RenderTarget* target,const Rgba& a,const Rgba& b) noexcept {
        auto* e=Make(target,a,b,true); return e?e->round.Get():nullptr;
    }
};
// Thin drawing helper over any render target (window, DC or WIC bitmap). DIP units.
class Painter final {
    ID2D1RenderTarget* target_;
    ID2D1SolidColorBrush* brush_;
    const GraphicsResources& resources_;
    BrushCache* cache_;
    D2D1_MATRIX_3X2_F base_=D2D1::Matrix3x2F::Identity();
public:
    Painter(ID2D1RenderTarget* target,ID2D1SolidColorBrush* brush,const GraphicsResources& resources,
        BrushCache* cache=nullptr) noexcept
        :target_(target),brush_(brush),resources_(resources),cache_(cache) {
        if (cache_) cache_->Bind(target_);
    }
    D2D1_SIZE_F Size() const noexcept { return target_->GetSize(); }
    void Clear(float r,float g,float b) noexcept { target_->Clear(D2D1::ColorF(r,g,b)); }
    void Color(float r,float g,float b,float alpha=1) noexcept { brush_->SetColor(D2D1::ColorF(r,g,b,alpha)); }
    void Color(const Rgba& c,float alpha=1) noexcept { brush_->SetColor(D2D1::ColorF(c.r,c.g,c.b,c.a*alpha)); }
    void Ellipse(float x,float y,float rx,float ry) noexcept {
        if (rx>0 && ry>0) target_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x,y),rx,ry),brush_);
    }
    void Outline(float x,float y,float rx,float ry,float width) noexcept {
        if (rx>0 && ry>0) target_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x,y),rx,ry),brush_,width);
    }
    void Round(float l,float t,float r,float b,float radius) noexcept {
        target_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(l,t,r,b),radius,radius),brush_);
    }
    void RoundOutline(float l,float t,float r,float b,float radius,float width) noexcept {
        target_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(l,t,r,b),radius,radius),brush_,width);
    }
    void Rect(float l,float t,float r,float b) noexcept { target_->FillRectangle(D2D1::RectF(l,t,r,b),brush_); }
    void Line(float x,float y,float xx,float yy,float width=1.5f) noexcept {
        target_->DrawLine(D2D1::Point2F(x,y),D2D1::Point2F(xx,yy),brush_,width);
    }
    // Soft vertical gradient (sky, water, panels). Falls back to the top colour without a cache.
    // Gradient stops are cached with their alpha normalized to the stronger stop; the overall
    // alpha (fades, glows) is applied as brush opacity, so animated transparency reuses one
    // cached brush instead of creating a new one per frame.
    static float Strength(const Rgba& a,const Rgba& b) noexcept { return std::fmax(a.a,b.a); }
    void Gradient(float l,float t,float r,float b,const Rgba& top,const Rgba& bottom) noexcept {
        const float strength=Strength(top,bottom);
        if (!(strength>0)) return;
        if (cache_) if (auto* g=cache_->Linear(target_,top.Alpha(1/strength),bottom.Alpha(1/strength))) {
            g->SetOpacity(strength);
            g->SetStartPoint(D2D1::Point2F(l,t)); g->SetEndPoint(D2D1::Point2F(l,b));
            target_->FillRectangle(D2D1::RectF(l,t,r,b),g); return;
        }
        Color(top.Mix(bottom,0.5f)); Rect(l,t,r,b);
    }
    // Radial shading: `inner` at the (offset) focus, `outer` at the rim.
    void Shaded(float x,float y,float rx,float ry,const Rgba& inner,const Rgba& outer,float fx=-0.35f,float fy=-0.4f) noexcept {
        if (!(rx>0) || !(ry>0)) return;
        const float strength=Strength(inner,outer);
        if (!(strength>0)) return;
        if (cache_) if (auto* g=cache_->Radial(target_,inner.Alpha(1/strength),outer.Alpha(1/strength))) {
            g->SetOpacity(strength);
            g->SetCenter(D2D1::Point2F(x,y)); g->SetRadiusX(rx); g->SetRadiusY(ry);
            g->SetGradientOriginOffset(D2D1::Point2F(rx*fx,ry*fy));
            target_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x,y),rx,ry),g); return;
        }
        Color(inner.Mix(outer,0.6f)); Ellipse(x,y,rx,ry);
    }
    // Soft glow / shadow that fades to transparent at the rim.
    void Glow(float x,float y,float rx,float ry,const Rgba& color) noexcept {
        if (cache_) { Shaded(x,y,rx,ry,color,color.Alpha(0),0,0); return; }
        Color(color,0.5f); Ellipse(x,y,rx*0.7f,ry*0.7f);
    }
    void Shadow(float x,float y,float rx,float ry,float strength=1) noexcept {
        Glow(x,y,rx,ry,Rgba(0.18f,0.26f,0.24f,0.22f*strength));
    }
    // Unit geometry drawn with the current solid colour at a position, scale and rotation.
    void Shape(GeometryId id,float x,float y,float sx,float sy,float degrees=0) noexcept {
        auto* geometry=resources_.Shape(id);
        if (!geometry || !(std::fabs(sx)>0) || !(std::fabs(sy)>0)) return;
        target_->SetTransform(D2D1::Matrix3x2F::Scale(sx,sy)*D2D1::Matrix3x2F::Rotation(degrees)*
            D2D1::Matrix3x2F::Translation(x,y)*base_);
        target_->FillGeometry(geometry,brush_);
        target_->SetTransform(base_);
    }
    void Text(const wchar_t* text,float l,float t,float r,float b,Language language,bool title=false,
        bool centered=false) noexcept {
        if (!text || r<=l || b<=t) return;
        auto* format=title?resources_.Title(language):resources_.Body(language);
        if (centered) format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        target_->DrawTextW(text,static_cast<UINT32>(wcslen(text)),format,D2D1::RectF(l,t,r,b),brush_);
        if (centered) format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    }
    void Rotate(float degrees,float x,float y) noexcept {
        target_->SetTransform(D2D1::Matrix3x2F::Rotation(degrees,D2D1::Point2F(x,y))*base_);
    }
    void ResetTransform() noexcept { target_->SetTransform(base_); }
    // Layer offset for subtle parallax; nested calls replace the previous offset.
    void Offset(float dx,float dy) noexcept { base_=D2D1::Matrix3x2F::Translation(dx,dy); target_->SetTransform(base_); }
    void Pastel(unsigned index,float alpha=1) noexcept { Color(PastelColor(index),alpha); }
    // Shared soft pastel palette (coral, sky, butter, lilac, mint).
    static constexpr Rgba PastelColor(unsigned index) noexcept {
        constexpr Rgba colors[5]={{0.95f,0.62f,0.62f},{0.58f,0.76f,0.93f},{0.98f,0.82f,0.50f},
            {0.76f,0.66f,0.90f},{0.56f,0.83f,0.70f}};
        return colors[index%5];
    }
};
}
