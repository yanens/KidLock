#pragma once
#include "animation.h"
#include <cstdint>

namespace kidlock {
// A small, bounded character state machine shared by every scene:
//   Idle -> Blink -> Idle (periodic), Idle -> Look (pointer nearby) -> Idle,
//   Idle/Look -> React | Move (interaction) -> Idle.
// Breathing and gaze are continuous ambient values; React and Move are the only
// "busy" states that deserve the active frame rate. Pure model, no drawing.
enum class CharacterState : unsigned { Idle, Blink, Look, Move, React };
enum class CharacterAction : unsigned { None, Hop, Wave, Walk, Fly, Spin, Float };
struct Character {
    float x=0,y=0;            // anchor in scene DIPs (feet for ground animals, center otherwise)
    float homeX=0,homeY=0;
    float size=1;             // uniform scale, never stretched with the aspect ratio
    float hitWidth=40,hitHeight=40,hitLift=20; // hit ellipse half-extents and center lift at size 1
    CharacterState state=CharacterState::Idle;
    CharacterAction action=CharacterAction::None;
    float stateTime=0,stateDuration=0;
    float nextBlink=2.5f;
    float lookX=0,lookY=0;    // eye offset in [-1, 1]
    float facing=1;
    float moveX=0,moveY=0;    // Move target
    double breath=0;          // ambient phase

    static constexpr float blinkSeconds=0.18f,lookRange=260.0f;
    static constexpr float ActionSeconds(CharacterAction a) noexcept {
        switch (a) {
        case CharacterAction::Hop: return 0.8f;
        case CharacterAction::Wave: return 1.4f;
        case CharacterAction::Walk: return 2.4f;
        case CharacterAction::Fly: return 2.6f;
        case CharacterAction::Spin: return 1.2f;
        case CharacterAction::Float: return 2.2f;
        default: return 0;
        }
    }
    void Place(float px,float py,float scale) noexcept {
        const bool moving=state==CharacterState::Move;
        homeX=px; homeY=py; size=scale;
        if (!moving) { x=px; y=py; }
    }
    bool Busy() const noexcept { return state==CharacterState::React || state==CharacterState::Move; }
    float Phase() const noexcept { return stateDuration>0?animation::Clamp01(stateTime/stateDuration):1; }
    bool Blinking() const noexcept { return state==CharacterState::Blink; }
    // Starts an action unless one is already running. Returns whether it started.
    bool Trigger(CharacterAction a,float targetX=0,float targetY=0) noexcept {
        if (Busy() || a==CharacterAction::None) return false;
        action=a; stateTime=0; stateDuration=ActionSeconds(a);
        state=(a==CharacterAction::Walk || a==CharacterAction::Fly)?CharacterState::Move:CharacterState::React;
        moveX=targetX; moveY=targetY;
        if (state==CharacterState::Move && targetX!=x) facing=targetX>x?1.0f:-1.0f;
        return true;
    }
    // Generous ellipse hit test; tolerance comes from the age profile.
    bool Hit(float px,float py,float tolerance) const noexcept {
        const float rx=hitWidth*size*tolerance,ry=hitHeight*size*tolerance;
        if (!(rx>0) || !(ry>0)) return false;
        const float dx=(px-x)/rx,dy=(py-(y-hitLift*size))/ry;
        return dx*dx+dy*dy<=1;
    }
    float Distance2(float px,float py) const noexcept {
        const float dx=px-x,dy=py-(y-hitLift*size); return dx*dx+dy*dy;
    }
    // `chance` is a deterministic random value in [0, 1) supplied by the scene.
    void Update(float dt,float pointerX,float pointerY,float chance) noexcept {
        if (!(dt>0)) return;
        breath+=dt; if (breath>10000) breath-=10000;
        // Gaze follows a nearby pointer smoothly, otherwise drifts back to center.
        const float dx=pointerX-x,dy=pointerY-(y-hitLift*size);
        const bool nearby=dx*dx+dy*dy<lookRange*lookRange*size*size;
        const float wantX=nearby?std::clamp(dx/(lookRange*0.5f),-1.0f,1.0f):0.0f;
        const float wantY=nearby?std::clamp(dy/(lookRange*0.5f),-1.0f,1.0f):0.0f;
        const float follow=std::min(1.0f,dt*6.0f);
        lookX+=(wantX-lookX)*follow; lookY+=(wantY-lookY)*follow;
        stateTime+=dt;
        switch (state) {
        case CharacterState::Idle: case CharacterState::Look:
            state=nearby?CharacterState::Look:CharacterState::Idle;
            nextBlink-=dt;
            if (nextBlink<=0) { state=CharacterState::Blink; stateTime=0; stateDuration=blinkSeconds; nextBlink=2.5f+chance*3.5f; }
            break;
        case CharacterState::Blink:
            if (stateTime>=stateDuration) { state=CharacterState::Idle; stateTime=0; }
            break;
        case CharacterState::Move: {
            // Out to the target during the first half, back home during the second.
            const float t=Phase();
            const float out=t<0.5f?animation::EaseInOut(t*2):animation::EaseInOut((1-t)*2);
            x=animation::Lerp(homeX,moveX,out); y=animation::Lerp(homeY,moveY,out);
            facing=(t<0.5f)==(moveX>=homeX)?1.0f:-1.0f;
            if (stateTime>=stateDuration) { x=homeX; y=homeY; state=CharacterState::Idle; action=CharacterAction::None; stateTime=0; }
            break;
        }
        case CharacterState::React:
            if (stateTime>=stateDuration) { state=CharacterState::Idle; action=CharacterAction::None; stateTime=0; }
            break;
        }
    }
};
}
