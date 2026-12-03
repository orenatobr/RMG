// Implementation of the ROM listing rules.
#include "rmg_ui/rom_list.hpp"

#include <algorithm>
#include <cctype>

namespace rmg_ui {
namespace {

std::string toLower(const std::string &s) {
    std::string out = s;
    for (char &c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool isHidden(const std::string &name) { return !name.empty() && name[0] == '.'; }

}  // namespace

bool isSupportedRomName(const std::string &name) {
    static const char *const kExtensions[] = {".z64", ".n64", ".v64", ".zip", ".7z"};
    const std::string lower = toLower(name);
    for (const char *ext : kExtensions) {
        const std::size_t len = std::char_traits<char>::length(ext);
        if (lower.size() > len && lower.compare(lower.size() - len, len, ext) == 0) return true;
    }
    return false;
}

std::string sanitizeLabel(const std::string &name, std::size_t maxLength) {
    std::string out;
    out.reserve(std::min(name.size(), maxLength));
    for (unsigned char c : name) {
        if (out.size() >= maxLength) break;
        out.push_back((c >= 0x20 && c < 0x7f) ? static_cast<char>(c) : '?');
    }
    return out;
}

std::string joinPath(const std::string &dir, const std::string &child) {
    if (child.empty() || child.find('/') != std::string::npos) return std::string();
    std::string path = dir;
    if (!path.empty() && path.back() != '/') path.push_back('/');
    path += child;
    if (path.size() > kMaxPathLength) return std::string();
    return path;
}

std::string parentPath(const std::string &dir, const std::string &root) {
    if (dir == root || dir.size() <= root.size()) return dir;
    const std::size_t slash = dir.find_last_of('/');
    if (slash == std::string::npos || slash < root.size()) return root;
    return dir.substr(0, slash);
}

std::vector<RomEntry> buildRomListing(const std::string &dir, const std::vector<DirEntry> &raw) {
    std::vector<RomEntry> out;
    out.reserve(raw.size());
    for (const DirEntry &entry : raw) {
        if (entry.name.empty() || entry.name.size() > kMaxNameLength || isHidden(entry.name)) continue;
        if (!entry.isDirectory) {
            if (!isSupportedRomName(entry.name)) continue;
            if (entry.sizeBytes == 0 || entry.sizeBytes > kMaxRomBytes) continue;
        }
        const std::string path = joinPath(dir, entry.name);
        if (path.empty()) continue;
        RomEntry rom;
        rom.label = sanitizeLabel(entry.name, kMaxLabelLength);
        rom.path = path;
        rom.isDirectory = entry.isDirectory;
        rom.sizeBytes = entry.isDirectory ? 0 : entry.sizeBytes;
        out.push_back(rom);
    }
    std::sort(out.begin(), out.end(), [](const RomEntry &a, const RomEntry &b) {
        if (a.isDirectory != b.isDirectory) return a.isDirectory;
        return toLower(a.label) < toLower(b.label);
    });
    return out;
}

}  // namespace rmg_ui
