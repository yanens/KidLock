#pragma once
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <array>

namespace kidlock {
enum class ThemeChoice : unsigned { System,Light,Dark };
struct Design {
    static constexpr std::array<int,6> spacing{4,8,12,16,24,32};
    static constexpr int controlHeight=36,primaryHeight=44,radius=8,bodySize=15,titleSize=25;
};
struct Palette {
    COLORREF background,surface,text,secondary,accent,onAccent,border,disabled,error,focus;
    bool dark=false,highContrast=false;
};
inline Palette Colors(ThemeChoice choice) noexcept {
    HIGHCONTRASTW contrast{}; contrast.cbSize=sizeof(contrast);
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0) &&
        (contrast.dwFlags&HCF_HIGHCONTRASTON)) {
        return {GetSysColor(COLOR_WINDOW),GetSysColor(COLOR_BTNFACE),GetSysColor(COLOR_WINDOWTEXT),
            GetSysColor(COLOR_WINDOWTEXT),GetSysColor(COLOR_HIGHLIGHT),GetSysColor(COLOR_HIGHLIGHTTEXT),
            GetSysColor(COLOR_WINDOWTEXT),GetSysColor(COLOR_GRAYTEXT),GetSysColor(COLOR_HOTLIGHT),
            GetSysColor(COLOR_HIGHLIGHT),false,true};
    }
    DWORD light=1,size=sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&size);
    const bool dark=choice==ThemeChoice::Dark || (choice==ThemeChoice::System && light==0);
    if (dark) return {RGB(28,32,34),RGB(39,45,47),RGB(237,242,240),RGB(173,187,184),
        RGB(114,192,180),RGB(12,36,33),RGB(75,86,84),RGB(116,129,126),
        RGB(240,157,148),RGB(162,221,211),true,false};
    return {RGB(248,250,248),RGB(255,255,255),RGB(32,53,52),RGB(92,113,109),
        RGB(44,116,107),RGB(255,255,255),RGB(208,221,216),RGB(146,159,154),
        RGB(159,56,48),RGB(37,110,103),false,false};
}
class Theme final {
    Palette colors_=Colors(ThemeChoice::System);
    HBRUSH background_=nullptr,surface_=nullptr;
public:
    Theme() { Reset(ThemeChoice::System); }
    Theme(const Theme&)=delete;
    Theme& operator=(const Theme&)=delete;
    ~Theme() { if (background_) DeleteObject(background_); if (surface_) DeleteObject(surface_); }
    void Reset(ThemeChoice choice) noexcept {
        colors_=Colors(choice);
        if (background_) DeleteObject(background_);
        if (surface_) DeleteObject(surface_);
        background_=CreateSolidBrush(colors_.background); surface_=CreateSolidBrush(colors_.surface);
    }
    const Palette& palette() const noexcept { return colors_; }
    HBRUSH background() const noexcept { return background_; }
    HBRUSH surface() const noexcept { return surface_; }
    void Chrome(HWND window) const noexcept {
        const BOOL dark=colors_.dark;
        DwmSetWindowAttribute(window,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
    }
};
inline LRESULT CALLBACK ButtonHover(HWND window,UINT message,WPARAM w,LPARAM l,
    UINT_PTR id,DWORD_PTR) noexcept {
    if (message==WM_MOUSEMOVE && !GetPropW(window,L"KidLock.Hover")) {
        SetPropW(window,L"KidLock.Hover",reinterpret_cast<HANDLE>(1));
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window,0}; TrackMouseEvent(&track);
        InvalidateRect(window,nullptr,FALSE);
    } else if (message==WM_MOUSELEAVE) {
        RemovePropW(window,L"KidLock.Hover"); InvalidateRect(window,nullptr,FALSE);
    } else if (message==WM_NCDESTROY) {
        RemovePropW(window,L"KidLock.Hover"); RemoveWindowSubclass(window,ButtonHover,id);
    }
    return DefSubclassProc(window,message,w,l);
}
inline void DrawButton(const DRAWITEMSTRUCT& item,const Palette& colors,bool primary) noexcept {
    const bool disabled=(item.itemState&ODS_DISABLED)!=0,pressed=(item.itemState&ODS_SELECTED)!=0;
    const bool hover=GetPropW(item.hwndItem,L"KidLock.Hover")!=nullptr;
    COLORREF fill=primary?colors.accent:colors.surface;
    if ((hover || pressed) && !disabled)
        fill=RGB((GetRValue(fill)*9+GetRValue(colors.text))/10,
                 (GetGValue(fill)*9+GetGValue(colors.text))/10,
                 (GetBValue(fill)*9+GetBValue(colors.text))/10);
    HBRUSH brush=CreateSolidBrush(fill);
    HPEN pen=CreatePen(PS_SOLID,1,primary?fill:colors.border);
    const int saved=SaveDC(item.hDC);
    SelectObject(item.hDC,brush); SelectObject(item.hDC,pen);
    if (auto font=reinterpret_cast<HFONT>(SendMessageW(item.hwndItem,WM_GETFONT,0,0))) SelectObject(item.hDC,font);
    const int radius=MulDiv(Design::radius,static_cast<int>(GetDpiForWindow(item.hwndItem)),96);
    RoundRect(item.hDC,item.rcItem.left,item.rcItem.top,item.rcItem.right,item.rcItem.bottom,radius,radius);
    SetBkMode(item.hDC,TRANSPARENT);
    SetTextColor(item.hDC,disabled?colors.disabled:(primary?colors.onAccent:colors.text));
    wchar_t text[256]{}; GetWindowTextW(item.hwndItem,text,256);
    auto rect=item.rcItem; InflateRect(&rect,-8,-2);
    DrawTextW(item.hDC,text,-1,&rect,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    if (item.itemState&ODS_FOCUS) {
        InflateRect(&rect,-3,-3); SetTextColor(item.hDC,colors.focus); DrawFocusRect(item.hDC,&rect);
    }
    RestoreDC(item.hDC,saved); DeleteObject(pen); DeleteObject(brush);
}
inline void DrawCombo(const DRAWITEMSTRUCT& item,const Palette& colors) noexcept {
    const int saved=SaveDC(item.hDC);
    const bool selected=(item.itemState&ODS_SELECTED)!=0;
    const auto background=selected?colors.accent:colors.surface;
    HBRUSH brush=CreateSolidBrush(background);
    FillRect(item.hDC,&item.rcItem,brush); DeleteObject(brush);
    SetBkMode(item.hDC,TRANSPARENT);
    SetTextColor(item.hDC,(item.itemState&ODS_DISABLED)?colors.disabled:
        (selected?colors.onAccent:colors.text));
    if (auto font=reinterpret_cast<HFONT>(SendMessageW(item.hwndItem,WM_GETFONT,0,0)))
        SelectObject(item.hDC,font);
    const auto index=item.itemID==static_cast<UINT>(-1)?
        SendMessageW(item.hwndItem,CB_GETCURSEL,0,0):static_cast<LRESULT>(item.itemID);
    wchar_t text[256]{};
    if (index>=0) {
        const auto length=SendMessageW(item.hwndItem,CB_GETLBTEXTLEN,static_cast<WPARAM>(index),0);
        if (length>=0 && length<256)
            SendMessageW(item.hwndItem,CB_GETLBTEXT,static_cast<WPARAM>(index),reinterpret_cast<LPARAM>(text));
    }
    RECT rect=item.rcItem; InflateRect(&rect,-8,0);
    DrawTextW(item.hDC,text,-1,&rect,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    if (item.itemState&ODS_FOCUS) { InflateRect(&rect,-2,-2); DrawFocusRect(item.hDC,&rect); }
    RestoreDC(item.hDC,saved);
}
}