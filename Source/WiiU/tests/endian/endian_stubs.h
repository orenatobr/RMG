/* Minimal state for the extracted gDP loaders and texture decoders (the rest of GLideN64 is not linked). */
#ifndef ENDIAN_STUBS_H
#define ENDIAN_STUBS_H

#include <algorithm>
#include <cstring>
#include <cmath>
#include "Types.h"
#include "endian_rdram.h"
#include "convert.h"

#define CHANGED_TILE 1
#define CHANGED_TMEM 2
#define DEBUG_NORMAL 1
#define DEBUG_ERROR 2
#define LOADTYPE_TILE 0
#define LOADTYPE_BLOCK 1
#define G_IM_FMT_YUV 3
#define G_IM_SIZ_8b 1
#define G_IM_SIZ_16b 2
#define G_IM_SIZ_32b 3
#define G_CYC_2CYCLE 1
#define _SHIFTR(v, s, w) (((u32)(v) >> (s)) & ((1u << (w)) - 1u))
#define _FIXED2FLOAT(x, f) (static_cast<f32>(static_cast<s32>(x)) / static_cast<f32>(1 << (f)))
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))

#ifdef ENDIAN_MUTANT_FLIP_LE16
/* Deliberate bug for the negative check: the 16 bit TMEM conversion is inverted. On little endian it byte
 * swaps, on big endian it is the identity. Either way the output must FAIL against the golden vectors. */
static inline u16 endian_mutant_le16(u16 v)
{
#if RDRAM_IS_BIG_ENDIAN
	return v;
#else
	return static_cast<u16>((v << 8) | (v >> 8));
#endif
}
#define le16_to_host(v) endian_mutant_le16(v)
#endif

#ifdef ENDIAN_CUR_BUILD
#include "endian_tmem.h"
#endif

#ifdef ENDIAN_CUR_BUILD
#include "endian_tmem.h"
#endif

struct GDPTile {
	u32 format, size, line, tmem, palette, cmt, cms, maskt, masks, shiftt, shifts;
	u32 uls, ult, lrs, lrt, imageAddress, loadType, loadWidth, loadHeight;
	f32 fuls, fult, flrs, flrt;
	u32 frameBufferAddress;
};
struct gDPLoadTileInfo {
	u32 texAddress;
	u16 uls, ult, lrs, lrt, width, height;
	u32 dxt;
	u8 size;
	u32 loadType, texWidth, bytes, imageAddress, texCount, pad;
};
struct GDPImage { u32 format, size, width, address, bpl; };
struct GDPState {
	GDPTile tiles[8];
	GDPTile *loadTile;
	u32 loadTileIdx;
	gDPLoadTileInfo loadInfo[512];
	GDPImage textureImage;
	u64 paletteCRC16[16];
	u64 paletteCRC256;
	u32 TexFilterPalette[256];
	bool changed;
	struct { u32 cycleType; } otherMode;
	struct { u32 lry; } scissor;
};
GDPState gDP;
struct DMAOffsets { u32 tex_offset, tex_shift, tex_count; };
struct GSPState {
	DMAOffsets DMAOffsets;
	struct { f32 vscale[4]; f32 vtrans[4]; f32 x, y, width, height, nearz, farz; } viewport;
	u32 changed;
};
GSPState gSP;
#define G_F3DEX3_NEW_MAXZ 0x3FFF
#define CHANGED_VIEWPORT 0x40U
u32 RSP_SegmentToPhysical(u32 a) { return a; }
struct TFHStub { bool isInited() const { return false; } } TFH;
u8 *RDRAM;
u32 RDRAMSize = 0x800000;
u64 TMEM[512];
void DebugMsg(int, const char *, ...) {}
template <class... A> bool CheckForFrameBufferTexture(A...) { return false; }
u64 CRC_CalculatePalette(u64, const void *p, u32 n)
{
	u64 h = 1469598103934665603ULL;
	for (u32 i = 0; i < n; i++)
		h = (h ^ static_cast<const u8 *>(p)[i]) * 1099511628211ULL;
	return h;
}
u64 CRC_Calculate(u64, const void *p, u32 n) { return CRC_CalculatePalette(0, p, n); }

#endif /* ENDIAN_STUBS_H */
