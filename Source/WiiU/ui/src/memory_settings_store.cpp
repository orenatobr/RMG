// Implementation of MemorySettingsStore.
#include "rmg_ui/memory_settings_store.hpp"

#include <cstdlib>

namespace rmg_ui {

std::string MemorySettingsStore::getString(const std::string &key, const std::string &defaultValue) const {
    const auto it = values_.find(key);
    return it == values_.end() ? defaultValue : it->second;
}

int MemorySettingsStore::getInt(const std::string &key, int defaultValue) const {
    const auto it = values_.find(key);
    if (it == values_.end() || it->second.empty()) return defaultValue;
    char *end = nullptr;
    const long value = std::strtol(it->second.c_str(), &end, 10);
    if (end == it->second.c_str() || *end != '\0') return defaultValue;
    return static_cast<int>(value);
}

bool MemorySettingsStore::getBool(const std::string &key, bool defaultValue) const {
    const auto it = values_.find(key);
    if (it == values_.end()) return defaultValue;
    if (it->second == "true") return true;
    if (it->second == "false") return false;
    return defaultValue;
}

void MemorySettingsStore::setString(const std::string &key, const std::string &value) { values_[key] = value; }

void MemorySettingsStore::setInt(const std::string &key, int value) { values_[key] = std::to_string(value); }

void MemorySettingsStore::setBool(const std::string &key, bool value) { values_[key] = value ? "true" : "false"; }

}  // namespace rmg_ui
