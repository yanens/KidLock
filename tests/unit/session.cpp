#include "../../src/app/application/session.h"
#include <iostream>
using namespace kidlock;
int main() {
    int failures=0;
    auto check=[&](bool condition) { if (!condition) ++failures; };
    PlaySession timed(180);
    check(!timed.animating() && !timed.Update(999999));
    timed.Activate(1000);
    check(timed.animating() && !timed.Update(180999));
    check(timed.Update(181000) && timed.rest() && !timed.animating());
    timed.ToggleMenu(); check(timed.menu());
    timed.CloseMenu(); check(timed.rest() && !timed.animating());
    timed.Restart(200000); check(timed.animating() && !timed.rest());
    check(!timed.Update(379999) && timed.Update(380000));
    for (uint32_t seconds:{180u,300u,600u,900u}) {
        PlaySession selected(seconds); selected.Activate(500);
        check(!selected.Update(499+uint64_t(seconds)*1000));
        check(selected.Update(500+uint64_t(seconds)*1000));
    }
    PlaySession unlimited(0); unlimited.Activate(0);
    check(!unlimited.Update(UINT64_MAX/2) && unlimited.animating());
    unlimited.ToggleMenu(); check(!unlimited.animating());
    unlimited.Step(-1); check(unlimited.selection()==2);
    unlimited.Step(1); check(unlimited.selection()==0);
    unlimited.Select(1); check(unlimited.selection()==1);
    unlimited.Restart(100); check(!unlimited.menu() && unlimited.animating());
    // Bounded sessions: Restart is disabled and skipped by keyboard navigation.
    PlaySession bounded(300,false); bounded.Activate(0);
    check(!bounded.restartAllowed() && !bounded.enabled(1) && bounded.enabled(0) && bounded.enabled(2));
    bounded.ToggleMenu(); bounded.Step(1); check(bounded.selection()==2);
    bounded.Step(-1); check(bounded.selection()==0);
    bounded.Select(1); check(bounded.selection()==0);
    check(!bounded.Restart(10) && bounded.menu());
    const auto panel=ParentPanel::Center(960,600);
    check(panel.Hit(panel.left+40,panel.top+90)==0);
    check(panel.Hit(panel.left+40,panel.top+148)==1);
    check(panel.Hit(panel.left+40,panel.top+206)==2);
    check(panel.Hit(panel.left+20,panel.top+90)==-1);
    check(panel.Hit(panel.left+40,panel.top+70)==-1);
    check(panel.Hit(panel.left+40,panel.top+126)==-1);    // gap between buttons
    // Drawing and hit testing share one geometry: every button lies inside the card.
    for (unsigned i=0;i<3;++i) {
        const auto b=panel.Button(i);
        check(b.left>panel.left && b.right<panel.left+panel.width && b.bottom<panel.top+panel.height-40);
        check(panel.Hit((b.left+b.right)*0.5f,(b.top+b.bottom)*0.5f)==static_cast<int>(i));
    }
    // The card stays centered on small and portrait displays.
    const auto portrait=ParentPanel::Center(600,1000);
    check(portrait.left==70 && portrait.top==(1000-ParentPanel::cardHeight)*0.5f);
    if (failures) std::cerr<<failures<<" session checks failed\n";
    return failures?1:0;
}