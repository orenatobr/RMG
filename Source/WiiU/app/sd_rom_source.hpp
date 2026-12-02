// Directory listing for the ROM browser, backed by the SD card file system.
#ifndef RMG_WIIU_APP_SD_ROM_SOURCE_HPP
#define RMG_WIIU_APP_SD_ROM_SOURCE_HPP

#include <string>
#include <vector>

#include "rmg_ui/rom_source.hpp"

namespace wiiu_app {

/** Lists directories on the SD card. Names are returned raw, the UI sanitizes them. */
class SdRomSource final : public rmg_ui::RomSource {
  public:
    /** Upper bound on the number of entries returned for one directory. */
    static constexpr std::size_t kMaxEntries = 4096;

    /**
     * Returns the entries of dir without "." and "..".
     * @param dir Absolute directory path.
     * @return The entries (at most kMaxEntries), or an empty list when dir cannot be read.
     */
    std::vector<rmg_ui::DirEntry> list(const std::string &dir) override;
};

}  // namespace wiiu_app

#endif  // RMG_WIIU_APP_SD_ROM_SOURCE_HPP
