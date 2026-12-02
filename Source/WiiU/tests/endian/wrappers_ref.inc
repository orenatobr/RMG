// Reference (LE original, git 717b43d0) expressions, copied from the original sources:
//   Textures.cpp 32 bit texel path: gr = swapword(tmem16[taddr]); ab = swapword(tmem16[taddr | 0x400]); (ab << 16) | gr
//   PaletteTexture.cpp:91:          palette[i] = swapword(src[i * 4]);
//   texturedRectDepthBufferCopy:    pDst[(ulx + x) ^ 1] = swapword(pSrc[x]);
static inline u32 decodeTile32bPixel(const u16 *tmem16, u32 taddr)
{
	const u16 gr = swapword(tmem16[taddr]);
	const u16 ab = swapword(tmem16[taddr | 0x400]);
	return (static_cast<u32>(ab) << 16) | gr;
}

static inline u16 paletteEntry(const u16 *src, u32 i)
{
	return swapword(src[i * 4]);
}

static inline void copyDepthRow(u16 *dst, u32 ulx, const u16 *src, u32 width)
{
	for (u32 x = 0; x < width; ++x)
		dst[(ulx + x) ^ 1] = swapword(src[x]);
}

#define F3DEX3 29
struct RefGBIStub {
	// Same answers as GBIInfo before a microcode is selected (isNegativeY true, no microcode type).
	bool isNegativeY() const { return true; }
	u32 getMicrocodeType() const { return 0; }
} GBI;

// Original little endian overlay declarations (git 717b43d0, GBI.h) and readers.
typedef struct
{
	s16 y;
	s16 x;
	u16 flag;
	s16 z;
	s16 t;
	s16 s;
	union {
		struct { u8 a; u8 b; u8 g; u8 r; } color;
		struct { s8 a; s8 z; s8 y; s8 x; } normal;
	};
} RefVertex;
typedef struct { s16 y, x; u16 ci; s16 z; s16 t, s; } RefPDVertex;
typedef struct { u8 v2, v1, v0, flag; s16 t0, s0; s16 t1, s1; s16 t2, s2; } RefDKRTriangle;
typedef struct { s16 y, x; u16 flag; s16 z; } RefSWVertex;
struct RefLight { u8 type, b, g, r; u8 pad1, b2, g2, r2; s8 pad2, z, y, x; };

static inline void readVertexFields(const u8 *p, u16 *out)
{
	const RefVertex *v = reinterpret_cast<const RefVertex *>(p);
	out[0] = static_cast<u16>(v->x); out[1] = static_cast<u16>(v->y); out[2] = static_cast<u16>(v->z);
	out[3] = v->flag; out[4] = static_cast<u16>(v->s); out[5] = static_cast<u16>(v->t);
	out[6] = v->color.r; out[7] = v->color.g; out[8] = v->color.b; out[9] = v->color.a;
	out[10] = static_cast<u8>(v->normal.x); out[11] = static_cast<u8>(v->normal.y);
	out[12] = static_cast<u8>(v->normal.z); out[13] = static_cast<u8>(v->normal.a);
}
static inline void readLightFields(const u8 *p, u8 *out)
{
	const RefLight *l = reinterpret_cast<const RefLight *>(p);
	out[0] = l->r; out[1] = l->g; out[2] = l->b; out[3] = l->type;
	out[4] = l->r2; out[5] = l->g2; out[6] = l->b2; out[7] = l->pad1;
	out[8] = static_cast<u8>(l->x); out[9] = static_cast<u8>(l->y); out[10] = static_cast<u8>(l->z);
	out[11] = static_cast<u8>(l->pad2);
}
static inline void readSwVertexFields(const u8 *p, u16 *out)
{
	const RefSWVertex *v = reinterpret_cast<const RefSWVertex *>(p);
	out[0] = static_cast<u16>(v->x); out[1] = static_cast<u16>(v->y); out[2] = static_cast<u16>(v->z);
	out[3] = v->flag;
}
static inline void readPdVertexFields(const u8 *p, u16 *out)
{
	const RefPDVertex *v = reinterpret_cast<const RefPDVertex *>(p);
	out[0] = static_cast<u16>(v->x); out[1] = static_cast<u16>(v->y); out[2] = static_cast<u16>(v->z);
	out[3] = v->ci; out[4] = static_cast<u16>(v->s); out[5] = static_cast<u16>(v->t);
}
static inline void readDkrTriangleFields(const u8 *p, u16 *out)
{
	const RefDKRTriangle *d = reinterpret_cast<const RefDKRTriangle *>(p);
	out[0] = d->flag; out[1] = d->v0; out[2] = d->v1; out[3] = d->v2;
	out[4] = static_cast<u16>(d->s0); out[5] = static_cast<u16>(d->t0);
	out[6] = static_cast<u16>(d->s1); out[7] = static_cast<u16>(d->t1);
	out[8] = static_cast<u16>(d->s2); out[9] = static_cast<u16>(d->t2);
}

// Original code (texturedRectBGCopy): memcpy over host indices.
static inline void copyHostBytes(u8 *rdram, u32 d, u32 s, u32 n)
{
	memcpy(rdram + d, rdram + s, n);
}
