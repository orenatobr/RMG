/* TMEM typed access helpers for big endian hosts (see the TMEM invariant in endian_rdram.h).
 *
 * The TMEM byte image is identical on both hosts. A typed 16 bit TMEM element is converted with le16_to_host(),
 * which is the identity on little endian and a byte swap on big endian, so every expression below is the
 * original little endian expression on LE, and BE stores the same bytes.
 */
#ifndef ENDIAN_TMEM_H
#define ENDIAN_TMEM_H

#include "Types.h"
#include "convert.h"
#include "endian_rdram.h"

/* 32 bit texel load (gDPLoadTile32b, gDPLoadBlock32): stores the halfword v (the numeric N64 value) so that the
 * TMEM bytes are the original little endian image on LE and the same bytes on BE. */
inline void tmem_store_halfword(u16 *tmem16, u32 index, u16 v)
{
	tmem16[index] = le16_to_host(v);
}

/* TLUT load (gDPLoadTLUT): stores the palette entry ((v) byte swapped on LE, as the original code did). */
inline void tmem_store_palette_halfword(u16 *tmem16, u32 index, u16 v)
{
	tmem16[index] = le16_to_host(swapword(v));
}

/* Reads a typed TMEM element as the 16 bit N64 value that the original little endian code computed with
 * swapword(raw) on LE (the 32 bit texel path uses this form). */
inline u16 tmem_load_swapped_halfword(const u16 *tmem16, u32 index)
{
	return swapword(le16_to_host(tmem16[index]));
}

/* Copies width TMEM halfwords (N64 values, see tmem_load_swapped_halfword) into RDRAM halfwords with the element XOR.
 * Used by texturedRectDepthBufferCopy. */
inline void tmem_copy_row_to_rdram16(u16 *rdramDst, u32 ulx, const u16 *tmemSrc, u32 width)
{
	for (u32 x = 0; x < width; ++x)
		rdramDst[(ulx + x) ^ RDRAM_ELEM16_XOR] = tmem_load_swapped_halfword(tmemSrc, x);
}

/* Copies n bytes the way a little endian memcpy(RDRAM + dstIdx, RDRAM + srcIdx, n) does. On little endian host index x
 * holds N64 logical byte x ^ 3, so the copy moves logical bytes (srcIdx + i) ^ 3 to (dstIdx + i) ^ 3. The helper
 * addresses the same logical bytes on big endian (the host index equals the logical index there), so the N64 result is
 * the same on both hosts. A plain memcpy over host indices is NOT equivalent on big endian when dstIdx and srcIdx differ
 * modulo 4 (checked by the endian_host check, case rdram_host_copy). On little endian ((x ^ 3) ^ 3) is x, so the
 * helper is exactly memcpy. */
inline void rdram_copy_host_bytes(u8 *rdram, u32 dstIdx, u32 srcIdx, u32 n)
{
	for (u32 i = 0; i < n; i++)
		rdram[((dstIdx + i) ^ 3) ^ RDRAM_BYTE_XOR] = rdram[((srcIdx + i) ^ 3) ^ RDRAM_BYTE_XOR]; // endian: keep, LE host offset mapping
}

/* Packs the two 32 bit texel halves (hi at taddr, lo at taddr | 0x400) into one pixel in host memory order. */
inline u32 tmem_decode_32b_texel(const u16 *tmem16, u32 taddr)
{
	const u16 gr = tmem_load_swapped_halfword(tmem16, taddr);
	const u16 ab = tmem_load_swapped_halfword(tmem16, taddr | 0x400);
	return le32_to_host((static_cast<u32>(ab) << 16) | gr);
}

#endif /* ENDIAN_TMEM_H */
