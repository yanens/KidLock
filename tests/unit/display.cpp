#include "../../src/app/display/monitors.h"
#include <algorithm>
#include <iostream>
using namespace kidlock;
namespace {
Monitor Make(RECT bounds,bool primary,UINT dpi,const wchar_t* id) {
    Monitor monitor; monitor.bounds=bounds; monitor.primary=primary; monitor.dpi=dpi; monitor.id=id; monitor.name=id;
    return monitor;
}
}
int main() {
    int failures=0;
    auto check=[&](bool value,const char* what) { if (!value) { ++failures; std::cerr<<"failed: "<<what<<"\n"; } };
    const RECT left{-1920,-200,0,880};
    const RECT portrait{0,0,1080,1920};
    const RECT empty{0,0,0,100};
    check(ValidRect(left) && ValidRect(portrait) && !ValidRect(empty),"rect validity");
    check(SameRect(left,RECT{-1920,-200,0,880}) && !SameRect(left,portrait),"rect equality");
    // Negative origin at 100 %.
    auto point=ToSceneDip(-1920,-200,left,96);
    check(point.inside && point.x==0 && point.y==0,"negative origin maps to scene origin");
    point=ToSceneDip(-1,879,left,96);
    check(point.inside && point.x==1919 && point.y==1079,"negative monitor far corner");
    check(!ToSceneDip(0,0,left,96).inside,"right edge is exclusive");
    // Portrait at 150 %.
    point=ToSceneDip(540,1500,portrait,144);
    check(point.inside && point.x==360 && point.y==1000,"portrait mixed DPI");
    check(DipExtent(1080,144)==720 && DipExtent(1920,144)==1280,"portrait DIP extent");
    Monitor tall=Make(portrait,false,144,L"T");
    check(tall.portrait() && !Make(left,false,96,L"L").portrait(),"orientation");
    // Mixed DPI: a 200 % monitor to the right of a 100 % primary.
    const RECT right{1920,0,1920+3840,2160};
    point=ToSceneDip(1920+1920,1080,right,192);
    check(point.inside && point.x==960 && point.y==540,"200 % monitor centre");
    check(!ToSceneDip(10,10,right,192).inside,"point outside monitor");
    check(!ToSceneDip(0,0,empty,96).inside && !ToSceneDip(0,0,left,0).inside,"invalid bounds or DPI");
    // Plans: every monitor is covered; the mode only picks interactive monitors.
    const std::vector<Monitor> monitors{Make(left,false,96,L"A"),Make(RECT{0,0,1920,1080},true,96,L"P"),Make(right,false,192,L"B")};
    auto plan=PlanInteractive(monitors,DisplayMode::Primary,L"");
    check(plan.interactive==std::vector<bool>{false,true,false} && plan.focus==1 && !plan.fellBack,"primary mode");
    plan=PlanInteractive(monitors,DisplayMode::Selected,L"B");
    check(plan.interactive==std::vector<bool>{false,false,true} && plan.focus==2 && !plan.fellBack,"selected mode");
    plan=PlanInteractive(monitors,DisplayMode::Selected,L"missing");
    check(plan.interactive==std::vector<bool>{false,true,false} && plan.focus==1 && plan.fellBack,"selected fallback");
    plan=PlanInteractive(monitors,DisplayMode::Selected,L"");
    check(plan.fellBack && plan.interactive[1],"empty selection falls back");
    plan=PlanInteractive(monitors,DisplayMode::All,L"");
    check(plan.interactive==std::vector<bool>{true,true,true} && plan.focus==1,"all mode");
    check(PlanInteractive({},DisplayMode::All,L"").interactive.empty(),"no monitors");
    check(ClampDisplayMode(9)==DisplayMode::Primary && ClampDisplayMode(2)==DisplayMode::All,"display clamp");
    // Real enumeration is read-only.
    const auto actual=Monitors();
    check(!actual.empty() && std::count_if(actual.begin(),actual.end(),[](const Monitor& m) { return m.primary; })==1,
        "enumeration finds exactly one primary");
    for (const auto& monitor:actual) check(!monitor.id.empty() && monitor.dpi>=96 && ValidRect(monitor.bounds),"enumerated fields");
    if (failures) std::cerr<<failures<<" display checks failed\n";
    return failures?1:0;
}
