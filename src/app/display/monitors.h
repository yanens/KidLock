#pragma once
#include "../../common/platform/pipe.h"
#include <shellscalingapi.h>
#include <string>
#include <vector>
#include <cmath>

namespace kidlock {
// Display modes. Every monitor is always covered during a session; the mode only decides
// where the interactive scene appears. Non-interactive monitors show a calm backdrop.
enum class DisplayMode : unsigned { Primary, Selected, All, Count };
inline DisplayMode ClampDisplayMode(unsigned value) noexcept {
    return value<static_cast<unsigned>(DisplayMode::Count)?static_cast<DisplayMode>(value):DisplayMode::Primary;
}
inline bool SameRect(const RECT& a,const RECT& b) noexcept {
    return a.left==b.left && a.top==b.top && a.right==b.right && a.bottom==b.bottom;
}
inline bool ValidRect(const RECT& r) noexcept { return r.right>r.left && r.bottom>r.top; }
struct Monitor {
    RECT bounds{};
    bool primary=false;
    UINT dpi=96;
    std::wstring device;  // GDI device name, for example \\.\DISPLAY1
    std::wstring id;      // Stable target path when available, otherwise the GDI device name
    std::wstring name;    // Friendly monitor name when available
    int width() const noexcept { return bounds.right-bounds.left; }
    int height() const noexcept { return bounds.bottom-bounds.top; }
    bool portrait() const noexcept { return height()>width(); }
};
// Pure coordinate conversion from virtual-desktop physical pixels to scene DIPs of one
// monitor. Works for negative origins (monitors left of or above the primary) and any DPI.
struct ScenePoint { float x=0,y=0; bool inside=false; };
inline ScenePoint ToSceneDip(LONG x,LONG y,const RECT& bounds,UINT dpi) noexcept {
    ScenePoint point;
    if (!ValidRect(bounds) || dpi==0) return point;
    const float scale=96.0f/static_cast<float>(dpi);
    point.x=static_cast<float>(x-bounds.left)*scale;
    point.y=static_cast<float>(y-bounds.top)*scale;
    point.inside=x>=bounds.left && x<bounds.right && y>=bounds.top && y<bounds.bottom;
    return point;
}
inline float DipExtent(int pixels,UINT dpi) noexcept {
    return dpi?static_cast<float>(pixels)*96.0f/static_cast<float>(dpi):static_cast<float>(pixels);
}
// Which monitors show the interactive scene. Selected falls back to the primary monitor
// when the saved id is not present; the fallback is decided before a session activates.
struct InteractivePlan { std::vector<bool> interactive; size_t focus=0; bool fellBack=false; };
inline InteractivePlan PlanInteractive(const std::vector<Monitor>& monitors,DisplayMode mode,const std::wstring& selected) {
    InteractivePlan plan;
    plan.interactive.assign(monitors.size(),false);
    if (monitors.empty()) return plan;
    size_t primary=0;
    for (size_t i=0;i<monitors.size();++i) if (monitors[i].primary) { primary=i; break; }
    plan.focus=primary;
    if (mode==DisplayMode::All) {
        plan.interactive.assign(monitors.size(),true);
        return plan;
    }
    if (mode==DisplayMode::Selected) {
        for (size_t i=0;i<monitors.size();++i) if (!selected.empty() && monitors[i].id==selected) {
            plan.focus=i; plan.interactive[i]=true; return plan;
        }
        plan.fellBack=true;
    }
    plan.interactive[primary]=true;
    return plan;
}
namespace monitor_detail {
struct Names { std::wstring device,id,name; };
inline std::vector<Names> DisplayConfigNames() noexcept {
    std::vector<Names> result;
    try {
        UINT32 pathCount=0,modeCount=0;
        if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&pathCount,&modeCount)!=ERROR_SUCCESS) return result;
        std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
        std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&pathCount,paths.data(),&modeCount,modes.data(),nullptr)!=ERROR_SUCCESS)
            return result;
        paths.resize(pathCount);
        for (const auto& path:paths) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
            source.header.type=DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
            source.header.size=sizeof(source);
            source.header.adapterId=path.sourceInfo.adapterId;
            source.header.id=path.sourceInfo.id;
            DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
            target.header.type=DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
            target.header.size=sizeof(target);
            target.header.adapterId=path.targetInfo.adapterId;
            target.header.id=path.targetInfo.id;
            if (DisplayConfigGetDeviceInfo(&source.header)!=ERROR_SUCCESS) continue;
            Names names{source.viewGdiDeviceName,{},{}};
            if (DisplayConfigGetDeviceInfo(&target.header)==ERROR_SUCCESS) {
                names.id=target.monitorDevicePath;
                names.name=target.monitorFriendlyDeviceName;
            }
            result.push_back(std::move(names));
        }
    } catch (...) { result.clear(); }
    return result;
}
struct Collect { std::vector<Monitor>* monitors; bool ok=true; };
inline BOOL CALLBACK CollectMonitor(HMONITOR handle,HDC,LPRECT,LPARAM context) noexcept {
    auto* collect=reinterpret_cast<Collect*>(context);
    MONITORINFOEXW info{}; info.cbSize=sizeof(info);
    if (!GetMonitorInfoW(handle,&info)) { collect->ok=false; return FALSE; }
    UINT dpiX=96,dpiY=96;
    if (FAILED(GetDpiForMonitor(handle,MDT_EFFECTIVE_DPI,&dpiX,&dpiY))) dpiX=96;
    try {
        Monitor monitor;
        monitor.bounds=info.rcMonitor;
        monitor.primary=(info.dwFlags&MONITORINFOF_PRIMARY)!=0;
        monitor.dpi=dpiX?dpiX:96;
        monitor.device=info.szDevice;
        collect->monitors->push_back(std::move(monitor));
    } catch (...) { collect->ok=false; return FALSE; }
    return TRUE;
}
}
// Enumerates the current topology. Throws when the result is unusable: protective sessions
// treat any enumeration doubt as a reason not to start.
inline std::vector<Monitor> Monitors() {
    std::vector<Monitor> result;
    monitor_detail::Collect collect{&result};
    if (!EnumDisplayMonitors(nullptr,nullptr,monitor_detail::CollectMonitor,reinterpret_cast<LPARAM>(&collect)) ||
        !collect.ok || result.empty() || result.size()>16) throw std::runtime_error("Display enumeration failed.");
    const auto names=monitor_detail::DisplayConfigNames();
    for (auto& monitor:result) {
        for (const auto& entry:names) if (entry.device==monitor.device) {
            monitor.id=entry.id; monitor.name=entry.name; break;
        }
        if (monitor.id.empty()) monitor.id=monitor.device;
        if (monitor.name.empty()) monitor.name=monitor.device;
    }
    return result;
}
}
