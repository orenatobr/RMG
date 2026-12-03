// Host test for the N64 pad packing (input/n64_pad.hpp). Build: clang++ -std=c++14 -I.. n64_pad_test.cpp
// The expected bytes are the joybus "read buttons" response: byte 0 = A B Z Start DUp DDown DLeft DRight (bit 7 first),
// byte 1 = 0 0 L R CUp CDown CLeft CRight, byte 2 = stick X, byte 3 = stick Y.
#include <cstdio>
#include <cstring>

#include "input/n64_pad.hpp"

int main()
{
    struct Case { int button; unsigned char byte0; unsigned char byte1; const char *name; };
    // button = index in wiiu_input::N64Button order
    const Case cases[] = {
        {0, 0x80, 0x00, "A"},     {1, 0x40, 0x00, "B"},      {2, 0x20, 0x00, "Z"},      {3, 0x10, 0x00, "Start"},
        {4, 0x00, 0x20, "L"},     {5, 0x00, 0x10, "R"},      {6, 0x08, 0x00, "DUp"},    {7, 0x04, 0x00, "DDown"},
        {8, 0x02, 0x00, "DLeft"}, {9, 0x01, 0x00, "DRight"}, {10, 0x00, 0x08, "CUp"},   {11, 0x00, 0x04, "CDown"},
        {12, 0x00, 0x02, "CLeft"},{13, 0x00, 0x01, "CRight"},
    };
    int failures = 0;
    for (const Case &c : cases) {
        unsigned char out[4] = {0xAA, 0xAA, 0xAA, 0xAA};
        wiiu_input::PackN64Pad(1u << c.button, 0, 0, out);
        const unsigned char expected[4] = {c.byte0, c.byte1, 0, 0};
        if (std::memcmp(out, expected, 4) != 0) {
            ++failures;
            std::printf("FAIL %s: %02x %02x %02x %02x\n", c.name, out[0], out[1], out[2], out[3]);
        }
    }
    unsigned char out[4];
    wiiu_input::PackN64Pad(0x3FFFu, -80, 79, out);
    const unsigned char all[4] = {0xFF, 0x3F, static_cast<unsigned char>(-80), 79};
    if (std::memcmp(out, all, 4) != 0) {
        ++failures;
        std::printf("FAIL all buttons and stick: %02x %02x %02x %02x\n", out[0], out[1], out[2], out[3]);
    }
    std::printf("%s (%d failures)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
