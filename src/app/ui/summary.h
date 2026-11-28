#pragma once
#include "../application/settings.h"
#include "../display/monitors.h"
#include "strings.h"
#include <algorithm>
#include <string>

namespace kidlock {
// One compact line for the main window: interaction intensity, sound state and, only when
// several displays exist, the display mode. Advanced settings stay in Settings.
inline std::wstring SessionSummary(const Settings& settings,size_t monitorCount,Language language) {
    static constexpr Text intensities[]={Text::Gentle,Text::Normal,Text::Lively};
    wchar_t intensity[96]{};
    swprintf_s(intensity,Tr(Text::SummaryIntensity,language),
        Tr(intensities[std::min(settings.intensity,2u)],language));
    std::wstring text=intensity;
    text+=L"  ·  ";
    if (!settings.sound) text+=Tr(Text::SoundOff,language);
    else if (settings.mute) text+=Tr(Text::SoundMuted,language);
    else {
        wchar_t sound[64]{};
        swprintf_s(sound,Tr(Text::SoundOn,language),std::min(settings.volume,100u));
        text+=sound;
    }
    if (monitorCount>1) {
        static constexpr Text modes[]={Text::DisplayPrimary,Text::DisplaySelected,Text::DisplayAll};
        text+=L"  ·  ";
        text+=Tr(modes[static_cast<unsigned>(ClampDisplayMode(settings.display))],language);
    }
    return text;
}
}
