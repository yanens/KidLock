#include "../../src/input-host/input/core.h"
#include <iostream>
using namespace kidlock;
int main() {
    int failed=0;
    auto check=[&](bool condition) { if (!condition) ++failed; };
    Lifecycle state;
    check(state.state()==State::Idle);
    check(!state.Arm(1));
    check(state.Prepare(1));
    check(!state.Prepare(2));
    check(!state.Arm(2));
    check(state.Arm(1));
    check(!state.Arm(1));
    state.BeginDisarm(); state.Reset(); state.BeginDisarm(); state.Reset();
    check(!state.Prepare(1));
    check(state.Prepare(2));
    state.Fault(); check(state.state()==State::Faulted); state.Reset();
    check(!state.Prepare(2));
    check(state.Prepare(3));
    check(SuppressKey(HC_ACTION,WM_SYSKEYUP,true));
    check(!SuppressKey(-1,WM_KEYDOWN,true));
    check(!SuppressKey(HC_ACTION,WM_KEYDOWN,false));
    check(!SuppressKey(HC_ACTION,WM_NULL,true));
    check(NormalizeKey(VK_CONTROL,0x1d,LLKHF_EXTENDED)==VK_RCONTROL);
    check(NormalizeKey(VK_SHIFT,0x36,0)==VK_RSHIFT);
    PhysicalKeys keys;
    keys.Update(VK_LCONTROL,0x1d,0,true);
    keys.Update(VK_RSHIFT,0x36,0,true);
    keys.Update(VK_F12,0x58,0,true);
    check(!keys.Emergency(100));
    check(keys.Update(VK_F12,0x58,0,true));
    check(!keys.Emergency(2099));
    check(keys.Emergency(2100));
    keys.Update(VK_F12,0x58,0,false);
    check(!keys.Emergency(2200));
    keys.Update(VK_F12,0x58,LLKHF_INJECTED,true);
    check(!keys.Chord());
    keys.Reset();
    keys.Update(VK_CAPITAL,0,0,true); check(keys.Modifiers()==0);
    check(Recovery(1000,2000,1000,false,false)==Reason::ParentLost);
    check(Recovery(2000,2000,2000,true,false)==Reason::Deadline);
    check(Recovery(2000,3000,1000,true,false)==Reason::HeartbeatLost);
    check(Recovery(1000,3000,1000,true,true)==Reason::Emergency);
    check(Recovery(1000,3000,1000,true,false)==Reason::None);
    check(ValidArmPolicy(0,15000));
    check(!ValidArmPolicy(0,0));
    check(!ValidArmPolicy(0,30001));
    check(ValidArmPolicy(1,0));
    check(!ValidArmPolicy(1,15000));
    check(!ValidArmPolicy(2,0));
    check(SafetyDeadline(1000,SessionPolicy::Supervised,15000)==16000);
    const auto continuous=SafetyDeadline(1000,SessionPolicy::Continuous,0);
    check(Recovery(1000000,continuous,1000000,true,false)==Reason::None);
    check(Recovery(1000000,continuous,1000000,true,true)==Reason::Emergency);
    check(Recovery(1000000,continuous,1000000,false,false)==Reason::ParentLost);
    check(Recovery(1000000,continuous,998999,true,false)==Reason::HeartbeatLost);
    Queue<int,2> queue;
    check(queue.Push(1)); check(queue.Push(2)); check(!queue.Push(3));
    int value=0;
    check(queue.Pop(value) && value==1); check(queue.Pop(value) && value==2);
    check(!queue.Pop(value)); queue.Push(4); queue.Clear(); check(!queue.Pop(value));
    Session session{}; session[0]=42;
    auto packet=Packet{}; packet.session=session;
    check(Valid(packet,session));
    packet.version++; check(!Valid(packet,session)); packet.version--;
    packet.size++; check(!Valid(packet,session)); packet.size--;
    packet.session[0]++; check(!Valid(packet,session)); packet.session[0]--;
    packet.kind=static_cast<Kind>(0); check(!Valid(packet,session));
    packet.kind=static_cast<Kind>(999); check(!Valid(packet,session));
    keys.Reset();
    keys.Update(VK_RCONTROL,0x1d,LLKHF_EXTENDED,true);
    keys.Update(VK_LSHIFT,0x2a,0,true);
    keys.Update(VK_F12,0x58,0,true);
    check(keys.HoldDeadline(500)==2500);
    keys.Update(VK_RCONTROL,0x1d,LLKHF_EXTENDED,false);
    check(keys.HoldDeadline(600)==0);
    keys.Update(VK_RCONTROL,0x1d,LLKHF_EXTENDED,true);
    check(keys.HoldDeadline(700)==2700);
        Input target{},relative{};
    bool pending=false;
    relative.type=InputType::Move; relative.coordinateMode=1;
    relative.x=10; relative.y=-20;
    CoalesceMove(target,pending,relative);
    CoalesceMove(target,pending,relative);
    check(pending && target.x==20 && target.y==-40);
    relative.x=2000000; CoalesceMove(target,pending,relative); check(target.x==1000000);
    relative.coordinateMode=0; relative.x=-1920; relative.y=500;
    CoalesceMove(target,pending,relative); check(target.x==-1920 && target.y==500);
    // Mouse emergency gesture: physical left + right held 5 s, release cancels, injected ignored.
    PhysicalButtons buttons;
    check(buttons.Update(WM_LBUTTONDOWN,0));
    check(buttons.HoldDeadline(1000)==0);
    check(buttons.Update(WM_RBUTTONDOWN,0));
    check(buttons.HoldDeadline(1000)==6000);
    check(buttons.HoldDeadline(3000)==6000); // monotonic start is kept while held
    check(!buttons.Emergency(5999) && buttons.Emergency(6000));
    buttons.Update(WM_RBUTTONUP,0);
    check(buttons.HoldDeadline(6100)==0 && !buttons.Emergency(20000));
    buttons.Update(WM_RBUTTONDOWN,0);
    check(buttons.HoldDeadline(7000)==12000); // re-press restarts the full hold
    buttons.Update(WM_LBUTTONUP,0);
    check(!buttons.Both());
    buttons.Reset();
    check(!buttons.Update(WM_LBUTTONDOWN,LLMHF_INJECTED));
    check(!buttons.Update(WM_RBUTTONDOWN,LLMHF_LOWER_IL_INJECTED));
    check(!buttons.Both() && buttons.HoldDeadline(1)==0);
    check(!buttons.Update(WM_MBUTTONDOWN,0) && !buttons.Update(WM_MOUSEMOVE,0));
    buttons.Update(WM_LBUTTONDOWN,0); buttons.Update(WM_RBUTTONDOWN,0); buttons.Reset();
    check(!buttons.Both()); // device removal resets stale state
    check(Recovery(1000,3000,1000,true,false,true)==Reason::EmergencyMouse);
    check(Recovery(1000,3000,1000,true,true,true)==Reason::Emergency);
    check(Recovery(1000,3000,1000,false,false,true)==Reason::ParentLost);
    check(IsEmergency(Reason::EmergencyMouse) && IsExpectedEnd(Reason::EmergencyMouse));
    check(!IsExpectedEnd(Reason::DeviceChange) && !IsExpectedEnd(Reason::HeartbeatLost));
    // Default-deny keyboard decisions, including both Windows logo keys.
    HookState armed{true,static_cast<uint32_t>(Mode::Combined),false,100,200};
    for (const WPARAM message:{WPARAM(WM_KEYDOWN),WPARAM(WM_KEYUP),WPARAM(WM_SYSKEYDOWN),WPARAM(WM_SYSKEYUP)})
        check(KeyboardDecision(HC_ACTION,message,armed));
    check(!KeyboardDecision(HC_ACTION,WM_CHAR,armed));
    // Cosmetic forwarding never affects suppression: only first presses are queued.
    check(ForwardKey(true,false)); check(!ForwardKey(true,true)); check(!ForwardKey(false,false));
    static_assert(packetsPerTick>=2 && packetsPerTick<=16);
    check(!KeyboardDecision(HC_NOREMOVE,WM_KEYDOWN,armed));
    auto hook=armed; hook.mode=static_cast<uint32_t>(Mode::Mouse);
    check(!KeyboardDecision(HC_ACTION,WM_KEYDOWN,hook)); // mouse-only forwards keys
    hook=armed; hook.now=200; check(!KeyboardDecision(HC_ACTION,WM_KEYDOWN,hook)); // deadline
    hook=armed; hook.recoveryPending=true; check(!KeyboardDecision(HC_ACTION,WM_KEYDOWN,hook));
    hook=armed; hook.active=false; check(!KeyboardDecision(HC_ACTION,WM_KEYDOWN,hook));
    check(MouseDecision(HC_ACTION,WM_MOUSEMOVE,armed) && MouseDecision(HC_ACTION,WM_XBUTTONUP,armed));
    check(MouseDecision(HC_ACTION,WM_MOUSEHWHEEL,armed) && !MouseDecision(HC_ACTION,WM_NCMOUSEMOVE,armed));
    hook=armed; hook.mode=static_cast<uint32_t>(Mode::Keyboard); check(!MouseDecision(HC_ACTION,WM_LBUTTONDOWN,hook));
    hook=armed; hook.recoveryPending=true; check(!MouseDecision(HC_ACTION,WM_LBUTTONDOWN,hook));
    // Physical key tracking for the logo keys: injected logo keys never count as physical.
    keys.Reset();
    check(!keys.Update(VK_LWIN,0x5b,LLKHF_EXTENDED,true));
    check(keys.Update(VK_LWIN,0x5b,LLKHF_EXTENDED,true));  // physical repeat recognized
    check(!keys.Update(VK_RWIN,0x5c,LLKHF_EXTENDED|LLKHF_INJECTED,true));
    check(!keys.Update(VK_RWIN,0x5c,LLKHF_EXTENDED|LLKHF_INJECTED,true)); // injected never tracked
    keys.Reset();
    // Policies: Bounded timed sessions; host deadline = interaction + rest allowance.
    check(ValidArmPolicy(2,timing::boundedMinimumMs) && ValidArmPolicy(2,timing::boundedMaximumMs));
    check(!ValidArmPolicy(2,0) && !ValidArmPolicy(2,timing::boundedMaximumMs+1) && !ValidArmPolicy(3,60000));
    check(BoundedSafetyMs(300)==300000+timing::restAllowanceMs);
    check(BoundedSafetyMs(900)==900000+timing::restAllowanceMs);
    check(BoundedSafetyMs(0)==timing::restAllowanceMs && BoundedSafetyMs(100000)==timing::boundedMaximumMs);
    for (uint32_t seconds:{180u,300u,600u,900u}) check(ValidArmPolicy(2,BoundedSafetyMs(seconds)));
    check(ArmDurationMs(SessionPolicy::Supervised,0)==timing::supervisedDurationMs);
    check(ArmDurationMs(SessionPolicy::Bounded,480000)==480000);
    check(ArmDurationMs(SessionPolicy::Continuous,480000)==0);
    check(SafetyDeadline(1000,SessionPolicy::Bounded,480000)==481000);
    check(timing::heartbeatTimeoutMs<timing::supervisedDurationMs && timing::mouseEmergencyHoldMs==5000 &&
        timing::keyboardEmergencyHoldMs==2000);
    // Absolute pointer mapping: negative virtual-desktop origin, portrait and clamping.
    const RECT desktop{-1920,-360,2560,1440};
    auto point=MapAbsolute(0,0,desktop); check(point.x==-1920 && point.y==-360);
    point=MapAbsolute(65535,65535,desktop); check(point.x==2559 && point.y==1439);
    point=MapAbsolute(-5,70000,desktop); check(point.x==-1920 && point.y==1439);
    point=MapAbsolute(32768,32768,RECT{0,0,1080,1920}); check(point.x==539 && point.y==959);
    point=MapAbsolute(100,100,RECT{0,0,0,0}); check(point.x==0 && point.y==0);
    // Device-change classification.
    const auto combined=static_cast<uint32_t>(Mode::Combined),keyboardOnly=static_cast<uint32_t>(Mode::Keyboard);
    check(ClassifyDevices({1,1,true},false,combined)==DeviceAction::Continue);
    check(ClassifyDevices({1,1,true},true,combined)==DeviceAction::ResetState);
    check(ClassifyDevices({0,1,true},true,combined)==DeviceAction::ResetState); // mouse gesture remains
    check(ClassifyDevices({0,1,true},true,keyboardOnly)==DeviceAction::Recover); // no emergency path left
    check(ClassifyDevices({1,0,true},true,combined)==DeviceAction::ResetState);
    check(ClassifyDevices({0,0,true},false,combined)==DeviceAction::Recover);
    check(ClassifyDevices({2,2,false},false,combined)==DeviceAction::Recover); // inventory unreadable
    if (failed) std::cerr<<failed<<" failed InputHost checks\n";
    return failed?1:0;
}