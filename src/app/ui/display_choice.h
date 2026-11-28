#pragma once
#include "../display/monitors.h"
#include "../application/settings.h"
#include <string>
#include <vector>

namespace kidlock {
// One combo box lists: Primary display, each monitor (Selected mode), All displays.
inline std::wstring MonitorLabel(const Monitor& monitor,size_t index,Language language) {
    wchar_t text[512]{};
    swprintf_s(text,Tr(Text::DisplayEntry,language),static_cast<unsigned>(index+1),monitor.name.c_str(),
        monitor.width(),monitor.height(),Tr(monitor.portrait()?Text::Portrait:Text::Landscape,language),
        monitor.primary?Tr(Text::PrimaryTag,language):L"");
    return text;
}
inline std::vector<Monitor> MonitorsOrEmpty() noexcept {
    try { return Monitors(); } catch (...) { return {}; }
}
inline int FillDisplayChoice(HWND combo,const std::vector<Monitor>& monitors,const Settings& settings,Language language) {
    SendMessageW(combo,CB_RESETCONTENT,0,0);
    SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(Tr(Text::DisplayPrimary,language)));
    int selected=0;
    for (size_t i=0;i<monitors.size();++i) {
        const auto label=MonitorLabel(monitors[i],i,language);
        SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        if (ClampDisplayMode(settings.display)==DisplayMode::Selected && monitors[i].id==settings.monitor)
            selected=static_cast<int>(i+1);
    }
    SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(Tr(Text::DisplayAll,language)));
    if (ClampDisplayMode(settings.display)==DisplayMode::All) selected=static_cast<int>(monitors.size()+1);
    SendMessageW(combo,CB_SETCURSEL,static_cast<WPARAM>(selected),0);
    return selected;
}
// A saved Selected monitor that is no longer present shows as Primary (safe fallback).
inline void ReadDisplayChoice(LRESULT index,const std::vector<Monitor>& monitors,Settings& settings) noexcept {
    if (index<=0 || static_cast<size_t>(index)>monitors.size()+1) {
        settings.display=static_cast<unsigned>(DisplayMode::Primary); return;
    }
    if (static_cast<size_t>(index)==monitors.size()+1) {
        settings.display=static_cast<unsigned>(DisplayMode::All); return;
    }
    settings.display=static_cast<unsigned>(DisplayMode::Selected);
    settings.monitor=monitors[static_cast<size_t>(index-1)].id;
}
inline bool SelectedMonitorMissing(const std::vector<Monitor>& monitors,const Settings& settings) noexcept {
    if (ClampDisplayMode(settings.display)!=DisplayMode::Selected) return false;
    for (const auto& monitor:monitors) if (monitor.id==settings.monitor) return false;
    return true;
}
}
