/* RMG Wii U probes (diagnostic only). Everything is compiled out unless RMG_WIIU_PROBES is defined, which the
 * Wii U build enables with -DRMG_WIIU_PROBES=ON. Delete this file and its call sites in one go when done.
 * BEHAVIOUR CHANGE: with probes ON the probes drain the GL error flags (glGetError consumes one flag per call),
 * so an error can be reported by a probe instead of the code that caused it. Off, nothing changes.
 * Callers that read the flag themselves (Utils::isGLError, the Wii U glBlitFramebuffer result, the copy fallback) only
 * see errors that were not drained by a probe first. The glBlitFramebuffer result is therefore read from
 * WIIU_PROBE_BLIT_AFTER, which returns the flag the probe consumed; nothing else re-raises a drained flag.
 * Counters are atomics: the RSP thread (ProcessDList) and the draw side touch them concurrently. */
#ifndef RMG_WIIU_PROBE_H
#define RMG_WIIU_PROBE_H

/* The probes hook the direct (non threaded) GL wrapper path only. The Wii U build forces threaded GL off
 * (DisplayWindowMupen64plus), so the probes see every GL call. */
#if defined(RMG_WIIU_PROBES) && !defined(__WIIU__)
#error "RMG_WIIU_PROBES is only supported for the Wii U build"
#endif

#if defined(RMG_WIIU_PROBES)
namespace wiiu_probe {
	void onDList();                              /* ProcessDList entry (any thread) */
	void onDraw(const char *fn);                 /* before a direct draw call */
	void afterCall(const char *fn);              /* after a direct GL call: records the first error */
	void onBindFramebuffer(unsigned int target, unsigned int framebuffer);
	void compileTimed(unsigned int shader);      /* times glCompileShader only, no status query */
	void onLink(unsigned int program);           /* link status and per-shader compile status, at link time */
	/* glBlitFramebuffer: parameters and FBO 2 readback before the call, the first error after it. */
	void onBlitBefore(unsigned int readFb, unsigned int drawFb, int srcX0, int srcY0, int srcX1, int srcY1,
	                  int dstX0, int dstY0, int dstX1, int dstY1, unsigned int mask, unsigned int filter);
	/* Returns the GL error flag read after the blit (GL_NO_ERROR = 0); the caller must use it, the probe consumes it. */
	unsigned int onBlitAfter(unsigned int readFb, unsigned int drawFb, int dstX0, int dstY0, int dstX1, int dstY1);
	/* Present copy (before copyTexturedRect): self test fill (marker file), texture state, 16x16 grid, present timing. */
	void onPresentCopy(unsigned int readFb, unsigned int texName, int x0, int y0, int x1, int y1);
	void onPresentVariantBefore(unsigned int srcFb);
	void onPreDrawBlend(unsigned int mode, int count);
	void syncAfterDraw();
	void registerProgram(unsigned int glProgram, unsigned long fp0, int linked);
	void logVsFallback(unsigned long fp0);
	void logRectUniform(bool force, int loc, const float *cached, const float *value);
	bool rectColorOverride();
	void logSubstitution(int fragsub, int variant, int applied, int hasAColor, int hasAModify, unsigned long fp0, unsigned long finalHash, int depthWrite);
	void onP1Elements(unsigned int mode, int count);
	void onPresentVariantAfter(unsigned int srcTex, unsigned int drawFb, int dstW, int dstH);
	void drainBeforeBlit();                                              /* drains stale GL errors, logs the first 20 */
	void onClearColor(float r, float g, float b, float a);
	bool markerOn(const char *name);
	void onReplayArrays(unsigned int mode, int first, int count);
	void dumpFboAttachments(unsigned int fbo, const char *tag);
	void onFboCloneCase(unsigned int fbo, unsigned int w, unsigned int h);
	void onFbCleared(unsigned int fbo, unsigned int w, unsigned int h);
	void onCopyDst(int x0, int y0, int x1, int y1, int tvW, int tvH);
	/* _updateViewport: the glViewport arguments, scale, gSP.viewport and the target size (first 5 updates). */
	void onViewportUpdate(int x, int y, int w, int h, float sx, float sy, const float *vscale, const float *vtrans,
	                      unsigned int texW, unsigned int texH, unsigned int fbo);
	void onCopyProgram(float c0x, float c0y, float c0s, float c0t, float c3x, float c3y, float c3s, float c3t);
	void rawSampleTest(unsigned int fboTex, unsigned int tvHeight);
	void onCopyFallback(unsigned int drawFb);
	void onPresentColours(unsigned int fill, const float *blend, const float *env, const float *prim); /* first 3 presents */                             /* blitOrCopyTexturedRect fell back to copyTexturedRect */
	void onDlistCmd(unsigned int pc, unsigned int w0, unsigned int w1);   /* first display list commands */
	void onViewport(const unsigned char *raw, const float *vscale, const float *vtrans); /* first viewports */
	/* FrameBuffer::init: VI registers, colour image, requested texture size and window scale (first 10 calls). */
	void onFrameBufferInit(unsigned int addr, unsigned int width, unsigned int height, float scale,
	                       unsigned int size, unsigned int format, unsigned int texW, unsigned int texH,
	                       unsigned int viWidth, unsigned int viHeight, unsigned int viStatus,
	                       unsigned int viXScale, unsigned int viYScale, unsigned int viVStart,
	                       unsigned int viHStart, unsigned int ciWidth, unsigned int ciAddress,
	                       float winScaleX, float winScaleY, unsigned int winW, unsigned int winH);
}
#define WIIU_PROBE_DLIST() wiiu_probe::onDList()
#define WIIU_PROBE_DRAW(fn) wiiu_probe::onDraw(fn)
#define WIIU_PROBE_AFTER(fn) wiiu_probe::afterCall(fn)
#define WIIU_PROBE_SYNC() wiiu_probe::syncAfterDraw()
#define WIIU_PROBE_BIND_FB(target, fb) wiiu_probe::onBindFramebuffer(target, fb)
#define WIIU_PROBE_BLIT_BEFORE(...) wiiu_probe::onBlitBefore(__VA_ARGS__)
#define WIIU_PROBE_BLIT_AFTER(r, d, x0, y0, x1, y1) wiiu_probe::onBlitAfter(r, d, x0, y0, x1, y1)
#define WIIU_PROBE_DLIST_CMD(pc, w0, w1) wiiu_probe::onDlistCmd(pc, w0, w1)
#define WIIU_PROBE_COPY_FALLBACK(d) wiiu_probe::onCopyFallback(d)
#define WIIU_PROBE_BLIT_DRAIN() wiiu_probe::drainBeforeBlit()
#define WIIU_PROBE_CLEAR(r, g, b, a) wiiu_probe::onClearColor(r, g, b, a)
#define WIIU_PROBE_MARK(name) wiiu_probe::markerOn(name)
#define WIIU_PROBE_REPLAY_ARRAYS(m, f, c) wiiu_probe::onReplayArrays(static_cast<unsigned int>(m), static_cast<int>(f), static_cast<int>(c))
#define WIIU_PROBE_FB_CLEARED(fbo, w, h) wiiu_probe::onFbCleared(fbo, w, h)
#define WIIU_PROBE_COPY_DST(x0, y0, x1, y1, tw, th) wiiu_probe::onCopyDst(x0, y0, x1, y1, tw, th)
#define WIIU_PROBE_VP(x, y, w, h, sx, sy, vs, vt, tw, th, fbo) wiiu_probe::onViewportUpdate(x, y, w, h, sx, sy, vs, vt, tw, th, fbo)
#define WIIU_PROBE_COPY_PROGRAM(a, b, c, d, e, f, g, k) wiiu_probe::onCopyProgram(a, b, c, d, e, f, g, k)
#define WIIU_PROBE_RAW(t, h) wiiu_probe::rawSampleTest(t, h)
#define WIIU_PROBE_PRESENT(r, t, x0, y0, x1, y1) wiiu_probe::onPresentCopy(r, t, x0, y0, x1, y1)
#define WIIU_PROBE_PRESENT_BEFORE(f) wiiu_probe::onPresentVariantBefore(f)
#define WIIU_PROBE_PRE_DRAW(m, c) wiiu_probe::onPreDrawBlend(static_cast<unsigned int>(m), static_cast<int>(c))

#define WIIU_PROBE_P1_ELEMENTS(m, c) wiiu_probe::onP1Elements(static_cast<unsigned int>(m), static_cast<int>(c))
#define WIIU_PROBE_PRESENT_AFTER(t, d, w, hgt) wiiu_probe::onPresentVariantAfter(t, d, w, hgt)
#define WIIU_PROBE_COLOURS(f, b, e, p) wiiu_probe::onPresentColours(f, b, e, p)
#define WIIU_PROBE_VIEWPORT(raw, vs, vt) wiiu_probe::onViewport(raw, vs, vt)
#define WIIU_PROBE_FB_INIT(...) wiiu_probe::onFrameBufferInit(__VA_ARGS__)
#else
#define WIIU_PROBE_DLIST() ((void)0)
#define WIIU_PROBE_DRAW(fn) ((void)0)
#define WIIU_PROBE_AFTER(fn) ((void)0)
#define WIIU_PROBE_SYNC() ((void)0)
#define WIIU_PROBE_BIND_FB(target, fb) ((void)0)
#define WIIU_PROBE_BLIT_BEFORE(...) ((void)0)
#define WIIU_PROBE_BLIT_AFTER(r, d, x0, y0, x1, y1) 0u
#define WIIU_PROBE_DLIST_CMD(pc, w0, w1) ((void)0)
#define WIIU_PROBE_COPY_FALLBACK(d) ((void)0)
#define WIIU_PROBE_BLIT_DRAIN() ((void)0)
#define WIIU_PROBE_CLEAR(r, g, b, a) ((void)0)
#define WIIU_PROBE_MARK(name) false
#define WIIU_PROBE_REPLAY_ARRAYS(m, f, c) ((void)0)
#define WIIU_PROBE_FB_CLEARED(fbo, w, h) ((void)0)
#define WIIU_PROBE_COPY_DST(x0, y0, x1, y1, tw, th) ((void)0)
#define WIIU_PROBE_VP(x, y, w, h, sx, sy, vs, vt, tw, th, fbo) ((void)0)
#define WIIU_PROBE_COPY_PROGRAM(a, b, c, d, e, f, g, k) ((void)0)
#define WIIU_PROBE_RAW(t, h) ((void)0)
#define WIIU_PROBE_PRESENT(r, t, x0, y0, x1, y1) ((void)0)
#define WIIU_PROBE_PRESENT_BEFORE(f) ((void)0)
#define WIIU_PROBE_PRE_DRAW(m, c) ((void)0)

#define WIIU_PROBE_P1_ELEMENTS(m, c) ((void)0)
#define WIIU_PROBE_PRESENT_AFTER(t, d, w, hgt) ((void)0)
#define WIIU_PROBE_COLOURS(f, b, e, p) ((void)0)
#define WIIU_PROBE_VIEWPORT(raw, vs, vt) ((void)0)
#define WIIU_PROBE_FB_INIT(...) ((void)0)
#endif

#endif /* RMG_WIIU_PROBE_H */
