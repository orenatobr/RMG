// Current (working tree) helpers under test. Each wrapper calls the exact helper the plugin calls.
static inline u32 decodeTile32bPixel(const u16 *tmem16, u32 taddr)
{
	return tmem_decode_32b_texel(tmem16, taddr);
}

static inline u16 paletteEntry(const u16 *src, u32 i)
{
	return swapword(le16_to_host(src[i * 4]));
}

static inline void copyDepthRow(u16 *dst, u32 ulx, const u16 *src, u32 width)
{
	tmem_copy_row_to_rdram16(dst, ulx, src, width);
}

// Overlay readers on RDRAM bytes, using the real GBI.h declarations (big endian order on BE).
#include "GBI.h"
GBIInfo GBI;  // same default state as the plugin before a microcode is selected
static inline void readVertexFields(const u8 *p, u16 *out)
{
	const Vertex *v = reinterpret_cast<const Vertex *>(p);
	out[0] = static_cast<u16>(v->x); out[1] = static_cast<u16>(v->y); out[2] = static_cast<u16>(v->z);
	out[3] = v->flag; out[4] = static_cast<u16>(v->s); out[5] = static_cast<u16>(v->t);
	out[6] = v->color.r; out[7] = v->color.g; out[8] = v->color.b; out[9] = v->color.a;
	out[10] = static_cast<u8>(v->normal.x); out[11] = static_cast<u8>(v->normal.y);
	out[12] = static_cast<u8>(v->normal.z); out[13] = static_cast<u8>(v->normal.a);
}
static inline void readLightFields(const u8 *p, u8 *out)
{
	const Light *l = reinterpret_cast<const Light *>(p);
	out[0] = l->r; out[1] = l->g; out[2] = l->b; out[3] = l->type;
	out[4] = l->r2; out[5] = l->g2; out[6] = l->b2; out[7] = l->pad1;
	out[8] = static_cast<u8>(l->x); out[9] = static_cast<u8>(l->y); out[10] = static_cast<u8>(l->z);
	out[11] = static_cast<u8>(l->pad2);
}
static inline void readSwVertexFields(const u8 *p, u16 *out)
{
	const SWVertex *v = reinterpret_cast<const SWVertex *>(p);
	out[0] = static_cast<u16>(v->x); out[1] = static_cast<u16>(v->y); out[2] = static_cast<u16>(v->z);
	out[3] = v->flag;
}
static inline void readPdVertexFields(const u8 *p, u16 *out)
{
	const PDVertex *v = reinterpret_cast<const PDVertex *>(p);
	out[0] = static_cast<u16>(v->x); out[1] = static_cast<u16>(v->y); out[2] = static_cast<u16>(v->z);
	out[3] = v->ci; out[4] = static_cast<u16>(v->s); out[5] = static_cast<u16>(v->t);
}
static inline void readDkrTriangleFields(const u8 *p, u16 *out)
{
	const DKRTriangle *d = reinterpret_cast<const DKRTriangle *>(p);
	out[0] = d->flag; out[1] = d->v0; out[2] = d->v1; out[3] = d->v2;
	out[4] = static_cast<u16>(d->s0); out[5] = static_cast<u16>(d->t0);
	out[6] = static_cast<u16>(d->s1); out[7] = static_cast<u16>(d->t1);
	out[8] = static_cast<u16>(d->s2); out[9] = static_cast<u16>(d->t2);
}

static inline void copyHostBytes(u8 *rdram, u32 d, u32 s, u32 n)
{
	rdram_copy_host_bytes(rdram, d, s, n);
}
