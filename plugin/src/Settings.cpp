/*---------------------------------------------------------*\
| Settings.cpp                                              |
\*---------------------------------------------------------*/

#include "Settings.h"

#include <algorithm>
#include <cctype>

namespace ambi
{

static std::atomic<int> ui_language_state{ (int)UiLanguage::Auto };

KeyboardLedCalibrationMap DefaultKeyboardLedCalibration()
{
    /*-----------------------------------------------------*\
    | Default per-key red-channel efficiencies for XPG      |
    | Summoner: F3, F4, 4, 5, R, T, G, B have a failed/     |
    | intermittent red channel (0.0 = keep full brightness  |
    | by substituting missing red into working channels on  |
    | red/orange/crimson so keys never go dark); I has a    |
    | dimmed ~55% red die (0.55 = exact white/colour        |
    | balance). Editable in Ambilight.json and optional via |
    | `keyboard_led_fix`.                                   |
    \*-----------------------------------------------------*/
    return {
        { "Key: F3", { 0.0,  1.0, 1.0 } },
        { "Key: F4", { 0.0,  1.0, 1.0 } },
        { "Key: 4",  { 0.0,  1.0, 1.0 } },
        { "Key: 5",  { 0.0,  1.0, 1.0 } },
        { "Key: R",  { 0.0,  1.0, 1.0 } },
        { "Key: T",  { 0.0,  1.0, 1.0 } },
        { "Key: G",  { 0.0,  1.0, 1.0 } },
        { "Key: B",  { 0.0,  1.0, 1.0 } },
        { "Key: I",  { 0.55, 1.0, 1.0 } },
    };
}

void AmbilightSettings::Clamp()
{
    if(language != UiLanguage::Auto && language != UiLanguage::English && language != UiLanguage::Russian)
    {
        language = UiLanguage::Auto;
    }

    monitor_index             = std::max(0, monitor_index);
    fps                       = std::max(1, std::min(240, fps));
    black_threshold           = std::max(1, std::min(100, black_threshold));
    brightness                = std::max(1, std::min(100, brightness));
    min_brightness            = std::max(0, std::min(100, min_brightness));
    smoothness                = std::max(1, std::min(100, smoothness));
    keyboard_led_fix_strength = std::max(KEYBOARD_LED_FIX_STRENGTH_MIN,
                                         std::min(KEYBOARD_LED_FIX_STRENGTH_MAX, keyboard_led_fix_strength));

    for(auto& kv : keyboard_led_calibration)
    {
        kv.second.r = std::max(0.0, std::min(1.0, kv.second.r));
        kv.second.g = std::max(0.0, std::min(1.0, kv.second.g));
        kv.second.b = std::max(0.0, std::min(1.0, kv.second.b));
    }

    if((int)keyboard_pattern < 0 || (int)keyboard_pattern >= (int)KeyboardPattern::Count)
    {
        keyboard_pattern = KeyboardPattern::None;
    }

    schedule_start_h = std::max(0, std::min(23, schedule_start_h));
    schedule_start_m = std::max(0, std::min(59, schedule_start_m));
    schedule_stop_h  = std::max(0, std::min(23, schedule_stop_h));
    schedule_stop_m  = std::max(0, std::min(59, schedule_stop_m));
}

const char* AlgoName(Algo algo)
{
    switch(algo)
    {
        case Algo::Average:     return "Average";
        case Algo::CenterFocus: return "Center Focus";
        default:                return "Dominant";
    }
}

Algo AlgoFromName(const std::string& name)
{
    if(name == "Average")
    {
        return Algo::Average;
    }

    if(name == "Center Focus")
    {
        return Algo::CenterFocus;
    }

    return Algo::Dominant;
}

const char* LanguageCode(UiLanguage language)
{
    switch(language)
    {
        case UiLanguage::English: return "en";
        case UiLanguage::Russian: return "ru";
        default:                  return "auto";
    }
}

UiLanguage LanguageFromCode(const std::string& code)
{
    std::string lower;
    lower.reserve(code.size());

    for(unsigned char c : code)
    {
        lower.push_back((char)std::tolower(c));
    }

    if(lower == "en" || lower == "en_us" || lower == "en-us" || lower == "english")
    {
        return UiLanguage::English;
    }

    if(lower == "ru" || lower == "ru_ru" || lower == "ru-ru" || lower == "russian" || code == "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9")
    {
        return UiLanguage::Russian;
    }

    return UiLanguage::Auto;
}

void SetUiLanguage(UiLanguage language)
{
    ui_language_state.store((int)language);
}

UiLanguage GetUiLanguage()
{
    int value = ui_language_state.load();

    if(value == (int)UiLanguage::English)
    {
        return UiLanguage::English;
    }

    if(value == (int)UiLanguage::Russian)
    {
        return UiLanguage::Russian;
    }

    return UiLanguage::Auto;
}

AmbilightSettings SettingsStore::Get() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return settings;
}

void SettingsStore::Set(const AmbilightSettings& new_settings)
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        settings = new_settings;
        settings.Clamp();
    }
    version++;
}

void SettingsStore::Update(const std::function<void(AmbilightSettings&)>& change)
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        change(settings);
        settings.Clamp();
    }
    version++;
}

}
