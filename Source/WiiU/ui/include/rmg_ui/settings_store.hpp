// Abstract settings access. The integrator backs it with RMG-Core settings.
#ifndef RMG_UI_SETTINGS_STORE_HPP
#define RMG_UI_SETTINGS_STORE_HPP

#include <string>

namespace rmg_ui {

// Keys the UI reads and writes. Values are strings; bools use "true" or "false".
namespace settings_keys {
inline constexpr const char *kVideoAspect = "video.aspect";            // "4:3", "16:9" or "stretch".
inline constexpr const char *kVideoBilinear = "video.bilinear";        // bool.
inline constexpr const char *kVideoResolution = "video.resolution";    // int, 1 to 4 (internal multiplier).
inline constexpr const char *kVideoVsync = "video.vsync";              // bool.
inline constexpr const char *kVideoAccurateTextures = "video.accurate_textures";  // bool.
inline constexpr const char *kAudioVolume = "audio.volume";            // int, 0 to 100.
inline constexpr const char *kAudioMute = "audio.mute";                // bool.
inline constexpr const char *kMenuAccent = "menu.accent";              // int, AccentTheme index.
inline constexpr const char *kMenuSound = "menu.sound";                // bool.
inline constexpr const char *kMenuReducedMotion = "menu.reduced_motion";  // bool.
inline constexpr const char *kInputRumble = "input.rumble";            // bool, per player below.
inline constexpr const char *kInputDeadzone = "input.deadzone";        // int, 0 to 50 (percent).
}  // namespace settings_keys

class SettingsStore {
  public:
    virtual ~SettingsStore() = default;

    // Returns the stored value or defaultValue when the key is missing or malformed.
    virtual std::string getString(const std::string &key, const std::string &defaultValue) const = 0;
    virtual int getInt(const std::string &key, int defaultValue) const = 0;
    virtual bool getBool(const std::string &key, bool defaultValue) const = 0;

    virtual void setString(const std::string &key, const std::string &value) = 0;
    virtual void setInt(const std::string &key, int value) = 0;
    virtual void setBool(const std::string &key, bool value) = 0;
};

}  // namespace rmg_ui

#endif  // RMG_UI_SETTINGS_STORE_HPP
