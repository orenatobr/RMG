// SettingsStore backed by the RMG-Core settings (mupen64plus.cfg on the SD card).
#ifndef RMG_WIIU_APP_CORE_SETTINGS_STORE_HPP
#define RMG_WIIU_APP_CORE_SETTINGS_STORE_HPP

#include <string>

#include "rmg_ui/settings_store.hpp"

namespace wiiu_app {

/**
 * Stores every UI key in the "RMG-WiiU" section and maps the video keys onto the GLideN64 sections when
 * applyVideoSettings() runs (before a game starts).
 */
class CoreSettingsStore final : public rmg_ui::SettingsStore {
  public:
    static constexpr const char *kSection = "RMG-WiiU";

    std::string getString(const std::string &key, const std::string &defaultValue) const override;
    int getInt(const std::string &key, int defaultValue) const override;
    bool getBool(const std::string &key, bool defaultValue) const override;

    void setString(const std::string &key, const std::string &value) override;
    void setInt(const std::string &key, int value) override;
    void setBool(const std::string &key, bool value) override;

    /**
     * Writes Wii U friendly defaults for keys that do not exist yet (frame buffer emulation off, since the
     * GPU path is the slow one), then saves. Call once after CoreInit().
     */
    void applyDefaults();

    /** Maps the video.* keys onto the GLideN64 and Video-General sections. Call before starting a game. */
    void applyVideoSettings();

    /** Pushes audio.volume and audio.mute to the running core. Call once emulation is running. */
    void applyAudioSettings();
};

}  // namespace wiiu_app

#endif  // RMG_WIIU_APP_CORE_SETTINGS_STORE_HPP
