/* Test cases shared by the golden generator (reference build) and the test build (current build).
 * Expects: endian_stubs.h, endian_sink.h, loaders.inc, textures.inc, decoders.inc, converters.inc and
 * wrappers.inc are included before this file. */

alignas(8) static u8 g_rdram[0x10000];
static u8 g_logical[0x10000];
static u32 g_rng = 1;

static u32 nextRand()
{
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 17;
	g_rng ^= g_rng << 5;
	return g_rng;
}

static void seedRand(u32 seed)
{
	g_rng = seed * 2654435761u + 0x9E3779B9u;
	if (g_rng == 0)
		g_rng = 1;
}

static void fillLogical()
{
	for (u32 a = 0; a < sizeof(g_logical); a++)
		g_logical[a] = static_cast<u8>(nextRand());
}

// Core RDRAM convention: the N64 byte at logical address a lives at host offset a ^ RDRAM_BYTE_XOR.
static void fillRdramFromLogical()
{
	for (u32 a = 0; a < sizeof(g_logical); a++)
		g_rdram[a ^ RDRAM_BYTE_XOR] = g_logical[a];
}

static void fillTmemFromLogical()
{
	// TMEM is an N64 byte image on both hosts, so the logical bytes are copied as they are.
	memcpy(TMEM, g_logical, sizeof(TMEM));
}

// Stores one decoded texel the way the plugin stores it: 16 bit formats (RGBA4444, RGBA5551) are numeric u16
// values uploaded with host native types, so they are compared as numbers; 8888 texels are memory order pixels.
// The output format is the decoder name suffix: GetRGBA5551_RGBA8888 outputs 8888, GetRGBA5551_RGBA5551 outputs 5551.
static bool endsWith(const char *text, const char *suffix)
{
	const size_t n = strlen(text), m = strlen(suffix);
	return n >= m && strcmp(text + n - m, suffix) == 0;
}

// 16 bit formats (RGBA4444, RGBA5551) are numeric u16 values uploaded with host native types, so they are compared as
// numbers. 8888 outputs are memory order pixels, compared as bytes.
static void emitTexel(EndianSink &s, const char *caseName, u32 texel)
{
	const bool sixteenBit = endsWith(caseName, "4444") || endsWith(caseName, "5551") ||
		endsWith(caseName, "4444_BG") || endsWith(caseName, "5551_BG");
	if (sixteenBit)
		s.be16(static_cast<u16>(texel));
	else
		s.bytes(&texel, sizeof(texel));
}

#define DECODER_OFFSET(name)                                                              \
	{                                                                                     \
		const char *caseName = #name;                                                     \
		for (u32 seed = 1; seed <= 3; seed++) {                                           \
			seedRand(seed);                                                               \
			fillLogical();                                                                \
			fillTmemFromLogical();                                                        \
			s.begin(caseName);                                                            \
			for (u32 k = 0; k < 16; k++) {                                                \
				const u16 offset = static_cast<u16>(nextRand() % 512);                    \
				const u16 x = static_cast<u16>(nextRand() % 256);                         \
				const u16 i = static_cast<u16>(nextRand() % 4);                           \
				const u8 palette = static_cast<u8>(nextRand() % 16);                      \
				const u32 texel = name(offset, x, i, palette);                            \
				emitTexel(s, caseName, texel);                                             \
			}                                                                             \
		}                                                                                 \
	}

#define DECODER_BG(name)                                                                  \
	{                                                                                     \
		const char *caseName = #name;                                                     \
		for (u32 seed = 1; seed <= 3; seed++) {                                           \
			seedRand(seed);                                                               \
			fillLogical();                                                                \
			fillTmemFromLogical();                                                        \
			s.begin(caseName);                                                            \
			for (u32 k = 0; k < 16; k++) {                                                \
				const u16 x = static_cast<u16>(nextRand() % 256);                         \
				const u16 i = static_cast<u16>(nextRand() % 4);                           \
				const u8 palette = static_cast<u8>(nextRand() % 16);                      \
				u64 *src = &TMEM[nextRand() % 256];                                       \
				const u32 texel = name(src, x, i, palette);                               \
				emitTexel(s, caseName, texel);                                             \
			}                                                                             \
		}                                                                                 \
	}

static void runRdramMacroCases(EndianSink &s)
{
	seedRand(11);
	fillLogical();
	fillRdramFromLogical();
	s.begin("rdram_macros_byte_half_elem16_word_dword");
	for (u32 a = 0; a < 512; a++) {
		const u8 expectByte = g_logical[a];
		const u8 gotByte = g_rdram[a ^ RDRAM_BYTE_XOR];
		s.be8(gotByte);
		s.check(gotByte == expectByte);
	}
	for (u32 a = 0; a < 512; a += 2) {
		const u16 expect = static_cast<u16>((g_logical[a] << 8) | g_logical[a + 1]);
		const u16 gotHalf = *reinterpret_cast<const u16 *>(&g_rdram[a ^ RDRAM_HALF_XOR]);
		const u16 gotElem = reinterpret_cast<const u16 *>(g_rdram)[(a >> 1) ^ RDRAM_ELEM16_XOR];
		s.be16(gotHalf);
		s.be16(gotElem);
		s.check(gotHalf == expect && gotElem == expect);
	}
	for (u32 a = 0; a < 512; a += 4) {
		const u32 expect = (static_cast<u32>(g_logical[a]) << 24) | (static_cast<u32>(g_logical[a + 1]) << 16) |
			(static_cast<u32>(g_logical[a + 2]) << 8) | g_logical[a + 3];
		const u32 gotWord = reinterpret_cast<const u32 *>(g_rdram)[a >> 2];
		s.be32(gotWord);
		s.check(gotWord == expect);
	}
	for (u32 a = 0; a < 512; a += 8) {
		u64 expect = 0;
		for (u32 j = 0; j < 8; j++)
			expect = (expect << 8) | g_logical[a + j];
		const u64 gotDword = rdram_load64(g_rdram + a);
		s.be64(gotDword);
		s.check(gotDword == expect);
	}
}

static void runUnswapCases(EndianSink &s)
{
	for (u32 seed = 1; seed <= 4; seed++) {
		seedRand(20 + seed);
		fillLogical();
		fillRdramFromLogical();
		const u32 srcIdx = nextRand() % 256;
		const u32 destIdx = nextRand() % 512;
		const u32 n = 1 + nextRand() % 300;
		memset(TMEM, 0, sizeof(TMEM));
		s.begin("unswap_copy_wrap");
		UnswapCopyWrap(g_rdram, srcIdx, reinterpret_cast<u8 *>(TMEM), destIdx, 0xFFF, n);
		const u8 *tmem = reinterpret_cast<const u8 *>(TMEM);
		for (u32 i = 0; i < n; i++)
			s.check(tmem[(destIdx + i) & 0xFFF] == g_logical[srcIdx + i]);
		s.bytes(tmem, 4096);
	}
	for (u32 seed = 1; seed <= 2; seed++) {
		seedRand(30 + seed);
		fillLogical();
		fillTmemFromLogical();
		s.begin("dword_interleave_wrap");
		DWordInterleaveWrap(reinterpret_cast<u32 *>(TMEM), nextRand() % 512, 0x3FF, 1 + nextRand() % 128);
		s.bytes(TMEM, sizeof(TMEM));
	}
}

static void runLoaderCases(EndianSink &s)
{
	const char *names[] = {"load_tile32b", "load_block32_dxt0", "load_block32_dxt", "load_block", "load_tile",
		"load_tlut"};
	for (u32 scenario = 0; scenario < 6; scenario++) {
		for (u32 seed = 1; seed <= 2; seed++) {
			seedRand(100 + scenario * 8 + seed);
			fillLogical();
			fillRdramFromLogical();
			memset(TMEM, 0xA5, sizeof(TMEM));
			memset(gDP.loadInfo, 0, sizeof(gDP.loadInfo));
			gDP.textureImage.address = 0x100 + (nextRand() % 0x800) * 8;
			gDP.textureImage.width = 16 + nextRand() % 48;
			gDP.textureImage.size = 2 + (scenario % 2);
			gDP.textureImage.bpl = gDP.textureImage.width << gDP.textureImage.size >> 1;
			gDP.tiles[1].tmem = 0x20 + nextRand() % 0x20;
			gDP.tiles[1].line = 1 + nextRand() % 8;
			gDP.tiles[1].size = gDP.textureImage.size;
			gDP.tiles[1].format = 0;
			gDP.tiles[1].uls = 0;
			gDP.tiles[1].ult = 0;
			gDP.tiles[1].lrs = 3 + nextRand() % 12;
			gDP.tiles[1].lrt = 3 + nextRand() % 12;
			gDP.tiles[2].tmem = 256 + 16 * (nextRand() % 8);
			gDP.tiles[2].uls = 0;
			gDP.tiles[2].ult = 0;
			gDP.tiles[2].lrs = 15;
			gDP.tiles[2].lrt = 0;
			gDP.tiles[2].size = 2;
			gDP.tiles[2].line = 0;
			gDP.tiles[2].format = 2;
			gDP.loadTile = &gDP.tiles[1];
			gDP.loadTileIdx = 1;
			gSP.DMAOffsets = {0, 0, 0};
			const u32 uls = 0, ult = 0, lrs = 3 + nextRand() % 12, lrt = 3 + nextRand() % 12;
			s.begin(names[scenario]);
			if (scenario == 0) {
				gDP.tiles[1].tmem = 0x30;
				gDPLoadTile32b(uls, ult, lrs, lrt);
			} else if (scenario == 1) {
				gDPLoadBlock32(uls, lrs, 0);
			} else if (scenario == 2) {
				gDPLoadBlock32(uls, lrs, 0x800);
			} else if (scenario == 3) {
				gDPLoadBlock(1, uls, ult, lrs, 0x400);
			} else if (scenario == 4) {
				gDPLoadTile(1, uls, ult, lrs, lrt);
			} else {
				gDPLoadTLUT(2, uls, ult, lrs, lrt);
			}
			s.bytes(TMEM, sizeof(TMEM));
		}
	}
}

static void runPaletteCases(EndianSink &s)
{
	seedRand(200);
	fillLogical();
	fillTmemFromLogical();
	s.begin("palette_entries");
	const u16 *base = reinterpret_cast<const u16 *>(&TMEM[256]);
	for (u32 i = 0; i < 256; i++)
		s.be16(paletteEntry(base, i));
}

static void runTile32PixelCases(EndianSink &s)
{
	seedRand(210);
	fillLogical();
	fillTmemFromLogical();
	s.begin("tile32b_texel_pixels");
	const u16 *tmem16 = reinterpret_cast<const u16 *>(TMEM);
	for (u32 taddr = 0; taddr < 0x400; taddr++) {
		const u32 pixel = decodeTile32bPixel(tmem16, taddr);
		s.bytes(&pixel, sizeof(pixel));
	}
}

static void runDepthCopyCases(EndianSink &s)
{
	for (u32 seed = 1; seed <= 3; seed++) {
		seedRand(220 + seed);
		fillLogical();
		fillTmemFromLogical();
		memset(g_rdram, 0, sizeof(g_rdram));
		const u32 ulx = nextRand() % 64;
		const u32 width = 1 + nextRand() % 64;
		const u32 srcOffset = nextRand() % 256;
		s.begin("depth_copy_row");
		copyDepthRow(reinterpret_cast<u16 *>(g_rdram), ulx, reinterpret_cast<const u16 *>(TMEM) + srcOffset, width);
		for (u32 x = 0; x < width; x++)
			s.be16(reinterpret_cast<const u16 *>(g_rdram)[(ulx + x) ^ RDRAM_ELEM16_XOR]);
	}
}

static void runConverterCases(EndianSink &s)
{
	seedRand(230);
	s.begin("rdram_to_colorbuffer_rgba16_abgr32");
	for (u32 k = 0; k < 2048; k++) {
		const u16 col = static_cast<u16>(nextRand());
		const bool full = (k & 1) != 0;
		const u32 pixel = RGBA16ToABGR32(col, full);
		s.bytes(&pixel, sizeof(pixel));
	}
	s.begin("rdram_to_colorbuffer_rgba32_abgr32");
	for (u32 k = 0; k < 2048; k++) {
		const u32 col = nextRand();
		const bool full = (k & 1) != 0;
		const u32 pixel = RGBA32ToABGR32(col, full);
		s.bytes(&pixel, sizeof(pixel));
	}
}

static void runViewportCases(EndianSink &s)
{
	for (u32 seed = 1; seed <= 4; seed++) {
		seedRand(300 + seed);
		fillLogical();
		fillRdramFromLogical();
		for (u32 k = 0; k < 16; k++) {
			const u32 address = (nextRand() % 0xF000) & ~3u;
			s.begin("viewport_fields");
			gSPViewport(address);
			for (u32 j = 0; j < 4; j++)
				s.be32(*reinterpret_cast<const u32 *>(&gSP.viewport.vscale[j]));
			for (u32 j = 0; j < 4; j++)
				s.be32(*reinterpret_cast<const u32 *>(&gSP.viewport.vtrans[j]));
			s.be32(*reinterpret_cast<const u32 *>(&gSP.viewport.nearz));
			s.be32(*reinterpret_cast<const u32 *>(&gSP.viewport.farz));
		}
	}
}

// Reads overlay structs from RDRAM (4 byte aligned addresses) and checks every field against the logical bytes.
static u16 logicalHalf(u32 a) { return static_cast<u16>((g_logical[a] << 8) | g_logical[a + 1]); }

static void runStructCases(EndianSink &s)
{
	seedRand(400);
	fillLogical();
	fillRdramFromLogical();
	for (u32 k = 0; k < 24; k++) {
		const u32 a = (nextRand() % 0xF000) & ~3u;
		u16 out[16];
		s.begin("overlay_vertex");
		readVertexFields(&g_rdram[a], out);
		for (u32 j = 0; j < 14; j++)
			s.be16(out[j]);
		s.check(out[0] == logicalHalf(a) && out[1] == logicalHalf(a + 2) && out[2] == logicalHalf(a + 4) &&
			out[3] == logicalHalf(a + 6) && out[4] == logicalHalf(a + 8) && out[5] == logicalHalf(a + 10) &&
			out[6] == g_logical[a + 12] && out[7] == g_logical[a + 13] && out[8] == g_logical[a + 14] &&
			out[9] == g_logical[a + 15]);
		s.begin("overlay_light");
		u8 light[12];
		readLightFields(&g_rdram[a], light);
		for (u32 j = 0; j < 12; j++)
			s.be8(light[j]);
		s.check(light[0] == g_logical[a] && light[1] == g_logical[a + 1] && light[2] == g_logical[a + 2] &&
			light[3] == g_logical[a + 3] && light[8] == g_logical[a + 8] && light[9] == g_logical[a + 9] &&
			light[10] == g_logical[a + 10]);
		s.begin("overlay_swvertex_pdvertex_dkr");
		u16 sw[4], pd[6], dkr[10];
		readSwVertexFields(&g_rdram[a], sw);
		readPdVertexFields(&g_rdram[a], pd);
		readDkrTriangleFields(&g_rdram[a], dkr);
		for (u32 j = 0; j < 4; j++) s.be16(sw[j]);
		for (u32 j = 0; j < 6; j++) s.be16(pd[j]);
		for (u32 j = 0; j < 10; j++) s.be16(dkr[j]);
		s.check(sw[0] == logicalHalf(a) && sw[1] == logicalHalf(a + 2) && sw[2] == logicalHalf(a + 4) &&
			sw[3] == logicalHalf(a + 6) && pd[3] == logicalHalf(a + 6) && pd[4] == logicalHalf(a + 8) &&
			dkr[0] == g_logical[a] && dkr[1] == g_logical[a + 1] && dkr[4] == logicalHalf(a + 4) &&
			dkr[5] == logicalHalf(a + 6));
	}
}

// Bitfield layout check. The truth is an explicit shift model of the little endian bit positions (independent of
// the compiler's bitfield allocation), so the same expected values hold on every host.
static void runBitfieldCases(EndianSink &s)
{
	for (u32 seed = 1; seed <= 16; seed++) {
		seedRand(500 + seed);
		u32 w[6];
		for (u32 j = 0; j < 6; j++)
			w[j] = nextRand();
		u32 got[ENDIAN_BITFIELD_COUNT];
		endianBitfieldFields(w, got);
		const u32 l = w[0], h = w[1], m1 = w[2], m0 = w[3], cmt = w[4], cms = w[5];
		const u32 truth[ENDIAN_BITFIELD_COUNT] = {
			l & 3, (l >> 2) & 1, (l >> 3) & 1, (l >> 4) & 1, (l >> 5) & 1, (l >> 6) & 1, (l >> 7) & 1, (l >> 8) & 3,
			(l >> 10) & 3, (l >> 12) & 1, (l >> 13) & 1, (l >> 14) & 1, (l >> 15) & 1, (l >> 16) & 3, (l >> 18) & 3,
			(l >> 20) & 3, (l >> 22) & 3, (l >> 24) & 3, (l >> 26) & 3, (l >> 28) & 3, (l >> 30) & 3,
			h & 0xF, (h >> 4) & 3, (h >> 6) & 3, (h >> 8) & 1, (h >> 9) & 1, (h >> 10) & 1, (h >> 11) & 1,
			(h >> 12) & 3, (h >> 14) & 3, (h >> 16) & 1, (h >> 17) & 3, (h >> 19) & 1, (h >> 20) & 3, (h >> 22) & 1,
			(h >> 23) & 1, (h >> 24) & 0xFF,
			m1 & 7, (m1 >> 3) & 7, (m1 >> 6) & 7, (m1 >> 9) & 7, (m1 >> 12) & 7, (m1 >> 15) & 7, (m1 >> 18) & 7,
			(m1 >> 21) & 7, (m1 >> 24) & 15, (m1 >> 28) & 15,
			m0 & 31, (m0 >> 5) & 15, (m0 >> 9) & 7, (m0 >> 12) & 7, (m0 >> 15) & 31, (m0 >> 20) & 15,
			cmt & 1, (cmt >> 1) & 1, cms & 1, (cms >> 1) & 1};
		s.begin("bitfield_layout");
		bool ok = true;
		for (u32 j = 0; j < ENDIAN_BITFIELD_COUNT; j++) {
			s.be32(got[j]);
			ok = ok && got[j] == truth[j];
		}
		s.check(ok);
	}
}

static void runHostCopyCases(EndianSink &s)
{
	// Source and destination offsets differ modulo 4 on purpose: the LE memcpy and the BE helper must agree on the
	// logical bytes, which a plain memcpy on big endian would not (see endian_tmem.h).
	for (u32 seed = 1; seed <= 8; seed++) {
		seedRand(600 + seed);
		fillLogical();
		fillRdramFromLogical();
		const u32 n = 1 + nextRand() % 24;
		const u32 d = 0x100 + nextRand() % 16;
		const u32 src = 0x200 + nextRand() % 16;
		copyHostBytes(g_rdram, d, src, n);
		s.begin("rdram_host_copy");
		for (u32 x = 0x100; x < 0x240; x++)
			s.be8(g_rdram[x ^ RDRAM_BYTE_XOR]);
	}
}

static void runEndianCases(EndianSink &s)
{
	RDRAM = g_rdram;
	runViewportCases(s);
	runStructCases(s);
	runBitfieldCases(s);
	runHostCopyCases(s);
	runRdramMacroCases(s);
	runUnswapCases(s);
	runLoaderCases(s);
	runPaletteCases(s);
	runTile32PixelCases(s);
	runDepthCopyCases(s);
	runConverterCases(s);
#include "decoders.inc"
}
