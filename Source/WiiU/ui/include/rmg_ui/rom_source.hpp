// Directory listing provided by the integrator (SD card access lives outside the UI library).
#ifndef RMG_UI_ROM_SOURCE_HPP
#define RMG_UI_ROM_SOURCE_HPP

#include <string>
#include <vector>

#include "rmg_ui/rom_list.hpp"

namespace rmg_ui {

class RomSource {
  public:
    virtual ~RomSource() = default;

    // Returns the raw entries of dir. Failure returns an empty list.
    virtual std::vector<DirEntry> list(const std::string &dir) = 0;
};

}  // namespace rmg_ui

#endif  // RMG_UI_ROM_SOURCE_HPP
