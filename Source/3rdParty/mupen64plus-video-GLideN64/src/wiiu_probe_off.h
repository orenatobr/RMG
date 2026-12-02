#ifndef RMG_WIIU_PROBE_OFF_H
#define RMG_WIIU_PROBE_OFF_H

/* No-op WIIU_PROBE_* macros for every build that is not a Wii U probe build (__WIIU__ and RMG_WIIU_PROBES).
 * The probe sources include wiiu_probe.h instead, which defines the real hooks under the same condition. */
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

#endif /* RMG_WIIU_PROBE_OFF_H */
