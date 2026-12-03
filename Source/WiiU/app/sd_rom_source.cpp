#include "app/sd_rom_source.hpp"

#include <dirent.h>
#include <sys/stat.h>

#include <cstring>

#include "rmg_ui/rom_list.hpp"

namespace wiiu_app {

std::vector<rmg_ui::DirEntry> SdRomSource::list(const std::string &dir) {
    std::vector<rmg_ui::DirEntry> entries;
    if (dir.empty() || dir.size() > rmg_ui::kMaxPathLength)
        return entries;

    DIR *handle = opendir(dir.c_str());
    if (handle == nullptr)
        return entries;

    while (entries.size() < kMaxEntries) {
        const dirent *item = readdir(handle);
        if (item == nullptr)
            break;
        const char *name = item->d_name;
        if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0)
            continue;
        // Names come from the SD card and are untrusted: skip anything that cannot be joined safely.
        const std::size_t length = std::strlen(name);
        if (length == 0 || length > rmg_ui::kMaxNameLength)
            continue;

        rmg_ui::DirEntry entry;
        entry.name.assign(name, length);
        struct stat info;
        const std::string full = dir + "/" + entry.name;
        if (full.size() <= rmg_ui::kMaxPathLength && stat(full.c_str(), &info) == 0) {
            entry.isDirectory = S_ISDIR(info.st_mode);
            entry.sizeBytes = entry.isDirectory ? 0 : static_cast<uint64_t>(info.st_size);
        }
        entries.push_back(std::move(entry));
    }
    closedir(handle);
    return entries;
}

}  // namespace wiiu_app
