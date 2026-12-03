// RMG Wii U: the N64 pad in the byte order of the joybus "read buttons" response.
#ifndef WIIU_INPUT_N64_PAD_HPP
#define WIIU_INPUT_N64_PAD_HPP

#include <cstdint>

namespace wiiu_input
{

// Writes the four response bytes of a controller read. held has bit i set when the button with index i of
// wiiu_input::N64Button is pressed. The core copies BUTTONS.Value to the game byte by byte, and the bit fields of
// that union are declared for a little endian host, so on the big endian Wii U they must not be used.
inline void PackN64Pad(uint32_t held, int x, int y, unsigned char out[4])
{
    // per N64Button index: A B Z Start L R DUp DDown DLeft DRight CUp CDown CLeft CRight
    static const uint16_t kBits[14] = {0x8000, 0x4000, 0x2000, 0x1000, 0x0020, 0x0010, 0x0800,
                                       0x0400, 0x0200, 0x0100, 0x0008, 0x0004, 0x0002, 0x0001};
    uint16_t word = 0;
    for (int i = 0; i < 14; ++i)
    {
        if (held & (1u << i))
        {
            word |= kBits[i];
        }
    }
    out[0] = static_cast<unsigned char>(word >> 8);
    out[1] = static_cast<unsigned char>(word & 0xFF);
    out[2] = static_cast<unsigned char>(static_cast<int8_t>(x));
    out[3] = static_cast<unsigned char>(static_cast<int8_t>(y));
}

}  // namespace wiiu_input

#endif  // WIIU_INPUT_N64_PAD_HPP
