/* RMG Wii U present copy state (not probes, always compiled on Wii U). Plain types only, so it can be included
 * before Platform.h. The implementation (wiiu_present.cpp) talks to GL. */
#ifndef RMG_WIIU_PRESENT_H
#define RMG_WIIU_PRESENT_H

#ifdef __WIIU__
namespace wiiu_present {
	/* Texture binding and sampler state of the present copy source, saved before the copy and restored after it. */
	struct SamplerState {
		unsigned int tex;
		int bindingWas;
		int minWas;
		int magWas;
		int wrapSWas;
		int wrapTWas;
	};
	/* Saves the state of texture tex and sets LINEAR filters and CLAMP_TO_EDGE wrapping. tex == 0 does nothing. */
	SamplerState beginSampler(unsigned int tex);
	/* Restores the state saved by beginSampler. */
	void endSampler(const SamplerState &state);
}
#endif

#endif /* RMG_WIIU_PRESENT_H */
