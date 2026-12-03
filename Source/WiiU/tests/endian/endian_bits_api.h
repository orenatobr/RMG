/* Bitfield readers for the endian test. endian_bits.cpp includes the real gDP.h of the build (the pre-endian
 * reference in the golden build, the working tree in the test build), so the test checks the real declarations.
 *
 * words[0..1] = SetOtherMode L and H, words[2..3] = SetCombine muxs1 and muxs0, words[4..5] = tile cmt and cms.
 * out receives 57 values: the OtherMode fields in little endian declaration order, then the combiner fields, then the
 * tile mirror and clamp bits. */
#ifndef ENDIAN_BITS_API_H
#define ENDIAN_BITS_API_H

#include <cstdint>

#define ENDIAN_BITFIELD_COUNT 57

void endianBitfieldFields(const uint32_t *words, uint32_t *out);

#endif /* ENDIAN_BITS_API_H */
