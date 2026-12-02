/*
 * Controller input for the Wii U port, see wiiu_input.hpp.
 *
 * The stick gate and the rumble pak protocol are ported from Source/RMG-Input/main.cpp so both front ends
 * behave the same. The plugin only reads the devices in GetKeys(), one poll per player and emulated frame.
 */
#include "wiiu_input.hpp"

#include <coreinit/debug.h>
#include <coreinit/mutex.h>
#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <vpad/input.h>
#include <wut_types.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "m64p/api/m64p_plugin.h"

#define INPUT_LOG(fmt, ...) OSReport("[input] " fmt "\n", ##__VA_ARGS__)

namespace wiiu_input
{
namespace
{

//
// Constants
//

// N64 stick range and octagon, the same values as RMG-Input
constexpr double kN64AxisPeak = 85.0;
constexpr double kN64MaxDiagonal = 69.0;

// C buttons are set while the right stick is pushed past this fraction of its range
constexpr float kCStickThreshold = 0.6f;

// script limits, the file comes from the user writable SD card
constexpr long kMaxScriptFileSize = 16 * 1024;
constexpr size_t kMaxScriptLineLength = 128;
constexpr size_t kMaxScriptEntries = 512;
constexpr size_t kMaxScriptTokens = 8;

// rumble pak protocol, see the RD_* and PAK_IO_RUMBLE values of RMG-Input
constexpr unsigned char RD_READPAK = 0x02;
constexpr unsigned char RD_WRITEPAK = 0x03;
constexpr unsigned int PAK_IO_RUMBLE = 0xC000;
constexpr unsigned int PAK_RUMBLE_DETECT_START = 0x8000;
constexpr unsigned int PAK_RUMBLE_DETECT_END = 0x9000;

// GamePad rumble pattern, the motor plays it until VPADStopMotor()
constexpr uint8_t kRumblePattern[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// number of GetKeys() polls before the script cursor is reset (keeps the poll index bounded)
constexpr uint32_t kScriptPollMax = 999999999u;

//
// Button tables: device bit -> normalized Button
//

struct Binding
{
    uint32_t raw;
    uint32_t button;
};

constexpr Binding kVpadBindings[] = {
    {VPAD_BUTTON_A, BUTTON_A},
    {VPAD_BUTTON_B, BUTTON_B},
    {VPAD_BUTTON_X, BUTTON_X},
    {VPAD_BUTTON_Y, BUTTON_Y},
    {VPAD_BUTTON_L, BUTTON_L},
    {VPAD_BUTTON_R, BUTTON_R},
    {VPAD_BUTTON_ZL, BUTTON_ZL},
    {VPAD_BUTTON_ZR, BUTTON_ZR},
    {VPAD_BUTTON_PLUS, BUTTON_PLUS},
    {VPAD_BUTTON_MINUS, BUTTON_MINUS},
    {VPAD_BUTTON_HOME, BUTTON_HOME},
    {VPAD_BUTTON_UP, BUTTON_UP},
    {VPAD_BUTTON_DOWN, BUTTON_DOWN},
    {VPAD_BUTTON_LEFT, BUTTON_LEFT},
    {VPAD_BUTTON_RIGHT, BUTTON_RIGHT},
    {VPAD_BUTTON_STICK_L, BUTTON_STICK_L},
    {VPAD_BUTTON_STICK_R, BUTTON_STICK_R},
};

// Wii Remote, held sideways: the 1 and 2 buttons become X and Y
constexpr Binding kWpadBindings[] = {
    {WPAD_BUTTON_A, BUTTON_A},
    {WPAD_BUTTON_B, BUTTON_B},
    {WPAD_BUTTON_1, BUTTON_X},
    {WPAD_BUTTON_2, BUTTON_Y},
    {WPAD_BUTTON_PLUS, BUTTON_PLUS},
    {WPAD_BUTTON_MINUS, BUTTON_MINUS},
    {WPAD_BUTTON_HOME, BUTTON_HOME},
    {WPAD_BUTTON_UP, BUTTON_UP},
    {WPAD_BUTTON_DOWN, BUTTON_DOWN},
    {WPAD_BUTTON_LEFT, BUTTON_LEFT},
    {WPAD_BUTTON_RIGHT, BUTTON_RIGHT},
};

constexpr Binding kNunchukBindings[] = {
    {WPAD_NUNCHUK_BUTTON_Z, BUTTON_ZL},
    {WPAD_NUNCHUK_BUTTON_C, BUTTON_ZR},
};

constexpr Binding kProBindings[] = {
    {WPAD_PRO_BUTTON_A, BUTTON_A},
    {WPAD_PRO_BUTTON_B, BUTTON_B},
    {WPAD_PRO_BUTTON_X, BUTTON_X},
    {WPAD_PRO_BUTTON_Y, BUTTON_Y},
    {WPAD_PRO_BUTTON_L, BUTTON_L},
    {WPAD_PRO_BUTTON_R, BUTTON_R},
    {WPAD_PRO_BUTTON_ZL, BUTTON_ZL},
    {WPAD_PRO_BUTTON_ZR, BUTTON_ZR},
    {WPAD_PRO_BUTTON_PLUS, BUTTON_PLUS},
    {WPAD_PRO_BUTTON_MINUS, BUTTON_MINUS},
    {WPAD_PRO_BUTTON_HOME, BUTTON_HOME},
    {WPAD_PRO_BUTTON_UP, BUTTON_UP},
    {WPAD_PRO_BUTTON_DOWN, BUTTON_DOWN},
    {WPAD_PRO_BUTTON_LEFT, BUTTON_LEFT},
    {WPAD_PRO_BUTTON_RIGHT, BUTTON_RIGHT},
    {WPAD_PRO_BUTTON_STICK_L, BUTTON_STICK_L},
    {WPAD_PRO_BUTTON_STICK_R, BUTTON_STICK_R},
};

constexpr Binding kClassicBindings[] = {
    {WPAD_CLASSIC_BUTTON_A, BUTTON_A},
    {WPAD_CLASSIC_BUTTON_B, BUTTON_B},
    {WPAD_CLASSIC_BUTTON_X, BUTTON_X},
    {WPAD_CLASSIC_BUTTON_Y, BUTTON_Y},
    {WPAD_CLASSIC_BUTTON_L, BUTTON_L},
    {WPAD_CLASSIC_BUTTON_R, BUTTON_R},
    {WPAD_CLASSIC_BUTTON_ZL, BUTTON_ZL},
    {WPAD_CLASSIC_BUTTON_ZR, BUTTON_ZR},
    {WPAD_CLASSIC_BUTTON_PLUS, BUTTON_PLUS},
    {WPAD_CLASSIC_BUTTON_MINUS, BUTTON_MINUS},
    {WPAD_CLASSIC_BUTTON_HOME, BUTTON_HOME},
    {WPAD_CLASSIC_BUTTON_UP, BUTTON_UP},
    {WPAD_CLASSIC_BUTTON_DOWN, BUTTON_DOWN},
    {WPAD_CLASSIC_BUTTON_LEFT, BUTTON_LEFT},
    {WPAD_CLASSIC_BUTTON_RIGHT, BUTTON_RIGHT},
};

struct NamedButton
{
    const char* name;
    uint32_t button;
};

// names accepted by the script format
constexpr NamedButton kNamedButtons[] = {
    {"A", BUTTON_A},         {"B", BUTTON_B},         {"X", BUTTON_X},         {"Y", BUTTON_Y},
    {"L", BUTTON_L},         {"R", BUTTON_R},         {"ZL", BUTTON_ZL},       {"ZR", BUTTON_ZR},
    {"PLUS", BUTTON_PLUS},   {"MINUS", BUTTON_MINUS}, {"HOME", BUTTON_HOME},   {"UP", BUTTON_UP},
    {"DOWN", BUTTON_DOWN},   {"LEFT", BUTTON_LEFT},   {"RIGHT", BUTTON_RIGHT}, {"STICK_L", BUTTON_STICK_L},
    {"STICK_R", BUTTON_STICK_R}, {"C_UP", BUTTON_C_UP}, {"C_DOWN", BUTTON_C_DOWN},
    {"C_LEFT", BUTTON_C_LEFT}, {"C_RIGHT", BUTTON_C_RIGHT},
};

//
// Shared state, guarded by a coreinit mutex: written by the emulation thread, read by the UI
//

PlayerMapping make_default_mapping(int player);

struct ScriptEntry
{
    uint32_t poll;
    uint32_t buttons;
};

struct SharedState
{
    OSMutex mutex;
    PadState pads[kPlayerCount];
    PlayerMapping mappings[kPlayerCount];
    CONTROL* controls = nullptr;
    bool rumbling[kPlayerCount] = {false, false, false, false};
    uint32_t pollIndex = 0;
    uint32_t lastLoggedButtons = 0;

    bool scriptActive = false;
    std::vector<ScriptEntry> script;
    size_t scriptCursor = 0;
    uint32_t scriptButtons = 0;

    SharedState()
    {
        OSInitMutex(&mutex);
        for (int p = 0; p < kPlayerCount; ++p)
        {
            mappings[p] = make_default_mapping(p);
        }
    }
};

SharedState l_state;

class Lock
{
public:
    Lock() { OSLockMutex(&l_state.mutex); }
    ~Lock() { OSUnlockMutex(&l_state.mutex); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};

//
// Helpers
//

bool is_valid_player(int player)
{
    return player >= 0 && player < kPlayerCount;
}

bool is_valid_source(Source source)
{
    return static_cast<uint8_t>(source) <= static_cast<uint8_t>(Source::Wpad3);
}

int wpad_channel(Source source)
{
    return static_cast<int>(source) - static_cast<int>(Source::Wpad0);
}

bool is_wpad(Source source)
{
    return source >= Source::Wpad0 && source <= Source::Wpad3;
}

// maps a range [inLow, inHigh] to [outLow, outHigh]
double map_range_to_range(double value, double inLow, double inHigh, double outLow, double outHigh)
{
    return (value - inLow) * (outHigh - outLow) / (inHigh - inLow) + outLow;
}

double apply_deadzone(double input, double deadzone)
{
    const double inputAbsolute = std::abs(input);
    if (inputAbsolute <= deadzone)
    {
        return 0.0;
    }
    return std::copysign(map_range_to_range(inputAbsolute, deadzone, 1.0, 0.0, 1.0), input);
}

// Octagonal gate of the N64 stick, ported from RMG-Input (credit: MerryMage, fzurita and kev4cards).
void simulate_octagon(double deadzone, double inputX, double inputY, int& outputX, int& outputY)
{
    const double maxAxis = kN64AxisPeak;
    const double maxDiagonal = kN64MaxDiagonal;
    const double maxInputRadius = std::sqrt(2.0) * (maxDiagonal + deadzone * (maxAxis - maxDiagonal));

    double ax = inputX * maxInputRadius;
    double ay = inputY * maxInputRadius;

    double distance = std::hypot(ax, ay);
    if (distance > maxInputRadius)
    {
        const double scale = maxInputRadius / distance;
        ax *= scale;
        ay *= scale;
    }

    if (ax != 0.0 && ay != 0.0)
    {
        const double slope = ay / ax;
        double edgex = std::copysign(maxAxis / (std::abs(slope) + (maxAxis - maxDiagonal) / maxDiagonal), ax);
        const double edgey = std::copysign(
            std::min(std::abs(edgex * slope), maxAxis / (1.0 / std::abs(slope) + (maxAxis - maxDiagonal) / maxDiagonal)),
            ay);
        edgex = edgey / slope;

        distance = std::hypot(ax, ay);
        const double distanceToOctagonalEdge = std::hypot(edgex, edgey);
        if (distance > distanceToOctagonalEdge)
        {
            ax = edgex;
            ay = edgey;
        }
    }

    if (std::abs(ax) > maxAxis) ax = std::copysign(maxAxis, ax);
    if (std::abs(ay) > maxAxis) ay = std::copysign(maxAxis, ay);

    outputX = static_cast<int>(ax);
    outputY = static_cast<int>(ay);
}

// Right stick pushed far enough counts as a C button press.
uint32_t c_buttons_from_stick(float x, float y)
{
    uint32_t buttons = 0;
    if (y > kCStickThreshold) buttons |= BUTTON_C_UP;
    if (y < -kCStickThreshold) buttons |= BUTTON_C_DOWN;
    if (x < -kCStickThreshold) buttons |= BUTTON_C_LEFT;
    if (x > kCStickThreshold) buttons |= BUTTON_C_RIGHT;
    return buttons;
}

uint32_t translate(uint32_t raw, const Binding* bindings, size_t count)
{
    uint32_t buttons = 0;
    for (size_t i = 0; i < count; ++i)
    {
        if (raw & bindings[i].raw)
        {
            buttons |= bindings[i].button;
        }
    }
    return buttons;
}

// Reads the GamePad. Returns the normalized state, connected is false when VPAD reports no sample.
PadState read_gamepad(void)
{
    PadState state;
    state.source = Source::GamePad;

    VPADStatus status{};
    VPADReadError error = VPAD_READ_SUCCESS;
    const int32_t count = VPADRead(VPAD_CHAN_0, &status, 1, &error);
    if (count <= 0 || error != VPAD_READ_SUCCESS)
    {
        return state;
    }

    state.connected = true;
    state.buttons = translate(status.hold, kVpadBindings, sizeof(kVpadBindings) / sizeof(kVpadBindings[0]));
    state.stickX = status.leftStick.x;
    state.stickY = status.leftStick.y;
    state.cStickX = status.rightStick.x;
    state.cStickY = status.rightStick.y;
    state.buttons |= c_buttons_from_stick(state.cStickX, state.cStickY);
    return state;
}

// Reads a Wii U or Wii controller on the given KPAD channel (Pro, Classic, Wii Remote with Nunchuk).
PadState read_wpad(Source source)
{
    PadState state;
    state.source = source;

    KPADStatus status{};
    const int32_t count = KPADRead(static_cast<KPADChan>(wpad_channel(source)), &status, 1);
    if (count <= 0 || status.error != KPAD_ERROR_OK)
    {
        return state;
    }

    state.connected = true;
    state.buttons = translate(status.hold, kWpadBindings, sizeof(kWpadBindings) / sizeof(kWpadBindings[0]));

    switch (status.extensionType)
    {
        case WPAD_EXT_PRO_CONTROLLER:
            state.buttons |= translate(status.pro.hold, kProBindings, sizeof(kProBindings) / sizeof(kProBindings[0]));
            state.stickX = status.pro.leftStick.x;
            state.stickY = status.pro.leftStick.y;
            state.cStickX = status.pro.rightStick.x;
            state.cStickY = status.pro.rightStick.y;
            break;
        case WPAD_EXT_CLASSIC:
            state.buttons |= translate(status.classic.hold, kClassicBindings, sizeof(kClassicBindings) / sizeof(kClassicBindings[0]));
            state.stickX = status.classic.leftStick.x;
            state.stickY = status.classic.leftStick.y;
            state.cStickX = status.classic.rightStick.x;
            state.cStickY = status.classic.rightStick.y;
            break;
        case WPAD_EXT_NUNCHUK:
            state.buttons |= translate(status.nunchuk.hold, kNunchukBindings, sizeof(kNunchukBindings) / sizeof(kNunchukBindings[0]));
            state.stickX = status.nunchuk.stick.x;
            state.stickY = status.nunchuk.stick.y;
            break;
        default:
            break;
    }

    state.buttons |= c_buttons_from_stick(state.cStickX, state.cStickY);
    return state;
}

PadState read_source(Source source)
{
    if (source == Source::GamePad)
    {
        return read_gamepad();
    }
    if (is_wpad(source))
    {
        return read_wpad(source);
    }
    PadState state;
    state.source = Source::None;
    return state;
}

// Same checksum as RMG-Input (data_crc), it protects the 32 data bytes of a pak transfer.
unsigned char data_crc(const unsigned char* data, int length)
{
    unsigned char remainder = data[0];
    int byte = 1;
    unsigned char bit = 0;

    while (byte <= length)
    {
        const int highBit = ((remainder & 0x80) != 0);
        remainder = remainder << 1;
        remainder += (byte < length && (data[byte] & (0x80 >> bit))) ? 1 : 0;
        remainder ^= highBit ? 0x85 : 0;
        bit++;
        if (bit > 7)
        {
            bit = 0;
            byte++;
        }
    }
    return remainder;
}

// Starts or stops the rumble motor of player. Called with the state lock held.
void set_rumble_locked(int player, bool on)
{
    if (l_state.rumbling[player] == on)
    {
        return;
    }
    l_state.rumbling[player] = on;

    const Source source = l_state.mappings[player].source;
    if (source == Source::GamePad)
    {
        if (on)
        {
            VPADControlMotor(VPAD_CHAN_0, kRumblePattern, sizeof(kRumblePattern));
        }
        else
        {
            VPADStopMotor(VPAD_CHAN_0);
        }
    }
    else if (is_wpad(source))
    {
        WPADControlMotor(static_cast<WPADChan>(wpad_channel(source)), on ? TRUE : FALSE);
    }
}

PlayerMapping make_default_mapping(int player)
{
    PlayerMapping mapping;
    if (player == 0)
    {
        mapping.source = Source::GamePad;
    }
    else
    {
        // players 2 to 4 read the Wii controllers on KPAD channels 0 to 2
        mapping.source = static_cast<Source>(static_cast<int>(Source::Wpad0) + (player - 1));
    }
    mapping.deadzone = 0.2f;
    mapping.buttons[static_cast<size_t>(N64Button::A)] = BUTTON_A;
    mapping.buttons[static_cast<size_t>(N64Button::B)] = BUTTON_B;
    mapping.buttons[static_cast<size_t>(N64Button::Z)] = BUTTON_ZL | BUTTON_ZR;
    mapping.buttons[static_cast<size_t>(N64Button::Start)] = BUTTON_PLUS;
    mapping.buttons[static_cast<size_t>(N64Button::L)] = BUTTON_L;
    mapping.buttons[static_cast<size_t>(N64Button::R)] = BUTTON_R;
    mapping.buttons[static_cast<size_t>(N64Button::DUp)] = BUTTON_UP;
    mapping.buttons[static_cast<size_t>(N64Button::DDown)] = BUTTON_DOWN;
    mapping.buttons[static_cast<size_t>(N64Button::DLeft)] = BUTTON_LEFT;
    mapping.buttons[static_cast<size_t>(N64Button::DRight)] = BUTTON_RIGHT;
    mapping.buttons[static_cast<size_t>(N64Button::CUp)] = BUTTON_C_UP;
    mapping.buttons[static_cast<size_t>(N64Button::CDown)] = BUTTON_C_DOWN;
    mapping.buttons[static_cast<size_t>(N64Button::CLeft)] = BUTTON_C_LEFT;
    mapping.buttons[static_cast<size_t>(N64Button::CRight)] = BUTTON_C_RIGHT;
    return mapping;
}

// Splits "A+B+C" into the named buttons, returns false on an unknown name or too many tokens.
bool parse_buttons(const std::string& text, uint32_t& buttons)
{
    buttons = 0;
    if (text == "NONE")
    {
        return true;
    }

    size_t tokens = 0;
    size_t start = 0;
    while (start <= text.size())
    {
        size_t end = text.find('+', start);
        if (end == std::string::npos)
        {
            end = text.size();
        }
        const std::string token = text.substr(start, end - start);
        if (++tokens > kMaxScriptTokens)
        {
            return false;
        }

        bool found = false;
        for (const NamedButton& named : kNamedButtons)
        {
            if (token == named.name)
            {
                buttons |= named.button;
                found = true;
                break;
            }
        }
        if (!found)
        {
            return false;
        }
        start = end + 1;
    }
    return true;
}

// Parses one script line "<poll> <buttons>". Returns false when the line is malformed.
bool parse_script_line(const std::string& line, ScriptEntry& entry)
{
    const size_t space = line.find_first_of(" \t");
    if (space == std::string::npos || space == 0 || space > 9)
    {
        return false;
    }

    const std::string pollText = line.substr(0, space);
    for (char c : pollText)
    {
        if (c < '0' || c > '9')
        {
            return false;
        }
    }
    const unsigned long poll = std::strtoul(pollText.c_str(), nullptr, 10);
    if (poll > kScriptPollMax)
    {
        return false;
    }

    const size_t first = line.find_first_not_of(" \t", space);
    if (first == std::string::npos)
    {
        return false;
    }
    std::string buttonText = line.substr(first);
    while (!buttonText.empty() && (buttonText.back() == ' ' || buttonText.back() == '\t'))
    {
        buttonText.pop_back();
    }

    entry.poll = static_cast<uint32_t>(poll);
    return parse_buttons(buttonText, entry.buttons);
}

// Reads the script file into entries, validating every limit. Returns false on any error.
bool read_script(const std::string& path, std::vector<ScriptEntry>& entries)
{
    FILE* file = std::fopen(path.c_str(), "rb");
    if (file == nullptr)
    {
        INPUT_LOG("script: cannot open %s", path.c_str());
        return false;
    }

    bool ok = false;
    std::string content;
    if (std::fseek(file, 0, SEEK_END) == 0)
    {
        const long size = std::ftell(file);
        if (size >= 0 && size <= kMaxScriptFileSize && std::fseek(file, 0, SEEK_SET) == 0)
        {
            content.resize(static_cast<size_t>(size));
            ok = size == 0 || std::fread(&content[0], 1, content.size(), file) == content.size();
        }
    }
    std::fclose(file);

    if (!ok)
    {
        INPUT_LOG("script: %s is larger than %ld bytes or unreadable", path.c_str(), kMaxScriptFileSize);
        return false;
    }

    entries.clear();
    size_t lineNumber = 0;
    size_t start = 0;
    uint32_t lastPoll = 0;
    while (start < content.size())
    {
        size_t end = content.find('\n', start);
        if (end == std::string::npos)
        {
            end = content.size();
        }
        std::string line = content.substr(start, end - start);
        start = end + 1;
        ++lineNumber;

        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        if (line.size() > kMaxScriptLineLength)
        {
            INPUT_LOG("script: line %u is too long", static_cast<unsigned int>(lineNumber));
            return false;
        }

        const size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#')
        {
            continue;
        }

        ScriptEntry entry{};
        if (!parse_script_line(line.substr(first), entry))
        {
            INPUT_LOG("script: line %u is invalid", static_cast<unsigned int>(lineNumber));
            return false;
        }
        if (!entries.empty() && entry.poll < lastPoll)
        {
            INPUT_LOG("script: line %u goes back in time", static_cast<unsigned int>(lineNumber));
            return false;
        }
        if (entries.size() >= kMaxScriptEntries)
        {
            INPUT_LOG("script: more than %u entries", static_cast<unsigned int>(kMaxScriptEntries));
            return false;
        }

        lastPoll = entry.poll;
        entries.push_back(entry);
    }
    return true;
}

// Returns the buttons the script holds at the current poll. Called with the state lock held.
uint32_t script_buttons_locked(uint32_t poll)
{
    while (l_state.scriptCursor < l_state.script.size() && l_state.script[l_state.scriptCursor].poll <= poll)
    {
        l_state.scriptButtons = l_state.script[l_state.scriptCursor].buttons;
        ++l_state.scriptCursor;
    }
    return l_state.scriptButtons;
}

void reset_runtime_locked(void)
{
    l_state.pollIndex = 0;
    l_state.lastLoggedButtons = 0;
    l_state.scriptCursor = 0;
    l_state.scriptButtons = 0;
    for (int p = 0; p < kPlayerCount; ++p)
    {
        l_state.pads[p] = PadState{};
        set_rumble_locked(p, false);
    }
}

}  // namespace

//
// Public API for the UI
//

PadState GetPadState(int player)
{
    PadState state;
    if (!is_valid_player(player))
    {
        return state;
    }
    Lock lock;
    return l_state.pads[player];
}

PlayerMapping GetMapping(int player)
{
    PlayerMapping mapping;
    if (!is_valid_player(player))
    {
        return mapping;
    }
    Lock lock;
    return l_state.mappings[player];
}

PlayerMapping DefaultMapping(int player)
{
    return make_default_mapping(is_valid_player(player) ? player : 0);
}

bool SetMapping(int player, const PlayerMapping& mapping)
{
    if (!is_valid_player(player))
    {
        INPUT_LOG("SetMapping: invalid player %d", player);
        return false;
    }
    if (!is_valid_source(mapping.source))
    {
        INPUT_LOG("SetMapping: invalid source for player %d", player);
        return false;
    }
    if (!(mapping.deadzone >= 0.0f && mapping.deadzone < 1.0f))
    {
        INPUT_LOG("SetMapping: deadzone out of range for player %d", player);
        return false;
    }

    Lock lock;
    l_state.mappings[player] = mapping;
    return true;
}

bool LoadScript(const std::string& path)
{
    std::vector<ScriptEntry> entries;
    if (!read_script(path, entries))
    {
        return false;
    }

    Lock lock;
    l_state.script = entries;
    l_state.scriptActive = true;
    l_state.scriptCursor = 0;
    l_state.scriptButtons = 0;
    l_state.pollIndex = 0;
    INPUT_LOG("script: loaded %u entries from %s", static_cast<unsigned int>(entries.size()), path.c_str());
    return true;
}

void ClearScript()
{
    Lock lock;
    l_state.script.clear();
    l_state.scriptActive = false;
    l_state.scriptCursor = 0;
    l_state.scriptButtons = 0;
}

bool IsScriptActive()
{
    Lock lock;
    return l_state.scriptActive;
}

//
// Plugin functions
//

namespace
{

m64p_error input_PluginStartup(m64p_dynlib_handle core, void* context, void (*debugCallback)(void*, int, const char*))
{
    (void)core;
    (void)context;
    (void)debugCallback;
    KPADInit();
    INPUT_LOG("plugin started");
    return M64ERR_SUCCESS;
}

m64p_error input_PluginShutdown(void)
{
    Lock lock;
    for (int p = 0; p < kPlayerCount; ++p)
    {
        set_rumble_locked(p, false);
    }
    return M64ERR_SUCCESS;
}

m64p_error input_PluginGetVersion(m64p_plugin_type* type, int* version, int* apiVersion, const char** name, int* caps)
{
    if (type != nullptr) *type = M64PLUGIN_INPUT;
    if (version != nullptr) *version = 0x020100;
    if (apiVersion != nullptr) *apiVersion = 0x020100;
    if (name != nullptr) *name = "RMG Wii U input";
    if (caps != nullptr) *caps = 0;
    return M64ERR_SUCCESS;
}

void input_InitiateControllers(CONTROL_INFO info)
{
    Lock lock;
    l_state.controls = info.Controls;
    if (l_state.controls == nullptr)
    {
        INPUT_LOG("InitiateControllers: no controller array");
        return;
    }
    for (int p = 0; p < kPlayerCount; ++p)
    {
        // raw data, so the core forwards pak transfers (the rumble pak) to ControllerCommand
        l_state.controls[p].Present = 1;
        l_state.controls[p].RawData = 1;
        l_state.controls[p].Plugin = PLUGIN_RAW;
        l_state.controls[p].Type = CONT_TYPE_STANDARD;
    }
}

void input_GetKeys(int control, BUTTONS* keys)
{
    if (keys == nullptr)
    {
        return;
    }
    keys->Value = 0;
    if (!is_valid_player(control))
    {
        return;
    }

    Lock lock;
    if (control == 0)
    {
        ++l_state.pollIndex;
        if (l_state.pollIndex == 1 || l_state.pollIndex % 100 == 0)
        {
            INPUT_LOG("GetKeys poll %u for player 1", static_cast<unsigned int>(l_state.pollIndex));
        }
        if (l_state.pollIndex > kScriptPollMax)
        {
            l_state.pollIndex = kScriptPollMax;
        }
    }

    const PlayerMapping& mapping = l_state.mappings[control];
    PadState& pad = l_state.pads[control];
    pad = read_source(mapping.source);

    uint32_t held = pad.buttons;
    if (control == 0 && l_state.scriptActive)
    {
        // the script replaces the hardware of player 1, buttons and stick
        held = script_buttons_locked(l_state.pollIndex);
        pad.buttons = held;
        pad.stickX = 0.0f;
        pad.stickY = 0.0f;
    }

    if (control == 0 && held != l_state.lastLoggedButtons)
    {
        l_state.lastLoggedButtons = held;
        INPUT_LOG("poll %u p1 buttons=0x%08x source=%d script=%d", static_cast<unsigned int>(l_state.pollIndex),
                  static_cast<unsigned int>(held), static_cast<int>(mapping.source), l_state.scriptActive ? 1 : 0);
    }

    auto pressed = [&](N64Button button) {
        return (mapping.buttons[static_cast<size_t>(button)] & held) != 0;
    };

    keys->A_BUTTON = pressed(N64Button::A);
    keys->B_BUTTON = pressed(N64Button::B);
    keys->Z_TRIG = pressed(N64Button::Z);
    keys->START_BUTTON = pressed(N64Button::Start);
    keys->L_TRIG = pressed(N64Button::L);
    keys->R_TRIG = pressed(N64Button::R);
    keys->U_DPAD = pressed(N64Button::DUp);
    keys->D_DPAD = pressed(N64Button::DDown);
    keys->L_DPAD = pressed(N64Button::DLeft);
    keys->R_DPAD = pressed(N64Button::DRight);
    keys->U_CBUTTON = pressed(N64Button::CUp);
    keys->D_CBUTTON = pressed(N64Button::CDown);
    keys->L_CBUTTON = pressed(N64Button::CLeft);
    keys->R_CBUTTON = pressed(N64Button::CRight);

    // analog stick: deadzone, then the octagonal gate, the same steps as RMG-Input
    double inputX = pad.stickX;
    double inputY = pad.stickY;
    inputX = apply_deadzone(inputX, mapping.deadzone);
    inputY = apply_deadzone(inputY, mapping.deadzone);
    inputX = std::clamp(inputX, -1.0, 1.0);
    inputY = std::clamp(inputY, -1.0, 1.0);

    int octagonX = 0;
    int octagonY = 0;
    simulate_octagon(mapping.deadzone, inputX, inputY, octagonX, octagonY);
    keys->X_AXIS = static_cast<signed char>(octagonX);
    keys->Y_AXIS = static_cast<signed char>(octagonY);
}

void input_ControllerCommand(int control, unsigned char* command)
{
    if (command == nullptr || !is_valid_player(control))
    {
        return;
    }

    Lock lock;
    if (l_state.controls == nullptr || l_state.controls[control].Plugin != PLUGIN_RAW)
    {
        return;
    }

    unsigned char* data = &command[5];
    const unsigned int address = (static_cast<unsigned int>(command[3]) << 8) + (command[4] & 0xE0u);

    switch (command[2])
    {
        case RD_READPAK:
            // identifies a rumble pak (0x80 in the detection window), any other pak reads as empty
            if (address >= PAK_RUMBLE_DETECT_START && address < PAK_RUMBLE_DETECT_END)
            {
                std::memset(data, 0x80, 32);
            }
            else
            {
                std::memset(data, 0x00, 32);
            }
            data[32] = data_crc(data, 32);
            break;
        case RD_WRITEPAK:
            if (address == PAK_IO_RUMBLE)
            {
                set_rumble_locked(control, *data != 0);
                data[32] = data_crc(data, 32);
            }
            break;
        default:
            break;
    }
}

void input_ReadController(int control, unsigned char* command)
{
    (void)control;
    (void)command;
}

int input_RomOpen(void)
{
    Lock lock;
    reset_runtime_locked();
    INPUT_LOG("ROM opened");
    return 1;
}

void input_RomClosed(void)
{
    Lock lock;
    reset_runtime_locked();
    INPUT_LOG("ROM closed");
}

void input_SDL_KeyDown(int keymod, int keysym)
{
    (void)keymod;
    (void)keysym;
}

void input_SDL_KeyUp(int keymod, int keysym)
{
    (void)keymod;
    (void)keysym;
}

}  // namespace
}  // namespace wiiu_input

#define WIIU_INPUT_ENTRY(name) {#name, reinterpret_cast<wiiu_function>(&wiiu_input::input_##name)}

extern "C" const wiiu_symbol wiiu_rmg_input_table[] = {
    WIIU_INPUT_ENTRY(PluginStartup),
    WIIU_INPUT_ENTRY(PluginShutdown),
    WIIU_INPUT_ENTRY(PluginGetVersion),
    WIIU_INPUT_ENTRY(InitiateControllers),
    WIIU_INPUT_ENTRY(GetKeys),
    WIIU_INPUT_ENTRY(ControllerCommand),
    WIIU_INPUT_ENTRY(ReadController),
    WIIU_INPUT_ENTRY(RomOpen),
    WIIU_INPUT_ENTRY(RomClosed),
    WIIU_INPUT_ENTRY(SDL_KeyDown),
    WIIU_INPUT_ENTRY(SDL_KeyUp),
    {nullptr, nullptr},
};
