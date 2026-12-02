// In-memory SettingsStore for tests and the demo app.
#ifndef RMG_UI_MEMORY_SETTINGS_STORE_HPP
#define RMG_UI_MEMORY_SETTINGS_STORE_HPP

#include <map>
#include <string>

#include "rmg_ui/settings_store.hpp"

namespace rmg_ui {

class MemorySettingsStore final : public SettingsStore {
  public:
    std::string getString(const std::string &key, const std::string &defaultValue) const override;
    int getInt(const std::string &key, int defaultValue) const override;
    bool getBool(const std::string &key, bool defaultValue) const override;

    void setString(const std::string &key, const std::string &value) override;
    void setInt(const std::string &key, int value) override;
    void setBool(const std::string &key, bool value) override;

  private:
    std::map<std::string, std::string> values_;
};

}  // namespace rmg_ui

#endif  // RMG_UI_MEMORY_SETTINGS_STORE_HPP
