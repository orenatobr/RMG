#include "app/core_settings_store.hpp"

#include <algorithm>

#include "Settings.hpp"
#include "Volume.hpp"

namespace wiiu_app {

namespace {

// GLideN64 AspectRatio values: 0 stretch, 1 force 4:3, 2 force 16:9.
int aspectToGliden(const std::string &aspect) {
    if (aspect == "4:3")
        return 1;
    if (aspect == "16:9")
        return 2;
    return 0;
}

}  // namespace

std::string CoreSettingsStore::getString(const std::string &key, const std::string &defaultValue) const {
    if (!CoreSettingsKeyExists(kSection, key))
        return defaultValue;
    return CoreSettingsGetStringValue(kSection, key);
}

int CoreSettingsStore::getInt(const std::string &key, int defaultValue) const {
    return CoreSettingsGetIntValue(kSection, key, defaultValue);
}

bool CoreSettingsStore::getBool(const std::string &key, bool defaultValue) const {
    return CoreSettingsGetBoolValue(kSection, key, defaultValue);
}

void CoreSettingsStore::setString(const std::string &key, const std::string &value) {
    CoreSettingsSetValue(kSection, key, value);
    CoreSettingsSave();
}

void CoreSettingsStore::setInt(const std::string &key, int value) {
    CoreSettingsSetValue(kSection, key, value);
    CoreSettingsSave();
}

void CoreSettingsStore::setBool(const std::string &key, bool value) {
    CoreSettingsSetValue(kSection, key, value);
    CoreSettingsSave();
}

void CoreSettingsStore::applyDefaults() {
    namespace keys = rmg_ui::settings_keys;
    if (!CoreSettingsKeyExists(kSection, keys::kVideoAspect))
        CoreSettingsSetValue(kSection, keys::kVideoAspect, std::string("4:3"));
    if (!CoreSettingsKeyExists(kSection, keys::kVideoResolution))
        CoreSettingsSetValue(kSection, keys::kVideoResolution, 1);
    if (!CoreSettingsKeyExists(kSection, keys::kVideoBilinear))
        CoreSettingsSetValue(kSection, keys::kVideoBilinear, true);
    if (!CoreSettingsKeyExists(kSection, keys::kAudioVolume))
        CoreSettingsSetValue(kSection, keys::kAudioVolume, 80);
    CoreSettingsSave();
}

void CoreSettingsStore::applyVideoSettings() {
    namespace keys = rmg_ui::settings_keys;
    CoreSettingsSetValue("Video-GLideN64", "AspectRatio", aspectToGliden(getString(keys::kVideoAspect, "4:3")));
    CoreSettingsSetValue("Video-GLideN64", "bilinearMode", getBool(keys::kVideoBilinear, true));
    const int factor = std::clamp(getInt(keys::kVideoResolution, 1), 1, 4);
    CoreSettingsSetValue("Video-GLideN64", "UseNativeResolutionFactor", factor);
    CoreSettingsSetValue("Video-General", "VerticalSync", getBool(keys::kVideoVsync, true));
    // Without framebuffer emulation whole scenes are missing (the Banjo-Tooie world is white). Set on every launch
    // because older builds saved it off and the menu has no switch for it.
    CoreSettingsSetValue("Video-GLideN64", "EnableFBEmulation", true);
    // The accurate texture shaders are the default, as upstream. Set on every launch so a config written by an older
    // build, which forced the fast ones, cannot override the menu.
    CoreSettingsSetValue("Video-GLideN64", "EnableInaccurateTextureCoordinates",
                         !getBool(keys::kVideoAccurateTextures, true));
    CoreSettingsSave();
}

void CoreSettingsStore::applyAudioSettings() {
    namespace keys = rmg_ui::settings_keys;
    const int volume = getBool(keys::kAudioMute, false) ? 0 : std::clamp(getInt(keys::kAudioVolume, 80), 0, 100);
    CoreSetVolume(volume);
}

}  // namespace wiiu_app
