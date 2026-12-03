/* RMG Wii U present copy state. See wiiu_present.h. */
#ifdef __WIIU__
#include "Graphics/OpenGLContext/GLFunctions.h"
#include "wiiu_present.h"

namespace wiiu_present {

SamplerState beginSampler(unsigned int tex)
{
	SamplerState state = {tex, 0, 0, 0, 0, 0};
	if (tex == 0)
		return state;
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &state.bindingWas);
	glBindTexture(GL_TEXTURE_2D, tex);
	glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &state.minWas);
	glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &state.magWas);
	glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &state.wrapSWas);
	glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &state.wrapTWas);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	return state;
}

void endSampler(const SamplerState &state)
{
	if (state.tex == 0)
		return;
	glBindTexture(GL_TEXTURE_2D, state.tex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, state.minWas);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, state.magWas);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, state.wrapSWas);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, state.wrapTWas);
	glBindTexture(GL_TEXTURE_2D, static_cast<unsigned int>(state.bindingWas));
}

}  // namespace wiiu_present
#endif
