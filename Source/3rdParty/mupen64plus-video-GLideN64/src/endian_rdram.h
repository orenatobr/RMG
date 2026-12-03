/* Host byte order adaptation for RDRAM, DMEM and TMEM views.
 *
 * Logical N64 data is big endian. The mupen64plus core stores RDRAM as 32 bit words holding the N64 numeric
 * value, so on a little endian host a byte at N64 address a lives at host offset a ^ 3, a 16 bit element at
 * element index e lives at host element e ^ 1, and a 16 bit access at byte address a must use a ^ 2. On a big
 * endian host (M64P_BIG_ENDIAN, Wii U) the RDRAM bytes are already in N64 order, so every XOR below is 0.
 *
 * Little endian builds: the XOR values are the original literals (3, 2, 1), so the code is token for token the
 * original. Only M64P_BIG_ENDIAN changes anything.
 *
 * TMEM invariant (gDP TMEM, a 4 KB byte array on both hosts):
 *   1. The TMEM byte image is the N64 byte image on both hosts. Byte copies (UnswapCopyWrap) and 4 byte word
 *      moves (DWordInterleaveWrap) are host independent. Odd line XORs (xorval 1 or 3, "x ^ (i << 1)") are N64
 *      hardware word swaps on that image, so they stay literal: a typed element index addresses the same bytes
 *      on both hosts.
 *   2. A typed 16 bit TMEM read returns the little endian interpretation of the two bytes (what an LE host loads).
 *      le16_to_host() does that: identity on LE, byte swap on BE. Typed TMEM stores use the same function.
 *   3. Pixel values in texel buffers are memory order bytes (R at byte 0). Converters build them with
 *      le32_to_host() over the LE packed value (a << 24 | b << 16 | g << 8 | r), so GL_UNSIGNED_BYTE uploads
 *      see the same bytes on both hosts. Numeric 4444 and 5551 values stay numeric.
 *   4. A 32 bit RDRAM word read is the N64 numeric value on both hosts (the core guarantees it), so it needs no
 *      conversion. Only byte and 16 bit addressing uses the XORs above.
 */
#ifndef ENDIAN_RDRAM_H
#define ENDIAN_RDRAM_H

#include <stdint.h>
#include <string.h>

#if defined(M64P_BIG_ENDIAN)
#define RDRAM_BYTE_XOR 0    /* xor for a byte address into RDRAM and DMEM bytes */
#define RDRAM_HALF_XOR 0    /* xor for a byte address used as the start of a 16 bit access */
#define RDRAM_ELEM16_XOR 0  /* xor for a 16 bit element index into RDRAM and DMEM */
#define RDRAM_IS_BIG_ENDIAN 1
#else
#define RDRAM_BYTE_XOR 3
#define RDRAM_HALF_XOR 2
#define RDRAM_ELEM16_XOR 1
#define RDRAM_IS_BIG_ENDIAN 0
#endif

/* Converts a 16 bit value between host order and little endian order (the same operation both ways). */
static inline uint16_t le16_to_host(uint16_t v)
{
#if RDRAM_IS_BIG_ENDIAN
	return (uint16_t)((v << 8) | (v >> 8));
#else
	return v;
#endif
}

/* Converts a 32 bit value between host order and little endian order (the same operation both ways).
 * A pixel packed as a << 24 | b << 16 | g << 8 | r becomes the bytes r, g, b, a in host memory. */
static inline uint32_t le32_to_host(uint32_t v)
{
#if RDRAM_IS_BIG_ENDIAN
	return ((v & 0x000000FFu) << 24) | ((v & 0x0000FF00u) << 8) | ((v & 0x00FF0000u) >> 8) | (v >> 24);
#else
	return v;
#endif
}

/* Reads a 64 bit value from 8 bytes of host memory. On a little endian host the two words are swapped so that
 * the result is the N64 numeric value. Byte addresses still need the XOR macros above. */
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
