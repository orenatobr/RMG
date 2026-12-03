// ROM directory listing rules. GL-free so the host test can exercise them.
#ifndef RMG_UI_ROM_LIST_HPP
#define RMG_UI_ROM_LIST_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace rmg_ui {

// Raw directory entry as reported by the file system. Names are untrusted input.
struct DirEntry {
    std::string name;
    bool isDirectory = false;
    uint64_t sizeBytes = 0;
};

// A browsable entry: either a folder or a supported ROM file.
struct RomEntry {
    std::string label;  // Sanitized display name.
    std::string path;   // Full path, built from the directory and the raw name.
    bool isDirectory = false;
    uint64_t sizeBytes = 0;
};

// Upper bounds applied to every value that comes from the SD card.
inline constexpr std::size_t kMaxNameLength = 255;
inline constexpr std::size_t kMaxPathLength = 511;
inline constexpr std::size_t kMaxLabelLength = 64;
inline constexpr uint64_t kMaxRomBytes = 128ull * 1024ull * 1024ull;

// Returns true for .z64, .n64, .v64, .zip and .7z (case-insensitive).
bool isSupportedRomName(const std::string &name);

// Replaces non-printable and non-ASCII bytes with '?' and truncates to maxLength characters.
std::string sanitizeLabel(const std::string &name, std::size_t maxLength);

// Joins a directory and a child name with one slash. Returns an empty string if the result is too long
// or the child name contains a path separator.
std::string joinPath(const std::string &dir, const std::string &child);

// Returns the parent of dir, or dir itself if it is already the root.
std::string parentPath(const std::string &dir, const std::string &root);

// Filters raw entries (hidden names, unsupported files, empty or oversized files, overlong names),
// then sorts folders first and names case-insensitively.
std::vector<RomEntry> buildRomListing(const std::string &dir, const std::vector<DirEntry> &raw);

}  // namespace rmg_ui

#endif  // RMG_UI_ROM_LIST_HPP
