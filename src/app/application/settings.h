#pragma once
#include "../../common/platform/files.h"
#include "../ui/strings.h"
#include "../ui/design.h"
#include <sstream>
#include <charconv>
#include <set>
#include <cmath>
#include <string>

namespace kidlock {
struct WindowPlacement {
    int x=0,y=0,width=0,height=0;   // Physical pixels; width 0 means "not saved".
    bool saved() const noexcept { return width>0 && height>0; }
    bool operator==(const WindowPlacement&) const = default;
};
// Settings schema 3. Schema 0, 1 and 2 files migrate through defaults for new keys.
// The PIN itself never appears here: only whether it is enabled. pin.dat holds the hash.
// Nothing here identifies the child, records input or measures behaviour.
constexpr unsigned settingsSchema=3;
struct Settings {
    Language language=Language::System;
    ThemeChoice theme=ThemeChoice::System;
    bool closeToTray=false;
    unsigned scene=0,display=0,durationSeconds=300,intensity=0;
    std::wstring monitor;            // Selected-display id (stable target path), may be empty
    float sensitivity=0.8f;
    bool pointer=true,keyboardEffects=true,mouseEffects=true;
    bool pinEnabled=false;
    // Schema 3: parent-chosen presentation presets.
    unsigned ageProfile=0;           // 0 Baby (default), 1 Toddler, 2 Explorer
    bool prompts=true;               // Explorer-only "find the..." highlights; never scored
    bool sound=false;                // optional effects, off by default
    unsigned volume=20;              // relative KidLock gain in percent
    bool mute=false;
    unsigned pointerStyle=0;         // 0 soft circle, 1 star, 2 paw ("pointer" hides it)
    unsigned pointerSize=1;          // 0 small, 1 medium, 2 large
    WindowPlacement placement;
    bool operator==(const Settings&) const = default;
    bool Valid() const noexcept {
        return language<=Language::Japanese && theme<=ThemeChoice::Dark &&
            scene<=2 && display<=2 && intensity<=2 && ageProfile<=2 && volume<=100 &&
            pointerStyle<=2 && pointerSize<=2 && std::isfinite(sensitivity) &&
            sensitivity>=0.2f && sensitivity<=3.0f && monitor.size()<=512 &&
            (durationSeconds==0 || durationSeconds==180 || durationSeconds==300 ||
             durationSeconds==600 || durationSeconds==900) &&
            placement.width>=0 && placement.height>=0 && placement.width<=32768 && placement.height<=32768 &&
            placement.x>=-32768 && placement.x<=32768 && placement.y>=-32768 && placement.y<=32768;
    }
    static std::string EncodeText(const std::wstring& text) {
        static constexpr char digits[]="0123456789abcdef";
        std::string result;
        for (const wchar_t ch:text) for (int shift=12;shift>=0;shift-=4) result+=digits[(ch>>shift)&15];
        return result.empty()?"-":result;
    }
    static std::wstring DecodeText(const std::string& text) {
        if (text=="-") return {};
        if (text.size()%4 || text.size()>2048) throw std::runtime_error("Invalid encoded setting.");
        std::wstring result;
        for (size_t i=0;i<text.size();i+=4) {
            unsigned value=0;
            const auto parsed=std::from_chars(text.data()+i,text.data()+i+4,value,16);
            if (parsed.ec!=std::errc{} || parsed.ptr!=text.data()+i+4) throw std::runtime_error("Invalid encoded setting.");
            result+=static_cast<wchar_t>(value);
        }
        return result;
    }
    std::string Serialize() const {
        std::ostringstream output;
        output<<"KidLockSettings "<<settingsSchema<<"\nlanguage "<<static_cast<unsigned>(language)
            <<"\ntheme "<<static_cast<unsigned>(theme)<<"\nclose_to_tray "<<closeToTray
            <<"\nscene "<<scene<<"\ndisplay "<<display<<"\nmonitor "<<EncodeText(monitor)
            <<"\nduration "<<durationSeconds
            <<"\nintensity "<<intensity<<"\nsensitivity "<<sensitivity
            <<"\npointer "<<pointer<<"\nkeyboard_effects "<<keyboardEffects
            <<"\nmouse_effects "<<mouseEffects<<"\npin_enabled "<<pinEnabled
            <<"\nage_profile "<<ageProfile<<"\nprompts "<<prompts<<"\nsound "<<sound
            <<"\nvolume "<<volume<<"\nmute "<<mute<<"\npointer_style "<<pointerStyle
            <<"\npointer_size "<<pointerSize
            <<"\nwindow_x "<<placement.x<<"\nwindow_y "<<placement.y
            <<"\nwindow_width "<<placement.width<<"\nwindow_height "<<placement.height<<'\n';
        return output.str();
    }
    // Schema number of a settings file header, or ~0u when unrecognized.
    static unsigned Schema(const std::string& header) {
        for (unsigned v=0;v<=settingsSchema;++v) if (header=="KidLockSettings "+std::to_string(v)) return v;
        return ~0u;
    }
    static Settings Parse(const std::string& text) {
        if (text.size()>4096) throw std::runtime_error("Settings exceed their size bound.");
        std::istringstream input(text);
        std::string header;
        if (!std::getline(input,header)) throw std::runtime_error("Settings version missing.");
        if (!header.empty() && header.back()=='\r') header.pop_back();
        // Older native schemas migrate through defaults; old WPF settings are never imported.
        const unsigned schema=Schema(header);
        if (schema>settingsSchema) throw std::runtime_error("Unsupported settings schema.");
        const bool v2=schema>=2,v3=schema>=3;
        Settings result;
        std::set<std::string> seen;
        std::string key,value;
        while (input>>key) {
            if (!(input>>value) || !seen.insert(key).second)
                throw std::runtime_error("Malformed or duplicate setting.");
            if (key=="sensitivity") {
                float number=0;
                const auto parsed=std::from_chars(value.data(),value.data()+value.size(),number);
                if (parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size())
                    throw std::runtime_error("Invalid sensitivity.");
                result.sensitivity=number; continue;
            }
            if (key=="monitor") {
                if (!v2) throw std::runtime_error("Unknown setting.");
                result.monitor=DecodeText(value); continue;
            }
            if (key=="window_x" || key=="window_y") {
                if (!v2) throw std::runtime_error("Unknown setting.");
                int number=0;
                const auto parsed=std::from_chars(value.data(),value.data()+value.size(),number);
                if (parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size())
                    throw std::runtime_error("Invalid placement.");
                (key=="window_x"?result.placement.x:result.placement.y)=number; continue;
            }
            unsigned number=0;
            const auto parsed=std::from_chars(value.data(),value.data()+value.size(),number);
            if (parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size())
                throw std::runtime_error("Invalid numeric setting.");
            if (key=="language") result.language=static_cast<Language>(number);
            else if (key=="theme") result.theme=static_cast<ThemeChoice>(number);
            else if (key=="scene") result.scene=number;
            else if (key=="display") result.display=number;
            else if (key=="duration") result.durationSeconds=number;
            else if (key=="intensity") result.intensity=number;
            else if (v3 && key=="age_profile") result.ageProfile=number;
            else if (v3 && key=="volume") result.volume=number;
            else if (v3 && key=="pointer_style") result.pointerStyle=number;
            else if (v3 && key=="pointer_size") result.pointerSize=number;
            else if (v2 && (key=="window_width" || key=="window_height")) {
                if (number>32768) throw std::runtime_error("Invalid placement.");
                (key=="window_width"?result.placement.width:result.placement.height)=static_cast<int>(number);
            }
            else if (key=="close_to_tray" || key=="pointer" || key=="keyboard_effects" || key=="mouse_effects" ||
                     (v2 && key=="pin_enabled") || (v3 && (key=="prompts" || key=="sound" || key=="mute"))) {
                if (number>1) throw std::runtime_error("Invalid boolean setting.");
                const bool boolean=number!=0;
                if (key=="close_to_tray") result.closeToTray=boolean;
                else if (key=="pointer") result.pointer=boolean;
                else if (key=="keyboard_effects") result.keyboardEffects=boolean;
                else if (key=="mouse_effects") result.mouseEffects=boolean;
                else if (key=="prompts") result.prompts=boolean;
                else if (key=="sound") result.sound=boolean;
                else if (key=="mute") result.mute=boolean;
                else result.pinEnabled=boolean;
            } else throw std::runtime_error("Unknown setting.");
        }
        if (!result.Valid()) throw std::runtime_error("Setting outside its supported range.");
        return result;
    }
};
class SettingsStore final {
    std::filesystem::path path_;
    Settings value_;
    bool readError_=false,needsMigration_=false;
    unsigned loadedSchema_=settingsSchema;
public:
    explicit SettingsStore(std::filesystem::path directory=DataDirectory()):path_(directory/L"settings.ini") {}
    const Settings& get() const noexcept { return value_; }
    const std::filesystem::path& path() const noexcept { return path_; }
    void Preview(const Settings& value) {
        if (!value.Valid()) throw std::runtime_error("Invalid settings preview.");
        value_=value; // In-memory preview only. Saving remains an explicit separate operation.
    }
    bool readError() const noexcept { return readError_; }
    bool migrated() const noexcept { return needsMigration_; }
    // Schema the file on disk had when loaded (diagnostic note only).
    unsigned loadedSchema() const noexcept { return loadedSchema_; }
    void Load(bool createMissing=false) noexcept {
        value_=Settings{}; readError_=false; needsMigration_=false; loadedSchema_=settingsSchema;
        try {
            if (!std::filesystem::exists(path_)) { if (createMissing) Save(value_); return; }
            const auto text=ReadBoundedText(path_);
            value_=Settings::Parse(text);
            loadedSchema_=Settings::Schema(text.substr(0,text.find_first_of("\r\n")));
            needsMigration_=loadedSchema_!=settingsSchema;
            if (createMissing && needsMigration_) Save(value_);
        } catch (...) { value_=Settings{}; readError_=true; }
    }
    void Save(const Settings& settings) {
        if (!settings.Valid()) throw std::runtime_error("Invalid settings.");
        if (settings==value_ && std::filesystem::exists(path_) && !readError_ && !needsMigration_) return;
        AtomicWriteText(path_,settings.Serialize());
        value_=settings; readError_=false; needsMigration_=false;
    }
};
}
