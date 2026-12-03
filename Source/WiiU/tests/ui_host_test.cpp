// Host-side tests for the GL-free parts of the UI: settings store, script parser and ROM listing.
// Build and run with Source/WiiU/tests/run_ui_host_test.sh (host compiler, no devkitPPC needed).
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

#include "rmg_ui/input.hpp"
#include "rmg_ui/input_script.hpp"
#include "rmg_ui/memory_settings_store.hpp"
#include "rmg_ui/rom_list.hpp"
#include "rmg_ui/vertex_layout.hpp"

namespace {

void testSettingsStore() {
    rmg_ui::MemorySettingsStore store;
    assert(store.getInt("missing", 7) == 7);
    store.setInt("video.resolution", 3);
    assert(store.getInt("video.resolution", 1) == 3);
    store.setString("video.resolution", "x3");
    assert(store.getInt("video.resolution", 1) == 1);  // Malformed value falls back.
    store.setBool("audio.mute", true);
    assert(store.getBool("audio.mute", false) == true);
    store.setString("audio.mute", "maybe");
    assert(store.getBool("audio.mute", false) == false);
    std::puts("settings store: ok");
}

void testScriptParser() {
    const auto ok = rmg_ui::parseInputScript("# comment\n2.5 tap A\n0.5 goto menu\n1 touch 640 360\n3 log hi there\n");
    assert(ok.ok);
    assert(ok.steps.size() == 4);
    assert(ok.steps[0].command == rmg_ui::ScriptCommand::kGoto && ok.steps[0].text == "menu");
    assert(ok.steps[1].command == rmg_ui::ScriptCommand::kTouch && ok.steps[1].x == 640.0f);
    assert(ok.steps[2].command == rmg_ui::ScriptCommand::kTap && ok.steps[2].buttonMask == rmg_ui::kButtonA);
    assert(ok.steps[3].text == "hi there");

    assert(!rmg_ui::parseInputScript("1 tap Q").ok);
    assert(!rmg_ui::parseInputScript("x tap A").ok);
    assert(!rmg_ui::parseInputScript("1 touch 2000 0").ok);
    assert(!rmg_ui::parseInputScript("1 jump now").ok);
    std::string big(rmg_ui::kMaxScriptBytes + 1, '#');
    assert(!rmg_ui::parseInputScript(big).ok);
    std::puts("script parser: ok");
}

void testRomListing() {
    std::vector<rmg_ui::DirEntry> raw = {
        {"zeta.z64", false, 4 * 1024 * 1024},
        {"Alpha Folder", true, 0},
        {".hidden.z64", false, 1024},
        {"readme.txt", false, 100},
        {"empty.n64", false, 0},
        {"bravo.V64", false, 1024},
        {std::string(300, 'x') + ".z64", false, 1024},
        {"caf\xc3\xa9.zip", false, 2048},
    };
    const auto list = rmg_ui::buildRomListing("/vol/external01/rmg/ui_test_roms", raw);
    assert(list.size() == 4);
    assert(list[0].isDirectory && list[0].label == "Alpha Folder");
    assert(list[1].label == "bravo.V64");
    assert(list[2].label == "caf??.zip");  // UTF-8 "e acute" is two bytes, each becomes one '?'.
    assert(list[3].label == "zeta.z64");
    assert(list[3].path == "/vol/external01/rmg/ui_test_roms/zeta.z64");

    assert(rmg_ui::parentPath("/a/b/c", "/a") == "/a/b");
    assert(rmg_ui::parentPath("/a", "/a") == "/a");
    assert(rmg_ui::joinPath("/a", "../b").empty());
    assert(rmg_ui::joinPath("/a", "x/y").empty());
    std::puts("rom listing: ok");
}

// Every attribute the renderer sends must be one gx2gl can translate, and the stride must cover all attributes.
void testVertexLayout() {
    std::size_t end = 0;
    for (const rmg_ui::VertexAttribLayout &attrib : rmg_ui::kUiVertexLayout) {
        assert(rmg_ui::isGx2glSupportedAttrib(attrib));
        assert(attrib.offset + static_cast<std::size_t>(attrib.components) * sizeof(float) <= rmg_ui::kUiVertexStride);
        if (attrib.offset + 4 > end) end = attrib.offset + 4;
    }
    assert(end <= rmg_ui::kUiVertexStride);

    // Shapes gx2gl rejects: 3 components for byte and short types, and 0 or 5 components.
    assert(!rmg_ui::isGx2glSupportedAttrib({0, 3, rmg_ui::VertexComponentType::kUnsignedByte, true, 0}));
    assert(!rmg_ui::isGx2glSupportedAttrib({0, 3, rmg_ui::VertexComponentType::kUnsignedShort, false, 0}));
    assert(!rmg_ui::isGx2glSupportedAttrib({0, 0, rmg_ui::VertexComponentType::kFloat, false, 0}));
    assert(!rmg_ui::isGx2glSupportedAttrib({0, 5, rmg_ui::VertexComponentType::kFloat, false, 0}));
    assert(rmg_ui::isGx2glSupportedAttrib({0, 3, rmg_ui::VertexComponentType::kFloat, false, 0}));
    assert(rmg_ui::isGx2glSupportedAttrib({0, 4, rmg_ui::VertexComponentType::kUnsignedByte, true, 0}));
    std::puts("vertex layout: ok");
}

}  // namespace

int main() {
    testSettingsStore();
    testScriptParser();
    testRomListing();
    testVertexLayout();
    std::puts("ui host tests: all passed");
    return 0;
}
