// Built against the gDP.h of each build. Reads every bitfield through its member name, in the order documented in
// endian_bits_api.h. Compiled with M64P_BIG_ENDIAN on big endian (and in the BE negative check on little endian).
#include "endian_bits_api.h"
#include "gDP.h"

void endianBitfieldFields(const uint32_t *w, uint32_t *out)
{
	gDPInfo::OtherMode om;
	om.l = w[0];
	om.h = w[1];
	uint32_t k = 0;
	out[k++] = om.alphaCompare;
	out[k++] = om.depthSource;
	out[k++] = om.AAEnable;
	out[k++] = om.depthCompare;
	out[k++] = om.depthUpdate;
	out[k++] = om.imageRead;
	out[k++] = om.colorOnCvg;
	out[k++] = om.cvgDest;
	out[k++] = om.depthMode;
	out[k++] = om.cvgXAlpha;
	out[k++] = om.alphaCvgSel;
	out[k++] = om.forceBlender;
	out[k++] = om.textureEdge;
	out[k++] = om.c2_m2b;
	out[k++] = om.c1_m2b;
	out[k++] = om.c2_m2a;
	out[k++] = om.c1_m2a;
	out[k++] = om.c2_m1b;
	out[k++] = om.c1_m1b;
	out[k++] = om.c2_m1a;
	out[k++] = om.c1_m1a;
	out[k++] = om.blendMask;
	out[k++] = om.alphaDither;
	out[k++] = om.colorDither;
	out[k++] = om.combineKey;
	out[k++] = om.convert_one;
	out[k++] = om.bi_lerp1;
	out[k++] = om.bi_lerp0;
	out[k++] = om.textureFilter;
	out[k++] = om.textureLUT;
	out[k++] = om.textureLOD;
	out[k++] = om.textureDetail;
	out[k++] = om.texturePersp;
	out[k++] = om.cycleType;
	out[k++] = om.unusedColorDither;
	out[k++] = om.pipelineMode;
	out[k++] = om.pad;

	gDPCombine c;
	c.muxs1 = w[2];
	c.muxs0 = w[3];
	out[k++] = c.aA1;
	out[k++] = c.sbA1;
	out[k++] = c.aRGB1;
	out[k++] = c.aA0;
	out[k++] = c.sbA0;
	out[k++] = c.aRGB0;
	out[k++] = c.mA1;
	out[k++] = c.saA1;
	out[k++] = c.sbRGB1;
	out[k++] = c.sbRGB0;
	out[k++] = c.mRGB1;
	out[k++] = c.saRGB1;
	out[k++] = c.mA0;
	out[k++] = c.saA0;
	out[k++] = c.mRGB0;
	out[k++] = c.saRGB0;

	gDPTile t;
	t.cmt = w[4];
	t.cms = w[5];
	out[k++] = t.mirrort;
	out[k++] = t.clampt;
	out[k++] = t.mirrors;
	out[k++] = t.clamps;
}
