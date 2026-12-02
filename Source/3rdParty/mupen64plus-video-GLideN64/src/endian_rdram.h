/* Host byte order adaptation for RDRAM (and TMEM) views.
 *
 * The mupen64plus core stores RDRAM with host endianness, so GLideN64 was written for a little endian host:
 * byte addresses are XORed with 3, 16 bit addresses with 2, 16 bit element indices with 1, and 32 bit typed
 * reads return byte swapped N64 words. On a big endian host (M64P_BIG_ENDIAN, Wii U) RDRAM is in true N64
 * order, so the XORs become identity and 32 bit typed reads must be byte swapped to keep the same values.
 *
 * Little endian builds: every macro below expands to exactly the original expression (byte-for-byte same
 * behavior). Only M64P_BIG_ENDIAN changes anything.
 */
#ifndef ENDIAN_RDRAM_H
#define ENDIAN_RDRAM_H

#include <stdint.h>
#include <string.h>

#if defined(M64P_BIG_ENDIAN)
#define RDRAM_BYTE_XOR 0u   /* xor for a byte address into RDRAM bytes */
#define RDRAM_HALF_XOR 0u   /* xor for a byte address used as a 16 bit access start */
#define RDRAM_ELEM16_XOR 0u /* xor for a 16 bit element index into RDRAM */
#define RDRAM_IS_BIG_ENDIAN 1
#else
#define RDRAM_BYTE_XOR 3u
#define RDRAM_HALF_XOR 2u
#define RDRAM_ELEM16_XOR 1u
#define RDRAM_IS_BIG_ENDIAN 0
#endif

/* The core stores each RDRAM word as its N64 numeric value, so a native 32 bit typed read (u32 at a word
 * aligned address) is the same on both hosts and needs no conversion. Only byte and 16 bit addressing
 * differ (see the macros above). A 64 bit typed read on a little endian host returns the two words swapped. */
static inline uint64_t rdram_load64(const void *p)
{
    uint64_t v;
    memcpy(&v, p, sizeof(v));
#if !RDRAM_IS_BIG_ENDIAN
    v = (v << 32) | (v >> 32);
#endif
    return v;
}

#endif /* ENDIAN_RDRAM_H */
