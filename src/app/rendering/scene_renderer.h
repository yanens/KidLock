#pragma once
#include "graphics.h"
#include "../scenes/scene_registry.h"
#include "../application/session.h"
#include <cstdio>

namespace kidlock {
enum class PointerStyle : unsigned { SoftCircle, Star, Paw, Count };
constexpr PointerStyle ClampPointerStyle(unsigned v) noexcept {
    return v<static_cast<unsigned>(PointerStyle::Count)?static_cast<PointerStyle>(v):PointerStyle::SoftCircle;
}
constexpr float PointerScale(unsigned size) noexcept { return size==0?0.8f:(size==2?1.4f:1.0f); }
// What one frame shows besides the scene model.
struct FrameView {
    const wchar_t* caption=nullptr;
    bool captionBottom=false;     // subtle bottom placement for child-facing play
    bool pointer=false;           // draw the virtual pointer
    PointerStyle pointerStyle=PointerStyle::SoftCircle;
    float pointerScale=1;
    bool objects=true;            // false: calm background only (non-interactive monitors)
    const PlaySession* session=nullptr;
    const PinPrompt* pin=nullptr;
    Language language=Language::System;
    const wchar_t* volumeHud=nullptr;   // brief "Volume: N%" pill after Ctrl + Shift + Up / Down
};
// Procedural art. One visual language for every scene: soft pastel colours, rounded
// silhouettes, gentle gradients, subtle shadows, dot eyes and rosy cheeks. Layers are
// drawn back to front: sky, distant, middle, interactive foreground, effects, pointer.
namespace drawing {
using animation::Clamp01; using animation::EaseOut; using animation::Hump; using animation::Oscillate;
constexpr Rgba ink{0.24f,0.27f,0.30f},blush{0.97f,0.66f,0.68f,0.55f},white{1,1,1};
// Short polyline arc (smiles, closed eyes). Angles in degrees, 0 = +x, clockwise (y down).
inline void Arc(Painter& p,float cx,float cy,float r,float from,float to,float width) noexcept {
    constexpr int segments=6;
    float px=cx+std::cos(from*0.01745f)*r,py=cy+std::sin(from*0.01745f)*r;
    for (int i=1;i<=segments;++i) {
        const float a=(from+(to-from)*static_cast<float>(i)/segments)*0.01745f;
        const float x=cx+std::cos(a)*r,y=cy+std::sin(a)*r;
        p.Line(px,py,x,y,width); px=x; py=y;
    }
}
inline void Face(Painter& p,float x,float y,float s,float spacing,const Character* c,bool sleeping,bool happy) noexcept {
    const float lx=c?c->lookX*2.2f*s:0,ly=c?c->lookY*1.6f*s:0;
    const bool closed=sleeping || (c && c->Blinking());
    p.Color(ink);
    for (const float side:{-1.0f,1.0f}) {
        const float ex=x+side*spacing*s+lx,ey=y+ly;
        if (closed || happy) Arc(p,ex,ey+(happy && !closed?1.5f*s:-1*s),3.2f*s,happy && !closed?200.0f:20.0f,happy && !closed?340.0f:160.0f,1.6f*s);
        else { p.Color(ink); p.Ellipse(ex,ey,2.9f*s,3.3f*s); p.Color(white,0.9f); p.Ellipse(ex-1*s,ey-1.3f*s,1.0f*s,1.0f*s); }
        p.Color(ink);
    }
    p.Color(blush); p.Ellipse(x-(spacing+4.5f)*s,y+5.5f*s,4*s,2.6f*s); p.Ellipse(x+(spacing+4.5f)*s,y+5.5f*s,4*s,2.6f*s);
    p.Color(ink,0.85f); Arc(p,x+lx*0.5f,y+4.5f*s,3*s,30,150,1.4f*s);
}
inline void Cloud(Painter& p,float x,float y,float size,float alpha=1) noexcept {
    p.Color(white,0.95f*alpha);
    p.Ellipse(x,y,size*1.45f,size*0.46f);
    p.Ellipse(x-size*0.6f,y-size*0.2f,size*0.55f,size*0.5f);
    p.Ellipse(x+size*0.15f,y-size*0.42f,size*0.72f,size*0.64f);
    p.Ellipse(x+size*0.8f,y-size*0.12f,size*0.48f,size*0.42f);
    p.Color(Rgba(0.90f,0.94f,0.98f),0.45f*alpha); p.Ellipse(x+size*0.1f,y+size*0.08f,size*1.15f,size*0.22f);
}
inline void Hill(Painter& p,float cx,float top,float rx,float ry,const Rgba& light,const Rgba& dark) noexcept {
    p.Shaded(cx,top+ry,rx,ry,light,dark,0,-0.9f);
}
inline void Tree(Painter& p,float x,float ground,float s,const Rgba& leaf,float lean=0) noexcept {
    p.Shadow(x,ground,40*s,7*s);
    p.Color(Rgba(0.66f,0.50f,0.38f)); p.Round(x-8*s,ground-95*s,x+8*s,ground,6*s);
    const Rgba dark=leaf.Mix(Rgba(0.25f,0.45f,0.35f),0.35f),light=leaf.Mix(white,0.25f);
    const float l=lean*7*s;
    p.Shaded(x-22*s+l*0.7f,ground-100*s,30*s,28*s,light,dark);
    p.Shaded(x+22*s+l*0.7f,ground-104*s,30*s,28*s,light,dark);
    p.Shaded(x+l,ground-130*s,38*s,36*s,light,dark);
}
inline void GrassTuft(Painter& p,float x,float ground,float s,const Rgba& color,float lean=0) noexcept {
    p.Color(color);
    const float a=lean*22;
    p.Shape(GeometryId::Leaf,x-5*s,ground-7*s,2.6f*s,8*s,-18+a);
    p.Shape(GeometryId::Leaf,x,ground-9*s,2.8f*s,10*s,a);
    p.Shape(GeometryId::Leaf,x+5*s,ground-7*s,2.6f*s,8*s,18+a);
}
inline void Flower(Painter& p,float x0,float y,float s,unsigned color,float alpha,float bloom=1,float lean=0) noexcept {
    // The head leans with the breeze; the stem foot stays planted.
    const float x=x0+lean*6*s;
    p.Color(Rgba(0.45f,0.68f,0.48f),alpha); p.Line(x,y,x0,y+24*s,2.4f*s);
    p.Shape(GeometryId::Leaf,x+5*s,y+16*s,3*s,6*s,50);
    const float r=(5.5f+2*bloom)*s;
    for (int i=0;i<5;++i) {
        const float a=static_cast<float>(i)*1.2566f;
        p.Shaded(x+std::cos(a)*7*s*bloom,y+std::sin(a)*7*s*bloom,r,r,Painter::PastelColor(color).Mix(white,0.35f).Alpha(alpha),
            Painter::PastelColor(color).Alpha(alpha));
    }
    p.Color(Rgba(0.99f,0.86f,0.48f),alpha); p.Ellipse(x,y,4.5f*s,4.5f*s);
}
inline void Sun(Painter& p,float x,float y,float r) noexcept {
    p.Glow(x,y,r*2.4f,r*2.4f,Rgba(1,0.95f,0.75f,0.55f));
    p.Shaded(x,y,r,r,Rgba(1,0.96f,0.78f),Rgba(0.99f,0.84f,0.52f));
}
// ---- characters -------------------------------------------------------------------
inline float Breath(const Character& c) noexcept { return 1+Oscillate(c.breath,3.2f,0.022f); }
inline float Lift(const Character& c,float height) noexcept {
    return c.action==CharacterAction::Hop?Hump(c.Phase())*height:0;
}
inline void Rabbit(Painter& p,const Character& c,bool sleeping) noexcept {
    const float s=c.size,f=c.facing,lift=Lift(c,38*s),b=Breath(c);
    const float x=c.x,g=c.y-lift;
    const Rgba fur{0.97f,0.94f,0.90f},shade{0.88f,0.83f,0.78f},pink{0.96f,0.74f,0.76f};
    p.Shadow(x,c.y,(30-lift*0.25f)*s,6*s);
    p.Shaded(x-f*26*s,g-18*s,9*s,9*s,white,shade);                      // tail
    p.Shaded(x,g-22*s*b,27*s,23*s*b,fur,shade);                        // body
    p.Color(shade); p.Ellipse(x-12*s,g-2*s,9*s,4.5f*s); p.Ellipse(x+12*s,g-2*s,9*s,4.5f*s);
    const float hx=x+f*9*s,hy=g-52*s*b;
    const float wiggle=sleeping?0:Oscillate(c.breath,4.5f,6.0f)+(c.action==CharacterAction::Hop?12*Hump(c.Phase()):0);
    for (const float side:{-1.0f,1.0f}) {
        const float ex=hx+side*8*s,ey=hy-24*s,angle=side*(10+(side<0?wiggle:-wiggle*0.5f));
        p.Color(fur); p.Shape(GeometryId::Leaf,ex,ey,7.5f*s,22*s,angle);
        p.Color(pink); p.Shape(GeometryId::Leaf,ex,ey+2*s,3.6f*s,15*s,angle);
    }
    p.Shaded(hx,hy,21*s,19*s,fur,shade);
    const bool happy=c.state==CharacterState::React;
    Face(p,hx+f*2*s,hy+1*s,s,7,&c,sleeping,happy);
    p.Color(pink); p.Ellipse(hx+f*2*s,hy+3*s,2.4f*s,1.8f*s);
}
inline void Bear(Painter& p,const Character& c,bool sleeping) noexcept {
    const float s=c.size,lift=Lift(c,26*s),b=Breath(c),x=c.x,g=c.y-lift;
    const Rgba fur{0.74f,0.57f,0.45f},dark{0.60f,0.45f,0.35f},light{0.90f,0.80f,0.69f};
    p.Shadow(x,c.y,38*s,7*s);
    p.Shaded(x,g-30*s*b,35*s,30*s*b,fur.Mix(white,0.12f),dark);
    p.Color(light); p.Ellipse(x,g-26*s*b,19*s,17*s*b);
    // Arms: the right arm waves during the Wave reaction.
    const float wave=c.action==CharacterAction::Wave?-120+Oscillate(c.stateTime,0.5f,26.0f):12;
    p.Color(dark);
    p.Rotate(-12,x-30*s,g-44*s); p.Ellipse(x-30*s,g-30*s,9*s,17*s); p.ResetTransform();
    p.Rotate(wave,x+30*s,g-44*s); p.Ellipse(x+30*s,g-30*s,9*s,17*s); p.ResetTransform();
    p.Ellipse(x-15*s,g-2*s,11*s,6*s); p.Ellipse(x+15*s,g-2*s,11*s,6*s);
    const float hy=g-76*s*b;
    for (const float side:{-1.0f,1.0f}) {
        p.Color(fur); p.Ellipse(x+side*20*s,hy-20*s,10*s,10*s);
        p.Color(light); p.Ellipse(x+side*20*s,hy-20*s,5*s,5*s);
    }
    p.Shaded(x,hy,27*s,25*s,fur.Mix(white,0.15f),dark);
    p.Color(light); p.Ellipse(x,hy+8*s,12*s,9*s);
    p.Color(ink); p.Ellipse(x,hy+4*s,4*s,3*s);
    Face(p,x,hy-3*s,s,10,&c,sleeping,c.state==CharacterState::React);
}
inline void Duck(Painter& p,const Character& c,bool sleeping) noexcept {
    const float s=c.size,f=c.facing,lift=Lift(c,26*s),b=Breath(c),x=c.x,g=c.y-lift;
    const bool walking=c.action==CharacterAction::Walk;
    const Rgba body{0.99f,0.89f,0.55f},dark{0.95f,0.78f,0.40f},orange{0.97f,0.66f,0.40f};
    p.Shadow(x,c.y,32*s,6*s);
    const float step=walking?Oscillate(c.stateTime,0.4f,4*s):0;
    p.Color(orange); p.Ellipse(x-8*s+step,c.y-2*s,7*s,3.5f*s); p.Ellipse(x+8*s-step,c.y-2*s,7*s,3.5f*s);
    p.Shaded(x,g-20*s*b,31*s,20*s*b,body.Mix(white,0.3f),dark);
    p.Shaded(x-f*26*s,g-28*s,8*s,6*s,body,dark);                       // tail tip
    const float flap=walking||c.state==CharacterState::React?Oscillate(c.stateTime,0.3f,18.0f):0;
    p.Color(dark); p.Shape(GeometryId::Leaf,x-f*4*s,g-22*s,8*s,15*s,f*(70+flap));
    const float hx=x+f*20*s,hy=g-44*s*b;
    p.Shaded(hx,hy,15*s,15*s,body.Mix(white,0.3f),dark);
    p.Color(orange); p.Ellipse(hx+f*14*s,hy+3*s,9*s,4.5f*s);
    const bool closed=sleeping || c.Blinking();
    p.Color(ink);
    if (closed) Arc(p,hx+f*4*s,hy-3*s,3*s,20,160,1.5f*s);
    else { p.Ellipse(hx+f*4*s+c.lookX*1.5f*s,hy-3*s+c.lookY*s,2.6f*s,3*s); p.Color(white,0.9f); p.Ellipse(hx+f*3*s,hy-4.3f*s,0.9f*s,0.9f*s); }
    p.Color(blush); p.Ellipse(hx+f*1*s,hy+4*s,3.5f*s,2.2f*s);
}
inline void Butterfly(Painter& p,const Character& c,double time,bool sleeping) noexcept {
    const float s=c.size;
    const float speed=c.action==CharacterAction::Fly?9.0f:5.0f;
    const float open=sleeping?0.35f:0.55f+0.45f*std::fabs(std::sin(static_cast<float>(time)*speed));
    const float x=c.x,y=c.y+(sleeping?0:Oscillate(time,2.4f,7*s));
    const Rgba upper{0.86f,0.68f,0.92f},lower{0.98f,0.80f,0.62f};
    for (const float side:{-1.0f,1.0f}) {
        p.Shaded(x+side*14*s*open,y-8*s,14*s*open,12*s,upper.Mix(white,0.35f),upper);
        p.Shaded(x+side*10*s*open,y+8*s,10*s*open,8*s,lower.Mix(white,0.35f),lower);
        p.Color(white,0.55f); p.Ellipse(x+side*16*s*open,y-10*s,4*s*open,3.5f*s);
    }
    p.Color(Rgba(0.40f,0.36f,0.42f)); p.Round(x-2.2f*s,y-12*s,x+2.2f*s,y+13*s,2*s);
    p.Line(x-1*s,y-12*s,x-6*s,y-21*s,1.2f*s); p.Line(x+1*s,y-12*s,x+6*s,y-21*s,1.2f*s);
    p.Ellipse(x-6*s,y-21*s,1.6f*s,1.6f*s); p.Ellipse(x+6*s,y-21*s,1.6f*s,1.6f*s);
}
inline void Balloon(Painter& p,const BalloonGarden::Balloon& b,double time,bool glow) noexcept {
    const float x=b.DrawX(time),y=b.y;
    if (b.popping) {
        const float t=Clamp01(b.popAge/BalloonGarden::popSeconds);
        p.Color(Painter::PastelColor(b.color),0.5f*(1-t)); p.Outline(x,y,b.radius*(1+0.6f*t),b.radius*(1+0.6f*t),2);
        return;
    }
    const float v=b.Visible();
    if (v<=0.01f) return;
    const float r=b.radius*(0.6f+0.4f*v),alpha=Clamp01(v);
    const Rgba color=Painter::PastelColor(b.color);
    // String: a gentle curve made of short segments.
    p.Color(Rgba(0.55f,0.60f,0.58f),0.7f*alpha);
    float sx=x,sy=y+r*1.12f;
    for (int i=1;i<=4;++i) {
        const float t=static_cast<float>(i)/4;
        const float nx=x+std::sin(b.age*1.4f+b.sway+t*3)*5,ny=y+r*1.12f+t*r*1.5f;
        p.Line(sx,sy,nx,ny,1.2f); sx=nx; sy=ny;
    }
    if (glow) p.Glow(x,y,r*1.9f,r*1.9f,Rgba(1,0.93f,0.6f,0.55f+Oscillate(time,1.6f,0.2f)));
    if (b.shape==BalloonGarden::Shape::Round) {
        p.Shaded(x,y,r,r*1.16f,color.Mix(white,0.55f).Alpha(alpha),color.Mix(Rgba(0.5f,0.4f,0.5f),0.12f).Alpha(alpha));
    } else {
        p.Color(color,alpha);
        p.Shape(b.shape==BalloonGarden::Shape::Heart?GeometryId::Heart:GeometryId::Star,x,y,r*1.1f,r*1.1f,
            b.shape==BalloonGarden::Shape::Star?Oscillate(time,4.0f,6.0f):0);
    }
    p.Color(color.Mix(Rgba(0.5f,0.4f,0.5f),0.15f),alpha); p.Ellipse(x,y+r*1.13f,3.5f,3);
    p.Color(white,0.55f*alpha); p.Ellipse(x-r*0.34f,y-r*0.42f,r*0.16f,r*0.27f);
}
inline void Fish(Painter& p,const OceanWorld::Fish& f,float width,bool glow,bool sleeping) noexcept {
    const float s=f.size,dir=f.vx>=0?1.0f:-1.0f,alpha=f.Fade(width);
    if (alpha<=0.01f) return;
    const Rgba color=Painter::PastelColor(f.color);
    if (glow) p.Glow(f.x,f.y,58*s,44*s,Rgba(1,0.95f,0.65f,0.6f));
    const float wag=sleeping?0:Oscillate(f.age,f.dart>0?0.25f:0.7f,16.0f,f.phase);
    p.Color(color.Mix(Rgba(0.4f,0.4f,0.5f),0.12f),alpha);
    p.Shape(GeometryId::Tail,f.x-dir*26*s,f.y,dir*20*s,15*s,wag);
    p.Shape(GeometryId::Leaf,f.x-dir*4*s,f.y-15*s,6*s,11*s,dir*-60);
    p.Shaded(f.x,f.y,32*s,19*s,color.Mix(white,0.5f).Alpha(alpha),color.Alpha(alpha));
    p.Color(white,0.35f*alpha); p.Ellipse(f.x-dir*2*s,f.y+4*s,16*s,5*s);
    p.Color(color.Mix(white,0.3f),0.8f*alpha); p.Shape(GeometryId::Leaf,f.x-dir*3*s,f.y+6*s,4*s,8*s,dir*70+wag*0.5f);
    const float ex=f.x+dir*16*s,ey=f.y-4*s;
    p.Color(white,alpha); p.Ellipse(ex,ey,5*s,5*s);
    if (sleeping) { p.Color(ink,alpha); Arc(p,ex,ey,3*s,20,160,1.4f*s); }
    else { p.Color(ink,alpha); p.Ellipse(ex+f.lookX*1.8f*s,ey+f.lookY*1.8f*s,2.6f*s,2.6f*s); }
    p.Color(blush.Alpha(alpha)); p.Ellipse(f.x+dir*10*s,f.y+5*s,3.5f*s,2.2f*s);
}
inline void Starfish(Painter& p,const Character& c,bool sleeping) noexcept {
    const float s=c.size;
    const bool spin=c.action==CharacterAction::Spin;
    const float angle=spin?animation::EaseInOut(c.Phase())*360:Oscillate(c.breath,6.0f,4.0f);
    const float y=c.y-(spin?Hump(c.Phase())*14*s:0);
    p.Shadow(c.x,c.y+4*s,22*s,5*s);
    p.Color(Rgba(0.97f,0.66f,0.52f)); p.Shape(GeometryId::Star,c.x,y,24*s,24*s,angle);
    p.Color(Rgba(0.99f,0.80f,0.66f)); p.Shape(GeometryId::Star,c.x,y-1.5f*s,15*s,15*s,angle);
    Face(p,c.x,y-1*s,s*0.8f,5,&c,sleeping,spin);
}
inline void Jellyfish(Painter& p,const Character& c,double time,bool sleeping) noexcept {
    const float s=c.size;
    const float lift=c.action==CharacterAction::Float?Hump(c.Phase())*60*s:0;
    const float x=c.x,y=c.y-lift+(sleeping?0:Oscillate(time,4.0f,6*s));
    const float pulse=sleeping?1:1+Oscillate(time,2.2f,0.05f);
    const Rgba bell{0.91f,0.74f,0.92f,0.92f};
    p.Color(bell.Mix(Rgba(0.6f,0.5f,0.8f),0.2f),0.7f);
    for (int i=0;i<4;++i) {
        const float tx=x+(-15+10*static_cast<float>(i))*s;
        float px=tx,py=y+8*s;
        for (int k=1;k<=4;++k) {
            const float ny=y+8*s+static_cast<float>(k)*9*s;
            const float nx=tx+Oscillate(time+static_cast<double>(i),1.8f,4*s,static_cast<float>(k));
            p.Line(px,py,nx,ny,2*s); px=nx; py=ny;
        }
    }
    p.Shaded(x,y,28*s*pulse,24*s/pulse,bell.Mix(white,0.45f),bell);
    p.Color(bell); for (int i=0;i<5;++i) p.Ellipse(x+(-20+10*static_cast<float>(i))*s,y+4*s,6*s,5*s);
    Face(p,x,y-4*s,s*0.85f,7,&c,sleeping,c.state==CharacterState::React);
}
// ---- backgrounds ------------------------------------------------------------------
inline int Repeats(float width,float unit,float spacing) noexcept {
    return std::clamp(static_cast<int>(width/(spacing*unit))+1,2,24);
}
inline void Garden(Painter& p,const BalloonGarden& scene,bool objects,bool sleeping) noexcept {
    const float w=scene.width(),h=scene.height(),u=scene.unit();
    const float par=objects?(scene.pointerX()/w-0.5f)*-8*u:0;
    p.Gradient(0,0,w,h,Rgba(0.66f,0.84f,0.97f),Rgba(0.90f,0.96f,0.97f));
    Sun(p,w*0.84f,h*0.15f,30*u);
    p.Offset(par,0);
    const float drift=std::fmod(scene.clouds()*u,w+300*u);
    const float clouds[][3]={{0.12f,0.15f,34},{0.48f,0.24f,44},{0.78f,0.1f,28}};
    for (const auto& c:clouds) Cloud(p,std::fmod(w*c[0]+drift,w+300*u)-150*u,h*c[1],c[2]*u);
    Hill(p,w*0.2f,h*0.62f,w*0.55f,h*0.4f,Rgba(0.74f,0.88f,0.74f),Rgba(0.62f,0.80f,0.64f));
    Hill(p,w*0.85f,h*0.66f,w*0.5f,h*0.36f,Rgba(0.78f,0.90f,0.72f),Rgba(0.64f,0.82f,0.62f));
    p.Offset(par*0.5f,0);
    const int trees=Repeats(w,u,520);
    for (int i=0;i<trees;++i) {
        const float x=w*(0.06f+0.88f*static_cast<float>(i)/static_cast<float>(std::max(1,trees-1)));
        if (std::fabs(x-w*0.5f)<w*0.18f) continue;
        Tree(p,x,h*0.8f,0.75f*u,Painter::PastelColor(4),scene.breeze());
    }
    p.Offset(0,0);
    Hill(p,w*0.5f,h*0.76f,w*0.85f,h*0.3f,Rgba(0.70f,0.87f,0.62f),Rgba(0.56f,0.77f,0.53f));
    const int tufts=Repeats(w,u,70);
    const float lean=sleeping?0:scene.breeze();
    for (int i=0;i<tufts;++i) GrassTuft(p,w*(static_cast<float>(i)+0.4f)/static_cast<float>(tufts),h*(0.9f+0.04f*static_cast<float>(i%3)),u,Rgba(0.50f,0.74f,0.50f),lean);
    const float blooms[][2]={{0.08f,0.86f},{0.34f,0.9f},{0.62f,0.87f},{0.9f,0.9f}};
    unsigned color=0;
    for (const auto& b:blooms) Flower(p,w*b[0],h*b[1],0.8f*u,color++,1,1,lean);
    if (!objects) return;
    Rabbit(p,scene.rabbit(),sleeping);
    const int prompt=scene.prompt();
    for (size_t i=0;i<scene.balloons().size();++i) {
        const auto& balloon=scene.balloons()[i];
        if (balloon.active) Balloon(p,balloon,scene.time(),static_cast<int>(i)==prompt);
    }
}
inline void Forest(Painter& p,const AnimalForest& scene,bool objects,bool sleeping) noexcept {
    const float w=scene.width(),h=scene.height(),u=scene.unit();
    const float par=objects?(scene.pointerX()/w-0.5f)*-8*u:0;
    p.Gradient(0,0,w,h*0.8f,Rgba(0.72f,0.88f,0.95f),Rgba(0.92f,0.96f,0.90f));
    Sun(p,w*0.16f,h*0.14f,26*u);
    p.Offset(par,0);
    Cloud(p,w*0.42f,h*0.12f,30*u); Cloud(p,w*0.8f,h*0.2f,38*u);
    Hill(p,w*0.25f,h*0.5f,w*0.6f,h*0.4f,Rgba(0.70f,0.85f,0.78f),Rgba(0.58f,0.76f,0.68f));
    Hill(p,w*0.8f,h*0.54f,w*0.55f,h*0.36f,Rgba(0.66f,0.83f,0.72f),Rgba(0.55f,0.74f,0.62f));
    const float lean=sleeping?0:scene.breeze();
    // Two depth rows with fixed, deterministic variation: a pale distant row and a nearer
    // row of mixed sizes, so the forest never reads as a uniform fence.
    p.Offset(par*0.35f,0);
    const int distant=Repeats(w,u,210);
    for (int i=0;i<distant;++i) {
        const float jitter=static_cast<float>((i*37)%11)/11.0f-0.5f;
        Tree(p,w*(static_cast<float>(i)+0.5f+jitter*0.4f)/static_cast<float>(distant),h*0.68f,(0.5f+0.06f*static_cast<float>(i%3))*u,
            Rgba(0.68f,0.84f,0.72f),lean*0.5f);
    }
    p.Offset(par*0.6f,0);
    const int trees=Repeats(w,u,250);
    for (int i=0;i<trees;++i) {
        const float jitter=static_cast<float>((i*53)%13)/13.0f-0.5f;
        const float x=w*(static_cast<float>(i)+0.5f+jitter*0.5f)/static_cast<float>(trees);
        Tree(p,x,h*0.75f,(0.7f+0.12f*static_cast<float>((i*7)%3))*u,i%3==1?Rgba(0.62f,0.80f,0.60f):Rgba(0.55f,0.77f,0.58f),lean);
    }
    p.Offset(0,0);
    p.Gradient(0,h*0.74f,w,h,Rgba(0.74f,0.88f,0.62f),Rgba(0.64f,0.82f,0.56f));
    p.Color(Rgba(0.80f,0.91f,0.68f),0.7f); p.Ellipse(w*0.5f,h*0.8f,w*0.42f,h*0.04f);
    const int tufts=Repeats(w,u,60);
    for (int i=0;i<tufts;++i) GrassTuft(p,w*(static_cast<float>(i)+0.3f)/static_cast<float>(tufts),h*(0.82f+0.05f*static_cast<float>(i%4)),u,Rgba(0.52f,0.74f,0.48f),lean);
    if (!objects) return;
    for (const auto& flower:scene.flowers()) if (flower.active) {
        const float grow=EaseOut(flower.age/1.0f);
        const float fade=std::clamp((flower.lifetime-flower.age)/1.5f,0.0f,1.0f);
        Flower(p,flower.x,flower.y-22*flower.scale*u,(0.45f+0.55f*grow)*flower.scale*u,flower.color,fade,0.6f+0.4f*grow,lean);
    }
    const auto& a=scene.animals();
    Rabbit(p,a[0],sleeping); Duck(p,a[1],sleeping); Bear(p,a[2],sleeping);
    Butterfly(p,a[3],scene.time(),sleeping);
}
inline void Ocean(Painter& p,const OceanWorld& scene,bool objects,bool sleeping) noexcept {
    const float w=scene.width(),h=scene.height(),u=scene.unit();
    const float par=objects?(scene.pointerX()/w-0.5f)*-8*u:0;
    p.Gradient(0,0,w,h,Rgba(0.64f,0.87f,0.95f),Rgba(0.38f,0.66f,0.82f));
    // Soft light rays from the surface.
    p.Offset(par,0);
    for (int i=0;i<4;++i) {
        const float x=w*(0.12f+0.26f*static_cast<float>(i));
        p.Rotate(14,x,0); p.Color(white,0.07f+0.02f*static_cast<float>(i%2)); p.Rect(x,-h*0.1f,x+w*0.05f,h*0.85f); p.ResetTransform();
    }
    p.Color(Rgba(0.42f,0.70f,0.80f),0.45f);
    p.Ellipse(w*0.2f,h*0.98f,w*0.4f,h*0.16f); p.Ellipse(w*0.78f,h*1.0f,w*0.42f,h*0.16f);
    p.Offset(0,0);
    Hill(p,w*0.5f,h*0.86f,w*0.8f,h*0.24f,Rgba(0.97f,0.91f,0.76f),Rgba(0.90f,0.81f,0.64f));
    p.Shaded(w*0.07f,h*0.93f,26*u,16*u,Rgba(0.88f,0.86f,0.82f),Rgba(0.74f,0.73f,0.72f));
    p.Shaded(w*0.95f,h*0.94f,30*u,18*u,Rgba(0.88f,0.86f,0.82f),Rgba(0.74f,0.73f,0.72f));
    const float current=sleeping?0:scene.breeze();
    const int strands=Repeats(w,u,130);
    for (int strand=0;strand<strands;++strand) {
        const float base=w*(static_cast<float>(strand)+0.5f)/static_cast<float>(strands);
        const Rgba green=strand%2?Rgba(0.46f,0.74f,0.58f):Rgba(0.40f,0.68f,0.56f);
        p.Color(green,0.95f);
        for (int segment=0;segment<6;++segment) {
            const float t=static_cast<float>(segment)/5.0f;
            const float sway=sleeping?0:std::sin(scene.sway()*0.9f+static_cast<float>(strand)+t*2.0f)*10*t*u+current*16*t*u;
            p.Shape(GeometryId::Leaf,base+sway,h*(0.95f-0.055f*static_cast<float>(segment)),7*u,h*0.032f,sway*0.8f);
        }
    }
    for (const auto& star:scene.stars()) Starfish(p,star,sleeping);
    if (!objects) return;
    Jellyfish(p,scene.jelly(),scene.time(),sleeping);
    const int prompt=scene.prompt();
    for (size_t i=0;i<scene.fish().size();++i) {
        const auto& fish=scene.fish()[i];
        if (fish.active) Fish(p,fish,w,static_cast<int>(i)==prompt,sleeping);
    }
    for (const auto& bubble:scene.bubbles()) if (bubble.active) {
        p.Shaded(bubble.x,bubble.y,bubble.radius,bubble.radius,Rgba(1,1,1,0.08f),Rgba(1,1,1,0.35f),0,0);
        p.Color(white,0.6f); p.Outline(bubble.x,bubble.y,bubble.radius,bubble.radius,1.2f);
        p.Color(white,0.7f); p.Ellipse(bubble.x-bubble.radius*0.35f,bubble.y-bubble.radius*0.35f,bubble.radius*0.22f,bubble.radius*0.22f);
    }
}
inline void Particles(Painter& p,const Scene& scene) noexcept {
    for (const auto& particle:scene.particles()) if (particle.active) {
        const float life=1-particle.age/particle.lifetime,alpha=0.75f*life,s=particle.size;
        const Rgba color=Painter::PastelColor(particle.color);
        switch (particle.kind) {
        case ParticleKind::Sparkle:
            p.Color(color.Mix(white,0.3f),alpha); p.Shape(GeometryId::Star,particle.x,particle.y,s*1.3f,s*1.3f,particle.age*90); break;
        case ParticleKind::Petal:
            p.Color(color,alpha); p.Shape(GeometryId::Leaf,particle.x,particle.y,s*0.6f,s,particle.age*120+particle.vx); break;
        case ParticleKind::Bubble:
            p.Color(white,alpha); p.Outline(particle.x,particle.y,s,s,1); break;
        default:
            p.Glow(particle.x,particle.y,s*1.6f,s*1.6f,color.Mix(white,0.3f).Alpha(alpha)); break;
        }
    }
    const auto& pulse=scene.pulse();
    if (pulse.active) {
        const float t=Clamp01(pulse.age/Pulse::seconds),r=(10+26*EaseOut(t))*scene.unit();
        p.Color(white,0.7f*(1-t)); p.Outline(pulse.x,pulse.y,r,r,2.5f*scene.unit());
    }
}
inline void Pointer(Painter& p,float x,float y,PointerStyle style,float scale,bool pressed) noexcept {
    const float s=scale*(pressed?0.88f:1.0f);
    const Rgba accent{0.30f,0.54f,0.52f};
    switch (style) {
    case PointerStyle::Star:
        p.Glow(x,y,22*s,22*s,Rgba(1,0.95f,0.7f,0.6f));
        p.Color(Rgba(0.99f,0.84f,0.45f)); p.Shape(GeometryId::Star,x,y,14*s,14*s,0);
        p.Color(white,0.8f); p.Shape(GeometryId::Star,x,y-1*s,7*s,7*s,0); break;
    case PointerStyle::Paw:
        p.Glow(x,y,22*s,22*s,Rgba(1,1,1,0.55f));
        p.Color(Rgba(0.80f,0.58f,0.62f)); p.Shape(GeometryId::Paw,x,y+2*s,11*s,11*s,0);
        p.Ellipse(x-8*s,y-7*s,3.4f*s,4.2f*s); p.Ellipse(x-2.8f*s,y-11*s,3.4f*s,4.2f*s);
        p.Ellipse(x+2.8f*s,y-11*s,3.4f*s,4.2f*s); p.Ellipse(x+8*s,y-7*s,3.4f*s,4.2f*s); break;
    default:
        p.Glow(x,y,20*s,20*s,Rgba(1,1,1,0.65f));
        p.Color(white,0.92f); p.Ellipse(x,y,10*s,10*s);
        p.Color(accent,0.9f); p.Outline(x,y,10*s,10*s,2.2f); p.Ellipse(x,y,2.4f*s,2.4f*s); break;
    }
}
// Parent overlays share one card style with the main application.
inline void Card(Painter& p,float l,float t,float r,float b) noexcept {
    p.Color(Rgba(0.05f,0.10f,0.12f),0.18f); p.Round(l+2,t+6,r+2,b+8,18);
    p.Color(Rgba(0.98f,0.99f,0.98f)); p.Round(l,t,r,b,18);
}
inline void Panels(Painter& p,const Scene& scene,const FrameView& view) noexcept {
    const auto* session=view.session;
    if (!session || (!session->menu() && !session->rest())) return;
    const float width=scene.width(),height=scene.height();
    const auto language=view.language;
    const Rgba text{0.13f,0.24f,0.27f},muted{0.33f,0.42f,0.44f},accent{0.30f,0.58f,0.55f};
    if (!session->menu()) {
        // Rest Mode: a calm dusk veil over the sleeping scene and one small message card.
        p.Color(Rgba(0.22f,0.26f,0.45f),0.32f); p.Rect(0,0,width,height);
        // Below the top caption pill (which ends at 70 DIP), centred horizontally.
        const float cw=std::min(600.0f,width-40),l=(width-cw)*0.5f,t=std::max(88.0f,height*0.16f);
        Card(p,l,t,l+cw,t+150);
        p.Shaded(l+48,t+52,20,20,Rgba(1,0.96f,0.80f),Rgba(0.98f,0.86f,0.56f));
        p.Color(Rgba(0.98f,0.99f,0.98f)); p.Ellipse(l+58,t+44,16,16);
        p.Color(text); p.Text(Tr(Text::RestMessage,language),l+84,t+22,l+cw-24,t+92,language,true);
        p.Color(muted); p.Text(session->restartAllowed()?Tr(Text::SessionHint,language):Tr(Text::RestDeadline,language),
            l+84,t+92,l+cw-24,t+144,language);
        return;
    }
    p.Color(Rgba(0.10f,0.18f,0.20f),0.45f); p.Rect(0,0,width,height);
    const auto panel=ParentPanel::Center(width,height);
    const float l=panel.left,t=panel.top,r=l+panel.width,b=t+panel.height;
    Card(p,l,t,r,b);
    if (view.pin && view.pin->active) {
        p.Color(text); p.Text(Tr(Text::PinTitle,language),l+28,t+24,r-28,t+64,language,true);
        const float dots=8,spacing=40,start=l+(panel.width-(dots-1)*spacing)*0.5f;
        for (unsigned i=0;i<8;++i) {
            const float x=start+static_cast<float>(i)*spacing;
            if (i<view.pin->digits) { p.Color(accent); p.Ellipse(x,t+112,10,10); }
            else { p.Color(muted,0.35f); p.Outline(x,t+112,9,9,2); }
        }
        wchar_t wait[160]{};
        if (view.pin->waitSeconds) swprintf_s(wait,Tr(Text::PinWait,language),view.pin->waitSeconds);
        p.Color(Rgba(0.70f,0.30f,0.26f));
        p.Text(view.pin->waitSeconds?wait:(view.pin->wrong?Tr(Text::PinWrong,language):L""),l+28,t+140,r-28,t+180,language,false,true);
        p.Color(muted); p.Text(Tr(Text::PinHint,language),l+28,t+200,r-28,b-16,language,false,true);
        return;
    }
    p.Color(text); p.Text(Tr(Text::ParentTitle,language),l+28,t+22,r-28,t+62,language,true);
    const Text actions[]={Text::Continue,Text::Restart,Text::EndSession};
    for (unsigned i=0;i<3;++i) {
        const auto button=panel.Button(i);
        const bool selected=i==session->selection(),enabled=session->enabled(i);
        const float fade=enabled?1.0f:0.4f;
        // Hierarchy: Continue is the primary action, End is distinct, Restart secondary.
        if (i==0) p.Color(accent,fade);
        else if (i==2) p.Color(Rgba(0.98f,0.88f,0.86f),fade);
        else p.Color(Rgba(0.91f,0.95f,0.94f),fade);
        p.Round(button.left,button.top,button.right,button.bottom,12);
        if (selected && enabled) { p.Color(Rgba(0.16f,0.36f,0.36f)); p.RoundOutline(button.left-3,button.top-3,button.right+3,button.bottom+3,14,2.5f); }
        p.Color(i==0?white:text,fade);
        p.Text(Tr(actions[i],language),button.left+18,button.top+11,button.right-18,button.bottom-4,language,false,true);
    }
    p.Color(muted);
    p.Text(session->restartAllowed()?Tr(Text::ParentHelp,language):Tr(Text::RestartUnavailable,language),
        l+28,t+262,r-28,b-12,language,false,true);
    Pointer(p,scene.pointerX(),scene.pointerY(),PointerStyle::SoftCircle,0.8f,false);
}
}
inline void DrawFrame(Painter& p,const Scene& scene,const FrameView& view) noexcept {
    const bool sleeping=view.session && view.session->rest();
    switch (scene.id()) {
    case SceneId::AnimalForest: drawing::Forest(p,static_cast<const AnimalForest&>(scene),view.objects,sleeping); break;
    case SceneId::OceanWorld: drawing::Ocean(p,static_cast<const OceanWorld&>(scene),view.objects,sleeping); break;
    default: drawing::Garden(p,static_cast<const BalloonGarden&>(scene),view.objects,sleeping); break;
    }
    p.Offset(0,0);
    if (view.objects && !sleeping) {
        drawing::Particles(p,scene);
        const bool menu=view.session && view.session->menu();
        if (view.pointer && !menu) drawing::Pointer(p,scene.pointerX(),scene.pointerY(),view.pointerStyle,
            view.pointerScale*scene.unit(),scene.pulse().active && scene.pulse().age<0.12f);
    }
    if (view.caption) {
        const float width=scene.width(),height=scene.height();
        if (view.captionBottom) {
            p.Color(Rgba(1,1,1),0.55f); p.Round(14,height-50,std::max(30.0f,width-14),height-12,10);
            p.Color(Rgba(0.20f,0.32f,0.35f),0.85f); p.Text(view.caption,26,height-46,std::max(27.0f,width-26),height-14,view.language);
        } else {
            p.Color(Rgba(1,1,1),0.78f); p.Round(14,12,std::max(30.0f,width-14),70,12);
            p.Color(Rgba(0.17f,0.30f,0.33f)); p.Text(view.caption,26,18,std::max(27.0f,width-26),68,view.language);
        }
    }
    drawing::Panels(p,scene,view);
    if (view.volumeHud) {
        // Soft translucent pill near the top centre, below a top caption when there is one.
        const float width=scene.width(),w=std::min(260.0f,width-28),l=(width-w)*0.5f;
        const float t=view.caption && !view.captionBottom?82.0f:20.0f;
        p.Color(Rgba(1,1,1),0.80f); p.Round(l,t,l+w,t+46,23);
        p.Color(Rgba(0.17f,0.30f,0.33f)); p.Text(view.volumeHud,l+14,t+9,l+w-14,t+42,view.language,false,true);
    }
}
}
