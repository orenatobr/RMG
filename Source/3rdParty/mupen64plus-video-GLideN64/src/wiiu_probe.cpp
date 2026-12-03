#include "wiiu_probe.h"

#if defined(RMG_WIIU_PROBES)
#include <atomic>
#include <vector>
#include <cstdio>
#include <cstring>
#include "Graphics/OpenGLContext/GLFunctions.h"
#include <coreinit/debug.h>
#include <coreinit/time.h>
#include <gx2/event.h>

/* Probes are diagnostics. They DRAIN the GL error flags (glGetError consumes one flag per call), so with
 * RMG_WIIU_PROBES=ON an error can be reported by a probe and then not seen by the code that caused it. */
namespace wiiu_probe {
	static int markerValue(const char *name);

	/* present_gridonly = 1: only the present grid is sampled (every 60 presents); every per-draw hook returns at once. */
	static bool gridOnly()
	{
		static std::atomic<int> s_go{-1};
		int v = s_go.load();
		if (v < 0) {
			v = markerValue("present_gridonly") == 1 ? 1 : 0;
			s_go.store(v);
		}
		return v == 1;
	}

	static std::atomic<unsigned int> s_dlist{0};
	static std::atomic<bool> s_frameChecked{false};
	static std::atomic<unsigned int> s_draws{0};
	static std::atomic<unsigned int> s_dlistsWindow{0};
	static std::atomic<unsigned int> s_shaders{0};
	static std::atomic<unsigned int> s_linkFailures{0};
	static std::atomic<unsigned int> s_linkedOk{0};
	static std::atomic<unsigned int> s_errorsLogged{0};
	static std::atomic<unsigned int> s_copiesDone{0};     /* present copies finished so far */
	static std::atomic<unsigned int> s_drawsInPresent{0}; /* direct draws since the last present copy */
	static std::atomic<unsigned int> s_clearsLogged{0};
	static OSTime s_clearT0 = 0;
	/* Plain on purpose: 64 bit atomics need libatomic on this toolchain. A race here at worst prints one extra
	 * summary line, it only rate limits the log. */
	static OSTime s_lastReport = 0;
	static GLuint s_reportedFbos[16] = {};
	static unsigned int s_reportedFboCount = 0;

	/* Silently consumes every queued error, so the next probe starts from a clean flag. */
	static void drainErrors()
	{
		for (int bound_ = 0; bound_ < 64 && ptrGetError() != GL_NO_ERROR; ++bound_) {
		}
	}

	static void reportOncePerSecond()
	{
		const OSTime now = OSGetTime();
		if (s_lastReport == 0) {
			s_lastReport = now;
			return;
		}
		if (OSTicksToMilliseconds(now - s_lastReport) < 1000)
			return;
		s_lastReport = now;
		OSReport("[probe] 1s: dlist_n=%u dlists_window=%u draws=%u shaders=%u link_failures=%u\n", s_dlist.load(),
		         s_dlistsWindow.exchange(0), s_draws.exchange(0), s_shaders.exchange(0),
		         s_linkFailures.exchange(0));
	}

	void onDList()
	{
		s_dlist.fetch_add(1);
		s_dlistsWindow.fetch_add(1);
		s_frameChecked.store(false);
		drainErrors();
		reportOncePerSecond();
	}

	static void logAttachment(GLuint fbo, GLenum attachment, const char *name)
	{
		GLint type = 0, object = 0;
		glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, attachment,
		                                      GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
		glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, attachment,
		                                      GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &object);
		if (type == GL_NONE) {
			OSReport("[probe] fbo %u %s: none\n", fbo, name);
			return;
		}
		if (type == GL_TEXTURE) {
			GLint format = 0, width = 0, height = 0;
			glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(object));
			glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
			glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
			glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
			OSReport("[probe] fbo %u %s: texture %d format=0x%x %dx%d\n", fbo, name, object,
			         static_cast<unsigned int>(format), width, height);
		} else {
			GLint format = 0, width = 0, height = 0;
			glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(object));
			glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_INTERNAL_FORMAT, &format);
			glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &width);
			glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &height);
			OSReport("[probe] fbo %u %s: renderbuffer %d format=0x%x %dx%d\n", fbo, name, object,
			         static_cast<unsigned int>(format), width, height);
		}
	}

	/* Logs the attachments of an incomplete draw framebuffer, once per distinct FBO id. */
	static void dumpIncompleteFbo(GLuint fbo)
	{
		for (unsigned int i = 0; i < s_reportedFboCount; ++i)
			if (s_reportedFbos[i] == fbo)
				return;
		if (s_reportedFboCount < 16)
			s_reportedFbos[s_reportedFboCount++] = fbo;
		logAttachment(fbo, GL_COLOR_ATTACHMENT0, "color0");
		logAttachment(fbo, GL_DEPTH_ATTACHMENT, "depth");
		logAttachment(fbo, GL_STENCIL_ATTACHMENT, "stencil");
	}

	/* Hex dump of 16 rows x 16 samples of fb over [0,w)x[0,h) (RGB), read with READ bound to fb (restored after). */
	static void dumpGridRows(unsigned int fb, int w, int h, const char *tag)
	{
		GLint readWas = 0;
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fb);
		std::vector<unsigned char> row(static_cast<size_t>(w) * 4);
		unsigned int nonZero = 0, maxChannel = 0;
		for (int j = 0; j < 16; ++j) {
			const int y = (h - 1) * j / 15;
			glReadPixels(0, y, w, 1, GL_RGBA, GL_UNSIGNED_BYTE, row.data());
			char line[16 * 7 + 1] = {0};
			for (int i = 0; i < 16; ++i) {
				const int x = (w - 1) * i / 15;
				const unsigned char *px = &row[static_cast<size_t>(x) * 4];
				unsigned int m = 0;
				for (int ch = 0; ch < 3; ++ch)
					if (px[ch] > m) m = px[ch];
				if (m > 0) ++nonZero;
				if (m > maxChannel) maxChannel = m;
				snprintf(line + i * 7, 8, "%02x%02x%02x ", px[0], px[1], px[2]);
			}
			OSReport("[probe] %s fb=%u row%02d %s\n", tag, fb, j, line);
		}
		OSReport("[probe] %s fb=%u nonzero=%u/256 max=%u\n", tag, fb, nonZero, maxChannel);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
	}

	/* Marker present_mask: force glColorMask(1,1,1,1) before every game draw (experiment). */
	static bool maskRequested()
	{
		static const bool requested = [] {
			FILE *f = std::fopen("/vol/external01/wiiu/apps/RMG/present_mask", "rb");
			if (f) std::fclose(f);
			return f != nullptr;
		}();
		return requested;
	}

	/* Active uniforms of prog with the values read back (first 40). */
	static void dumpUniformValues(GLuint prog, const char *tag)
	{
		GLint uniforms = 0;
		glGetProgramiv(prog, GL_ACTIVE_UNIFORMS, &uniforms);
		for (GLint i = 0; i < uniforms && i < 40; ++i) {
			char name[64] = {0};
			GLint len = 0, size = 0;
			GLenum type = 0;
			glGetActiveUniform(prog, static_cast<GLuint>(i), sizeof(name), &len, &size, &type, name);
			const GLint loc = glGetUniformLocation(prog, name);
			if (type == GL_FLOAT || type == GL_FLOAT_VEC2 || type == GL_FLOAT_VEC4) {
				GLfloat v[4] = {0, 0, 0, 0};
				glGetUniformfv(prog, loc, v);
				OSReport("[probe] %s uniform %s type=0x%x v=%.4f,%.4f,%.4f,%.4f\n", tag, name, static_cast<unsigned int>(type), v[0], v[1], v[2], v[3]);
			} else if (type == GL_INT || type == GL_BOOL || type == GL_SAMPLER_2D) {
				GLint v = 0;
				glGetUniformiv(prog, loc, &v);
				OSReport("[probe] %s uniform %s type=0x%x i=%d\n", tag, name, static_cast<unsigned int>(type), v);
			} else {
				OSReport("[probe] %s uniform %s type=0x%x\n", tag, name, static_cast<unsigned int>(type));
			}
		}
	}

	static GLuint compileRawProgram(const char *fsSrc)
	{
		const char *vsSrc = "in vec2 aPos;\nout vec2 vUV;\nvoid main() { vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.0, 1.0); }\n";
		GLuint vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER), prog = glCreateProgram();
		glShaderSource(vs, 1, &vsSrc, nullptr);
		glCompileShader(vs);
		glShaderSource(fs, 1, &fsSrc, nullptr);
		glCompileShader(fs);
		glAttachShader(prog, vs);
		glAttachShader(prog, fs);
		glBindAttribLocation(prog, 0, "aPos");
		glLinkProgram(prog);
		GLint linked = 0;
		glGetProgramiv(prog, GL_LINK_STATUS, &linked);
		if (!linked) {
			OSReport("[probe] raw program link failed\n");
			return 0;
		}
		return prog;
	}

	/* Experiment B (marker present_out): a full-target triangle with plain shaders whose output declarations differ
	 * (layout+lowp, plain out vec4, out highp vec4); each variant writes (0,0,0,1) and (0,1,0,1); the centre pixel of the
	 * target is read back after each. Runs once, before the first game draw into a target. */
	static void outputDeclarationExperiment(unsigned int fbo)
	{
		static const char *variants[3] = {
			"layout(location = 0) out lowp vec4 fragColor;\nuniform lowp vec4 uColor;\nvoid main() { fragColor = uColor; }\n",
			"out vec4 fragColor;\nuniform vec4 uColor;\nvoid main() { fragColor = uColor; }\n",
			"out highp vec4 fragColor;\nuniform highp vec4 uColor;\nvoid main() { fragColor = uColor; }\n"};
		static const char *names[3] = {"layout+lowp", "plain", "highp"};
		const float colours[2][4] = {{0, 0, 0, 1}, {0, 1, 0, 1}};
		GLint readWas = 0, drawWas = 0, progWas = 0, vaoWas = 0, viewWas[4] = {0, 0, 0, 0};
		const GLboolean scissorWas = glIsEnabled(GL_SCISSOR_TEST);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		glGetIntegerv(GL_CURRENT_PROGRAM, &progWas);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vaoWas);
		glGetIntegerv(GL_VIEWPORT, viewWas);
		GLuint vao = 0, vbo = 0;
		glGenVertexArrays(1, &vao);
		glBindVertexArray(vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		const float tri[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
		glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glViewport(0, 0, 640, 480);
		for (int v = 0; v < 3; ++v) {
			GLuint prog = compileRawProgram(variants[v]);
			if (prog == 0)
				continue;
			glUseProgram(prog);
			const GLint uColor = glGetUniformLocation(prog, "uColor");
			for (int c = 0; c < 2; ++c) {
				glUniform4f(uColor, colours[c][0], colours[c][1], colours[c][2], colours[c][3]);
				glDrawArrays(GL_TRIANGLES, 0, 3);
				unsigned char px[4] = {0, 0, 0, 0};
				glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
				glReadPixels(320, 240, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
				OSReport("[probe] B %s colour=%.0f,%.0f,%.0f,%.0f read=%02x%02x%02x%02x\n", names[v], colours[c][0], colours[c][1],
				         colours[c][2], colours[c][3], px[0], px[1], px[2], px[3]);
			}
			glDeleteProgram(prog);
		}
		glDeleteBuffers(1, &vbo);
		glDeleteVertexArrays(1, &vao);
		glViewport(viewWas[0], viewWas[1], viewWas[2], viewWas[3]);
		if (scissorWas) glEnable(GL_SCISSOR_TEST);
		glUseProgram(static_cast<GLuint>(progWas));
		glBindVertexArray(static_cast<GLuint>(vaoWas));
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
	}

	static bool outRequested()
	{
		static const bool requested = [] {
			FILE *f = std::fopen("/vol/external01/wiiu/apps/RMG/present_out", "rb");
			if (f) std::fclose(f);
			return f != nullptr;
		}();
		return requested;
	}

	/* Full source of the attached shaders of prog (numbered lines, 40 per chunk), attributes, first use only. */
	static void dumpProgramSources(GLuint prog)
	{
		GLuint shaders[8] = {0};
		GLsizei count = 0;
		glGetAttachedShaders(prog, 8, &count, shaders);
		OSReport("[probe] PROGRAM %u attached=%d\n", prog, static_cast<int>(count));
		for (GLsizei i = 0; i < count; ++i) {
			GLint type = 0, len = 0;
			glGetShaderiv(shaders[i], GL_SHADER_TYPE, &type);
			glGetShaderiv(shaders[i], GL_SHADER_SOURCE_LENGTH, &len);
			std::vector<char> src(static_cast<size_t>(len) + 1, 0);
			glGetShaderSource(shaders[i], len + 1, nullptr, src.data());
			OSReport("[probe] PROGRAM %u shader %u type=0x%x length=%d begin\n", prog, shaders[i], static_cast<unsigned int>(type), len);
			unsigned int line = 1;
			const char *text = src.data();
			while (*text) {
				const char *end = text;
				while (*end && *end != '\n') ++end;
				OSReport("[probe] P%u S%u %03u| %.*s\n", prog, shaders[i], line, static_cast<int>(end - text), text);
				++line;
				text = (*end == '\n') ? end + 1 : end;
			}
			OSReport("[probe] PROGRAM %u shader %u end\n", prog, shaders[i]);
		}
		GLint attribs = 0;
		glGetProgramiv(prog, GL_ACTIVE_ATTRIBUTES, &attribs);
		for (GLint i = 0; i < attribs && i < 32; ++i) {
			char name[64] = {0};
			GLint size = 0;
			GLenum type = 0;
			glGetActiveAttrib(prog, static_cast<GLuint>(i), sizeof(name), nullptr, &size, &type, name);
			OSReport("[probe] PROGRAM %u attrib %s location=%d type=0x%x size=%d\n", prog, name,
			         glGetAttribLocation(prog, name), static_cast<unsigned int>(type), size);
		}
	}

	void onDraw(const char *fn)
	{
		drainErrors();
		s_draws.fetch_add(1);
		if (!gridOnly()) {
			/* Draws between present copy #0 and copy #1: grid of the draw target and the program for draws 1,2,3,5,10. */
			GLint drawFb = 0, program = 0;
			glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFb);
			/* Only game draws (target != 0): the present copy draws into the default framebuffer. */
			const unsigned int d = drawFb != 0 ? s_drawsInPresent.fetch_add(1) + 1 : 0u;
			/* First use of each of the first 4 distinct programs drawn into a target: full sources and attributes. */
			static GLuint s_seen[4] = {0, 0, 0, 0};
			static unsigned int s_seenCount = 0;
			if (drawFb != 0 && s_seenCount < 4) {
				GLint curProg = 0;
				glGetIntegerv(GL_CURRENT_PROGRAM, &curProg);
				bool known = false;
				for (unsigned int i = 0; i < s_seenCount; ++i)
					known = known || (s_seen[i] == static_cast<GLuint>(curProg));
				if (curProg != 0 && !known) {
					s_seen[s_seenCount++] = static_cast<GLuint>(curProg);
					dumpProgramSources(static_cast<GLuint>(curProg));
				}
			}
			static bool s_outDone = false;
			if (drawFb != 0 && !s_outDone && outRequested()) {
				s_outDone = true;
				outputDeclarationExperiment(static_cast<unsigned int>(drawFb));
			}
			if (drawFb != 0 && maskRequested())
				glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
			/* First 10 game draws into a target: state, uniform values and the target grid before the draw. */
			static std::atomic<unsigned int> s_gameDraws{0};
			if (drawFb != 0 && s_gameDraws.fetch_add(1) < 10) {
				const unsigned int k = s_gameDraws.load() - 1;
				GLboolean mask[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
				glGetBooleanv(GL_COLOR_WRITEMASK, mask);
				GLint prog = 0;
				glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
				OSReport("[probe] game draw #%u fn=%s drawFb=%d program=%d mask=%d%d%d%d blend=%d depth=%d\n", k, fn, drawFb, prog,
				         mask[0], mask[1], mask[2], mask[3], static_cast<int>(glIsEnabled(GL_BLEND)),
				         static_cast<int>(glIsEnabled(GL_DEPTH_TEST)));
				if (prog != 0)
					dumpUniformValues(static_cast<GLuint>(prog), "game");
				for (GLenum unit = 0; unit < 2; ++unit) {
					glActiveTexture(GL_TEXTURE0 + unit);
					GLint tex = 0, tw = 0, th = 0, tf = 0;
					glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
					if (tex != 0) {
						glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &tw);
						glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &th);
						glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &tf);
					}
					OSReport("[probe] game draw #%u unit%u tex=%d size=%dx%d internal=0x%x\n", k, static_cast<unsigned int>(unit), tex, tw, th,
					         static_cast<unsigned int>(tf));
				}
				glActiveTexture(GL_TEXTURE0);
				dumpGridRows(static_cast<unsigned int>(drawFb), 640, 480, "before-game-draw");
			}
			if (d != 0 && s_copiesDone.load() == 1 && (d == 1 || d == 2 || d == 3 || d == 5 || d == 10)) {
				glGetIntegerv(GL_CURRENT_PROGRAM, &program);
				OSReport("[probe] present#1 draw %u fn=%s program=%d drawFb=%d\n", d, fn, program, drawFb);
				dumpGridRows(static_cast<unsigned int>(drawFb), 640, 480, "after-draw");
			}
		}
		if (!s_frameChecked.exchange(true)) {
			const unsigned int frame = s_dlist.load();
			GLint drawFb = -1, program = -1, vp[4] = {0, 0, 0, 0}, sc[4] = {0, 0, 0, 0};
			ptrGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFb);
			ptrGetIntegerv(GL_CURRENT_PROGRAM, &program);
			glGetIntegerv(GL_VIEWPORT, vp);
			glGetIntegerv(GL_SCISSOR_BOX, sc);
			const GLenum status = ptrCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
			if (frame <= 5 || frame % 60 == 0 || status != GL_FRAMEBUFFER_COMPLETE)
				OSReport("[probe] dlist_n=%u first draw (%s): draw_fb=%d status=0x%x program=%d vp=%d,%d,%d,%d scissor=%d,%d,%d,%d\n",
				         frame, fn, static_cast<int>(drawFb), static_cast<unsigned int>(status), static_cast<int>(program),
				         vp[0], vp[1], vp[2], vp[3], sc[0], sc[1], sc[2], sc[3]);
			if (status != GL_FRAMEBUFFER_COMPLETE && drawFb > 0)
				dumpIncompleteFbo(static_cast<GLuint>(drawFb));
		}
		reportOncePerSecond();
	}


	/* State dump at the first failing draw: program, VAO, every enabled attribute with its buffer, element
	 * count, bound uniform buffers, sampler units with their texture, and the draw/read/blend/depth state. */
	static void dumpDrawState(const char *fn)
	{
		GLint program = 0, vao = 0, drawBuf = 0, readBuf = 0, blend = 0, depth = 0, stencil = 0, scissor = 0;
		glGetIntegerv(GL_CURRENT_PROGRAM, &program);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
		glGetIntegerv(GL_DRAW_BUFFER0, &drawBuf);
		glGetIntegerv(GL_READ_BUFFER, &readBuf);
		blend = glIsEnabled(GL_BLEND);
		depth = glIsEnabled(GL_DEPTH_TEST);
		stencil = glIsEnabled(GL_STENCIL_TEST);
		scissor = glIsEnabled(GL_SCISSOR_TEST);
		OSReport("[probe] FIRST FAILING %s: program=%d vao=%d draw_buffer0=0x%x read_buffer=0x%x blend=%d depth=%d stencil=%d scissor=%d\n",
		         fn, program, vao, drawBuf, readBuf, blend, depth, stencil, scissor);
		for (GLuint i = 0; i < 16; ++i) {
			GLint enabled = 0, buffer = 0, size = 0, type = 0, stride = 0, bufSize = -1;
			glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &enabled);
			if (!enabled)
				continue;
			glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &buffer);
			glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_SIZE, &size);
			glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_TYPE, &type);
			glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &stride);
			if (buffer != 0) {
				glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(buffer));
				glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &bufSize);
			}
			OSReport("[probe]   attrib %u enabled: buffer=%d size=%d type=0x%x stride=%d buffer_bytes=%d\n", i, buffer,
			         size, static_cast<unsigned int>(type), stride, bufSize);
		}
		if (program != 0) {
			GLint count = 0;
			glGetProgramiv(static_cast<GLuint>(program), GL_ACTIVE_UNIFORMS, &count);
			for (GLint u = 0; u < count; ++u) {
				char name[64] = {};
				GLsizei len = 0, usize = 0;
				GLenum utype = 0;
				glGetActiveUniform(static_cast<GLuint>(program), static_cast<GLuint>(u), sizeof(name) - 1, &len, &usize, &utype, name);
				if (utype != GL_SAMPLER_2D && utype != GL_SAMPLER_2D_MULTISAMPLE)
					continue;
				GLint unit = 0;
				glGetUniformiv(static_cast<GLuint>(program), glGetUniformLocation(static_cast<GLuint>(program), name), &unit);
				glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
				GLint tex = 0, format = 0, width = 0, height = 0;
				glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
				glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
				glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
				glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
				OSReport("[probe]   sampler %s unit=%d texture=%d format=0x%x %dx%d\n", name, unit, tex,
				         static_cast<unsigned int>(format), width, height);
			}
			glActiveTexture(GL_TEXTURE0);
		}
	}

	static bool s_firstFailingDrawDone = false;

	/* Reports the first error that the call just run left queued. Errors of unprobed calls are drained at the
	 * start of each frame and before each probed draw, so the label below names the first probed call that saw
	 * the error (it may be the call after the one that failed when the failing call is not probed). */
	void afterCall(const char *fn)
	{
		const GLenum err = ptrGetError();
		if (err == GL_NO_ERROR)
			return;
		if (!s_firstFailingDrawDone && (fn[2] == 'D' && fn[3] == 'r' && fn[4] == 'a' && fn[5] == 'w')) {
			s_firstFailingDrawDone = true;
			dumpDrawState(fn);
		}
		const unsigned int n = s_errorsLogged.fetch_add(1);
		if (n < 60)
			OSReport("[probe] GL error 0x%x: first error seen at %s (dlist_n=%u)\n",
			         static_cast<unsigned int>(err), fn, s_dlist.load());
		else if (n == 60)
			OSReport("[probe] further GL errors are not logged\n");
	}

	void onBindFramebuffer(unsigned int target, unsigned int framebuffer)
	{
		drainErrors();
		if (s_dlist.load() <= 5)
			OSReport("[probe] dlist_n=%u glBindFramebuffer(0x%x, %u)\n", s_dlist.load(), target, framebuffer);
	}

	/* Times the compile call only. Compile status is read at link time, so the timing does not sync the GPU. */
	void compileTimed(unsigned int shader)
	{
		const OSTime t0 = OSGetTime();
		ptrCompileShader(shader);
		const double ms = OSTicksToMilliseconds(OSGetTime() - t0);
		const unsigned int n = s_shaders.fetch_add(1);
		if (n < 60)
			OSReport("[probe] shader %u compile call %.1f ms\n", shader, ms);
	}

	/* Dumps the attached shaders of a failed program: compile status, info log, and the source with line numbers
	 * in chunks of 40 lines (short lines, the Cemu log drops long ones). */
	static void dumpAttachedShaders(unsigned int program)
	{
		GLuint shaders[8] = {};
		GLsizei count = 0;
		glGetAttachedShaders(program, 8, &count, shaders);
		for (GLsizei i = 0; i < count; ++i) {
			GLint ok = 0, length = 0, type = 0;
			ptrGetShaderiv(shaders[i], GL_COMPILE_STATUS, &ok);
			ptrGetShaderiv(shaders[i], GL_SHADER_SOURCE_LENGTH, &length);
			ptrGetShaderiv(shaders[i], GL_SHADER_TYPE, &type);
			OSReport("[probe] program %u shader %u type=0x%x compiled=%d source_bytes=%d\n", program, shaders[i],
			         static_cast<unsigned int>(type), ok, length);
			char infoLog[256] = {};
			GLsizei infoLen = 0;
			ptrGetShaderInfoLog(shaders[i], sizeof(infoLog) - 1, &infoLen, infoLog);
			if (infoLog[0] != '\0')
				OSReport("[probe] shader %u info: %s\n", shaders[i], infoLog);
			if (length <= 0 || length > 16384)
				continue;
			char *src = new char[length + 1];
			GLsizei got = 0;
			glGetShaderSource(shaders[i], length, &got, src);
			src[got] = '\0';
			int line = 1;
			char *cursor = src;
			while (*cursor) {
				if ((line - 1) % 40 == 0)
					OSReport("[probe] src shader %u lines %d..%d:\n", shaders[i], line, line + 39);
				char *end = cursor;
				while (*end && *end != '\n')
					++end;
				const bool more = (*end == '\n');
				*end = '\0';
				OSReport("%4d| %s\n", line, cursor);
				if (!more)
					break;
				cursor = end + 1;
				++line;
			}
			delete[] src;
		}
	}

	void onLink(unsigned int program)
	{
		GLint linked = 0;
		ptrLinkProgram(program);
		ptrGetProgramiv(program, GL_LINK_STATUS, &linked);
		if (linked)
			s_linkedOk.fetch_add(1);
		if (!linked) {
			char log[512] = {};
			GLsizei len = 0;
			ptrGetProgramInfoLog(program, sizeof(log) - 1, &len, log);
			const unsigned int n = s_linkFailures.fetch_add(1);
			if (n < 40)
				OSReport("[probe] program %u LINK FAILED: %s\n", program, log);
			if (n < 6)
				dumpAttachedShaders(program);
		}
		reportOncePerSecond();
	}

	static unsigned int s_blitFailures = 0;
	static unsigned int s_blitReadbacks = 0;

	static void logBlitAttachments(GLenum target, const char *which, GLuint fbo)
	{
		GLint type = 0, object = 0;
		glGetFramebufferAttachmentParameteriv(target, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
		glGetFramebufferAttachmentParameteriv(target, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &object);
		GLint format = 0, width = 0, height = 0;
		if (type == GL_TEXTURE) {
			glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
		} else if (type == GL_RENDERBUFFER) {
			glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_INTERNAL_FORMAT, &format);
		}
		GLint bw = 0, bh = 0;
		if (type == GL_TEXTURE) {
			glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &bw);
			glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &bh);
		}
		OSReport("[probe] blit %s fb=%u color0 type=0x%x name=%d format=0x%x size=%dx%d\n", which, fbo,
		         static_cast<unsigned int>(type), object, static_cast<unsigned int>(format), bw, bh);
	}

	/* Before glBlitFramebuffer: parameters, viewport and scissor, and the first nine pixels of the read FBO (the
	 * game's own offscreen target) so we see whether anything was rendered into it. */
	/* Counts non-zero RGB among a 16x16 grid of fb over [x0,x1)x[y0,y1), reading 16 full rows. */
	static void gridCount(unsigned int fb, int x0, int y0, int x1, int y1, unsigned int *nonZeroOut, unsigned int *maxOut)
	{
		const int w = x1 - x0, hgt = y1 - y0;
		*nonZeroOut = 0;
		*maxOut = 0;
		if (w <= 0 || hgt <= 0)
			return;
		std::vector<unsigned char> row(static_cast<size_t>(w) * 4);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fb);
		for (int j = 0; j < 16; ++j) {
			const int y = y0 + (hgt - 1) * j / 15;
			glReadPixels(x0, y, w, 1, GL_RGBA, GL_UNSIGNED_BYTE, row.data());
			for (int i = 0; i < 16; ++i) {
				const int x = (w - 1) * i / 15;
				const unsigned char *px = &row[static_cast<size_t>(x) * 4];
				unsigned int m = 0;
				for (int c = 0; c < 3; ++c)
					if (px[c] > m) m = px[c];
				if (m > 0) ++(*nonZeroOut);
				if (m > *maxOut) *maxOut = m;
			}
		}
	}

	/* Samples a 16x16 grid of FBO readFb over the source rect at the present copy. Only presents #0, #1, #2, #30, #60,
	 * #90, #150 and #300 are sampled (the others return early, so the frame rate is not affected). Reads 16 full rows. */
	static void samplePresentGrid(unsigned int readFb, int srcX0, int srcY0, int srcX1, int srcY1)
	{
		static std::atomic<unsigned int> s_presents{0};
		const unsigned int n = s_presents.fetch_add(1);
		const bool go = gridOnly();
		// grid-only: every 60th present. Otherwise every 30th present (and the first three).
		if (go ? (n % 60 != 0) : !(n <= 2 || n == 30 || n == 60 || n == 150))
			return;
		static int s_rowDumps = 0;
		const bool dump = !go && n <= 2;
		const int x0 = srcX0 < srcX1 ? srcX0 : srcX1, x1 = srcX0 < srcX1 ? srcX1 : srcX0;
		const int y0 = srcY0 < srcY1 ? srcY0 : srcY1, y1 = srcY0 < srcY1 ? srcY1 : srcY0;
		const int w = x1 - x0, hgt = y1 - y0;
		if (w <= 0 || hgt <= 0)
			return;
		std::vector<unsigned char> row(static_cast<size_t>(w) * 4);
		unsigned int nonZero = 0;
		unsigned int minC[3] = {255, 255, 255}, maxC[3] = {0, 0, 0};
		std::vector<unsigned int> colours;
		glBindFramebuffer(GL_READ_FRAMEBUFFER, readFb);
		for (int j = 0; j < 16; ++j) {
			const int y = y0 + (hgt - 1) * j / 15;
			glReadPixels(x0, y, w, 1, GL_RGBA, GL_UNSIGNED_BYTE, row.data());
			char line[16 * 7 + 1] = {0};
			for (int i = 0; i < 16; ++i) {
				const int x = (w - 1) * i / 15;
				const unsigned char *px = &row[static_cast<size_t>(x) * 4];
				unsigned int m = 0;
				for (int c = 0; c < 3; ++c) { /* RGB only: alpha is 255 in an opaque clear */
					if (px[c] > m) m = px[c];
					if (px[c] < minC[c]) minC[c] = px[c];
					if (px[c] > maxC[c]) maxC[c] = px[c];
				}
				if (m > 0) ++nonZero;
				const unsigned int key = (static_cast<unsigned int>(px[0]) << 16) | (static_cast<unsigned int>(px[1]) << 8) | px[2];
				bool seen = false;
				for (unsigned int k : colours) seen = seen || k == key;
				if (!seen && colours.size() < 4096) colours.push_back(key);
				if (dump)
					snprintf(line + i * 7, 8, "%02x%02x%02x ", px[0], px[1], px[2]);
			}
			if (dump)
				OSReport("[probe] present #%u row%02d %s\n", n, j, line);
		}
		drainErrors(); /* probe-only drain 1: after the 16x16 grid read */
		OSReport("[probe] present #%u FBO%u grid nonzero=%u/256 distinct=%u min=%02x,%02x,%02x max=%02x,%02x,%02x\n", n, readFb,
		         nonZero, static_cast<unsigned int>(colours.size()), minC[0], minC[1], minC[2], maxC[0], maxC[1], maxC[2]);
		if (go) {
			OSReport("[grid] present=%u t=%ums distinct=%u nonzero=%u programs_linked=%u draws=%u\n", n,
			         static_cast<unsigned int>(OSTicksToMilliseconds(OSGetTime())), static_cast<unsigned int>(colours.size()), nonZero,
			         s_linkedOk.load(), s_draws.load());
			if (colours.size() > 1 && s_rowDumps < 20) {
				++s_rowDumps;
				const int rows[3] = {0, 8, 15};
				for (int r : rows) {
					const int y = y0 + (hgt - 1) * r / 15;
					glReadPixels(x0, y, w, 1, GL_RGBA, GL_UNSIGNED_BYTE, row.data());
					char line[16 * 9 + 1] = {0};
					for (int i = 0; i < 16; ++i) {
						const unsigned char *px = &row[static_cast<size_t>((w - 1) * i / 15) * 4];
						snprintf(line + i * 9, 10, "%02x%02x%02x%02x ", px[0], px[1], px[2], px[3]);
					}
					OSReport("[grid] present=%u row%02d %s\n", n, r, line);
				}
			}
			drainErrors(); /* probe-only drain 2: after the 3-row dump */
			static bool s_bigDumped = false;
			if (colours.size() > 1 && !s_bigDumped) {
				s_bigDumped = true;
				for (int j = 0; j < 32; ++j) {
					const int y = y0 + (hgt - 1) * j / 31;
					std::vector<unsigned char> r32(static_cast<size_t>(w) * 4);
					glReadPixels(x0, y, w, 1, GL_RGBA, GL_UNSIGNED_BYTE, r32.data());
					char l32[32 * 9 + 1] = {0};
					for (int i = 0; i < 32; ++i) {
						const unsigned char *px = &r32[static_cast<size_t>((w - 1) * i / 31) * 4];
						snprintf(l32 + i * 9, 10, "%02x%02x%02x%02x ", px[0], px[1], px[2], px[3]);
					}
					OSReport("[grid32] present=%u row%02d %s\n", n, j, l32);
				}
				drainErrors(); /* probe-only drain 3: after the 32x32 dump */
			}
		}
	}

	void onBlitBefore(unsigned int readFb, unsigned int drawFb, int srcX0, int srcY0, int srcX1, int srcY1,
	                  int dstX0, int dstY0, int dstX1, int dstY1, unsigned int mask, unsigned int filter)
	{
		if (s_blitFailures >= 10 || s_blitReadbacks >= 10)
			return;
		++s_blitReadbacks;
		GLint vp[4] = {0, 0, 0, 0}, sc[4] = {0, 0, 0, 0};
		glGetIntegerv(GL_VIEWPORT, vp);
		glGetIntegerv(GL_SCISSOR_BOX, sc);
		OSReport("[probe] blit dlist_n=%u read=%u draw=%u src=%d,%d,%d,%d dst=%d,%d,%d,%d mask=0x%x filter=0x%x vp=%d,%d,%d,%d scissor=%d,%d,%d,%d\n",
		         s_dlist.load(), readFb, drawFb, srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX1, dstY1, mask, filter,
		         vp[0], vp[1], vp[2], vp[3], sc[0], sc[1], sc[2], sc[3]);
		/* Attachments are queried while the framebuffers are bound (the read one is bound below). */
		glBindFramebuffer(GL_READ_FRAMEBUFFER, readFb);
		logBlitAttachments(GL_READ_FRAMEBUFFER, "read", readFb);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, readFb);
		if (readFb != 0) {
			const int xs[3] = {srcX0, (srcX0 + srcX1) / 2, srcX1 - 1};
			const int ys[3] = {srcY0, (srcY0 + srcY1) / 2, srcY1 - 1};
			for (int j = 0; j < 3; ++j)
				for (int i = 0; i < 3; ++i) {
					unsigned char px[4] = {0, 0, 0, 0};
					glReadPixels(xs[i], ys[j], 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
					OSReport("[probe] read fb=%u px(%d,%d)=%u,%u,%u,%u\n", readFb, xs[i], ys[j], px[0], px[1], px[2], px[3]);
				}
		}
		logBlitAttachments(GL_DRAW_FRAMEBUFFER, "draw", drawFb);
		/* Restore the bindings the blit expects (the readback must not leave READ on the default framebuffer). */
		glBindFramebuffer(GL_READ_FRAMEBUFFER, readFb);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFb);
	}

	/* After glBlitFramebuffer: the first error of the call, with the parameters logged before it. */
	unsigned int onBlitAfter(unsigned int readFb, unsigned int drawFb, int dstX0, int dstY0, int dstX1, int dstY1)
	{
		const GLenum err = ptrGetError();
		if (err != GL_NO_ERROR) {
			const unsigned int n = s_blitFailures++;
			if (n < 10)
				OSReport("[probe] glBlitFramebuffer FAILED 0x%x read=%u draw=%u (dlist_n=%u)\n",
				         static_cast<unsigned int>(err), readFb, drawFb, s_dlist.load());
		}
		if (drawFb == 0) {
			/* Default framebuffer over the blit destination right after the present: did the copy land? */
			static std::atomic<unsigned int> s_after{0};
			const unsigned int n = s_after.fetch_add(1);
			if (n < 3 || n % 120 == 0) {
				const int x0 = dstX0 < dstX1 ? dstX0 : dstX1, x1 = dstX0 < dstX1 ? dstX1 : dstX0;
				const int y0 = dstY0 < dstY1 ? dstY0 : dstY1, y1 = dstY0 < dstY1 ? dstY1 : dstY0;
				unsigned int nonZero = 0, maxChannel = 0;
				gridCount(0, x0, y0, x1, y1, &nonZero, &maxChannel);
				OSReport("[probe] after present #%u default fb dst grid nonzero=%u/256 max_channel=%u\n", n, nonZero, maxChannel);
				glBindFramebuffer(GL_READ_FRAMEBUFFER, readFb);
			}
		}
		return static_cast<unsigned int>(err);
	}
	/* Marker file on the SD card: when present, the first 60 present copies are preceded by a known 4-quadrant fill of
	 * the source FBO (lower-left red, lower-right green, upper-left blue, upper-right white). */
	static bool selfTestRequested()
	{
		static const bool requested = [] {
			FILE *f = std::fopen("/vol/external01/wiiu/apps/RMG/present_selftest", "rb");
			if (f) std::fclose(f);
			return f != nullptr;
		}();
		return requested;
	}

	static void selfTestFill(unsigned int fbo, int x0, int y0, int x1, int y1)
	{
		const int mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
		GLint readWas = 0, drawWas = 0, drawBufWas = 0, scissorWas[4] = {0, 0, 0, 0};
		GLboolean scissorOn = GL_FALSE, maskWas[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
		GLfloat clearWas[4] = {0, 0, 0, 0};
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		glGetIntegerv(GL_DRAW_BUFFER, &drawBufWas);
		glGetIntegerv(GL_SCISSOR_BOX, scissorWas);
		scissorOn = glIsEnabled(GL_SCISSOR_TEST);
		glGetBooleanv(GL_COLOR_WRITEMASK, maskWas);
		glGetFloatv(GL_COLOR_CLEAR_VALUE, clearWas);

		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		GLint attachment = 0;
		glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
		                                      GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &attachment);
		OSReport("[probe] selftest fill readFb=%u attachment=%d\n", fbo, attachment);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glDrawBuffer(GL_COLOR_ATTACHMENT0);
		glEnable(GL_SCISSOR_TEST);
		const int quads[4][4] = {{x0, y0, mx, my}, {mx, y0, x1, my}, {x0, my, mx, y1}, {mx, my, x1, y1}};
		const GLfloat colours[4][4] = {{1, 0, 0, 1}, {0, 1, 0, 1}, {0, 0, 1, 1}, {1, 1, 1, 1}};
		for (int q = 0; q < 4; ++q) {
			glScissor(quads[q][0], quads[q][1], quads[q][2] - quads[q][0], quads[q][3] - quads[q][1]);
			glClearColor(colours[q][0], colours[q][1], colours[q][2], colours[q][3]);
			glClear(GL_COLOR_BUFFER_BIT);
		}

		/* Restore everything the fill touched. */
		glClearColor(clearWas[0], clearWas[1], clearWas[2], clearWas[3]);
		glScissor(scissorWas[0], scissorWas[1], scissorWas[2], scissorWas[3]);
		if (!scissorOn) glDisable(GL_SCISSOR_TEST);
		glColorMask(maskWas[0], maskWas[1], maskWas[2], maskWas[3]);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
		glDrawBuffer(static_cast<GLenum>(drawBufWas));
	}

	/* Upload check, once, with the self test marker: a 64x64 RGBA8 gradient (r=4x, g=4y, b=128, a=255) is uploaded with
	 * glTexImage2D, then read back through a scratch FBO (no sampling involved). Prints the corner texels in and out. */
	static GLuint s_gradientTex = 0;

	static void textureUploadSelfTest()
	{
		const int w = 64, h = 64;
		std::vector<unsigned char> src(static_cast<size_t>(w) * h * 4);
		for (int y = 0; y < h; ++y)
			for (int x = 0; x < w; ++x) {
				unsigned char *p = &src[(static_cast<size_t>(y) * w + x) * 4];
				p[0] = static_cast<unsigned char>(x * 4);
				p[1] = static_cast<unsigned char>(y * 4);
				p[2] = 128;
				p[3] = 255;
			}
		GLint readWas = 0, drawWas = 0, texWas = 0;
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &texWas);
		GLuint tex = 0, fbo = 0;
		glGenTextures(1, &tex);
		glBindTexture(GL_TEXTURE_2D, tex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, src.data());
		glGenFramebuffers(1, &fbo);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
		std::vector<unsigned char> out(static_cast<size_t>(w) * h * 4, 0);
		glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
		const int corners[4][2] = {{0, 0}, {w - 1, 0}, {0, h - 1}, {w - 1, h - 1}};
		for (int i = 0; i < 4; ++i) {
			const size_t at = (static_cast<size_t>(corners[i][1]) * w + corners[i][0]) * 4;
			OSReport("[probe] upload RGBA8 texel (%d,%d) in=%02x%02x%02x%02x out=%02x%02x%02x%02x\n",
			         corners[i][0], corners[i][1], src[at], src[at + 1], src[at + 2], src[at + 3],
			         out[at], out[at + 1], out[at + 2], out[at + 3]);
		}
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glDeleteFramebuffers(1, &fbo);
		s_gradientTex = tex; /* kept for the raw sampling test */
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texWas));
	}

	/* Experiment H (marker present_selftest2): solid colour quads drawn with a plain shader into the FBO, not glClear. */
	static bool selfTest2Requested()
	{
		static const bool requested = [] {
			FILE *f = std::fopen("/vol/external01/wiiu/apps/RMG/present_selftest2", "rb");
			if (f) std::fclose(f);
			return f != nullptr;
		}();
		return requested;
	}


	/* Fills the quadrants of fbo over x0..x1, y0..y1: lower-left blue, lower-right green, upper-left red, upper-right white.
	 * Solid colour triangles with a plain shader (no glClear). Logs one CPU readback pixel per quadrant after the fill. */
	static void plainFillQuadrants(unsigned int fbo, int x0, int y0, int x1, int y1)
	{
		static GLuint s_fillProg = 0, s_vbo = 0, s_vao = 0;
		if (s_fillProg == 0) {
			s_fillProg = compileRawProgram("uniform vec4 uColor;\nout vec4 fragColor;\nvoid main() { fragColor = uColor; }\n");
			glGenVertexArrays(1, &s_vao);
			glBindVertexArray(s_vao);
			glGenBuffers(1, &s_vbo);
			glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
			const float tri[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
			glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
			glEnableVertexAttribArray(0);
			glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
		}
		if (s_fillProg == 0)
			return;
		GLint readWas = 0, drawWas = 0, progWas = 0, vaoWas = 0, viewWas[4] = {0, 0, 0, 0};
		const GLboolean scissorWas = glIsEnabled(GL_SCISSOR_TEST);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		glGetIntegerv(GL_CURRENT_PROGRAM, &progWas);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vaoWas);
		glGetIntegerv(GL_VIEWPORT, viewWas);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glBindVertexArray(s_vao);
		glUseProgram(s_fillProg);
		const GLint uColor = glGetUniformLocation(s_fillProg, "uColor");
		const int mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
		const int quad[4][4] = {{x0, y0, mx, my}, {mx, y0, x1, my}, {x0, my, mx, y1}, {mx, my, x1, y1}};
		const float colour[4][4] = {{0, 0, 1, 1}, {0, 1, 0, 1}, {1, 0, 0, 1}, {1, 1, 1, 1}};
		/* Pass 0: viewport only (scissor off). Pass 1: scissor only (viewport covers the whole content rect). */
		for (int pass = 0; pass < 2; ++pass) {
			for (int q = 0; q < 4; ++q) {
				if (pass == 0) {
					glDisable(GL_SCISSOR_TEST);
					glViewport(quad[q][0], quad[q][1], quad[q][2] - quad[q][0], quad[q][3] - quad[q][1]);
				} else {
					GLint box[4] = {0, 0, 0, 0};
					glViewport(x0, y0, x1 - x0, y1 - y0);
					glEnable(GL_SCISSOR_TEST);
					glScissor(quad[q][0], quad[q][1], quad[q][2] - quad[q][0], quad[q][3] - quad[q][1]);
					glGetIntegerv(GL_SCISSOR_BOX, box);
				}
				GLint vp[4] = {0, 0, 0, 0}, box[4] = {0, 0, 0, 0};
				glGetIntegerv(GL_VIEWPORT, vp);
				glGetIntegerv(GL_SCISSOR_BOX, box);
				OSReport("[probe] H pass%d q%d state viewport=%d,%d,%d,%d scissor_on=%d box=%d,%d,%d,%d\n", pass, q,
				         vp[0], vp[1], vp[2], vp[3], static_cast<int>(glIsEnabled(GL_SCISSOR_TEST)), box[0], box[1], box[2], box[3]);
				glUniform4f(uColor, colour[q][0], colour[q][1], colour[q][2], colour[q][3]);
				glDrawArrays(GL_TRIANGLES, 0, 3);
			}
			for (int q = 0; q < 4; ++q) {
				unsigned char px[4] = {0, 0, 0, 0};
				const int px_x = quad[q][0] + (quad[q][2] - quad[q][0]) / 2, px_y = quad[q][1] + (quad[q][3] - quad[q][1]) / 2;
				glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
				glReadPixels(px_x, px_y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
				OSReport("[probe] H pass%d fill q%d expect=%02x%02x%02x%02x read=%02x%02x%02x%02x at %d,%d\n", pass, q,
				         static_cast<unsigned int>(colour[q][0] * 255), static_cast<unsigned int>(colour[q][1] * 255),
				         static_cast<unsigned int>(colour[q][2] * 255), static_cast<unsigned int>(colour[q][3] * 255),
				         px[0], px[1], px[2], px[3], px_x, px_y);
			}
			glDisable(GL_SCISSOR_TEST);
		}
		glViewport(viewWas[0], viewWas[1], viewWas[2], viewWas[3]);
		if (scissorWas) glEnable(GL_SCISSOR_TEST);
		glUseProgram(static_cast<GLuint>(progWas));
		glBindVertexArray(static_cast<GLuint>(vaoWas));
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
	}

	/* Marker present_tex: samples a texture with a plain shader into a 100x100 scratch target and reads the centre texel.
	 * Also uploads synthetic green textures of several sizes and formats and reads them back the same way. */
	static bool texRequested()
	{
		static const bool requested = [] {
			FILE *f = std::fopen("/vol/external01/wiiu/apps/RMG/present_tex", "rb");
			if (f) std::fclose(f);
			return f != nullptr;
		}();
		return requested;
	}

	/* Probe VAO and VBO (fullscreen triangle), created once. */
	static GLuint probeVao()
	{
		static GLuint s_vbo = 0, s_vao = 0;
		if (s_vao == 0) {
			glGenVertexArrays(1, &s_vao);
			glBindVertexArray(s_vao);
			glGenBuffers(1, &s_vbo);
			glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
			const float tri[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
			glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
			glEnableVertexAttribArray(0);
			glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
		}
		return s_vao;
	}

	static void readCentre(GLuint fbo, unsigned char out[4])
	{
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
		glReadPixels(50, 50, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
	}

	/* Clears fbo to opaque blue (glClear, colour mask on, scissor off), then draws tex with prog into the 100x100 box at the
	 * origin of fbo, and reads the centre texel before and after the draw. Logs the GL errors and the FBO status. */
	static void sampleTextureProbe(GLuint prog, GLuint tex, const char *tag, GLuint fbo, int fboW, int fboH)
	{
		for (int bound_ = 0; bound_ < 64 && glGetError() != GL_NO_ERROR; ++bound_) {
		}
		GLint readWas = 0, drawWas = 0, progWas = 0, vaoWas = 0, texWas = 0, viewWas[4] = {0, 0, 0, 0};
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		glGetIntegerv(GL_CURRENT_PROGRAM, &progWas);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vaoWas);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &texWas);
		glGetIntegerv(GL_VIEWPORT, viewWas);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glDisable(GL_STENCIL_TEST);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		unsigned char before[4] = {0, 0, 0, 0}, after[4] = {0, 0, 0, 0};
		readCentre(fbo, before);
		const GLenum errClear = glGetError();
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glEnable(GL_SCISSOR_TEST);
		glScissor(0, 0, 100, 100);
		glViewport(0, 0, fboW, fboH);
		glBindVertexArray(probeVao());
		glUseProgram(prog);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, tex);
		glUniform1i(glGetUniformLocation(prog, "uTex"), 0);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		const GLenum errDraw = glGetError();
		readCentre(fbo, after);
		const GLenum errRead = glGetError();
		GLint w = 0, h = 0, internal = 0;
		glBindTexture(GL_TEXTURE_2D, tex);
		glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
		glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
		glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &internal);
		OSReport("[probe] tex %s name=%u size=%dx%d internal=0x%x before=%02x%02x%02x%02x after=%02x%02x%02x%02x status=0x%x err=0x%x/0x%x/0x%x\n",
		         tag, tex, w, h, static_cast<unsigned int>(internal), before[0], before[1], before[2], before[3], after[0], after[1],
		         after[2], after[3], static_cast<unsigned int>(status), static_cast<unsigned int>(errClear),
		         static_cast<unsigned int>(errDraw), static_cast<unsigned int>(errRead));
		glDisable(GL_SCISSOR_TEST);
		glViewport(viewWas[0], viewWas[1], viewWas[2], viewWas[3]);
		glUseProgram(static_cast<GLuint>(progWas));
		glBindVertexArray(static_cast<GLuint>(vaoWas));
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texWas));
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
	}

	/* Control: the gradient drawn into the default framebuffer, bottom-left 200x200 of the TV (as in run I, which worked). */
	static void defaultControl(GLuint prog, GLuint tex)
	{
		GLint drawWas = 0, progWas = 0, vaoWas = 0, texWas = 0, viewWas[4] = {0, 0, 0, 0};
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		glGetIntegerv(GL_CURRENT_PROGRAM, &progWas);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vaoWas);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &texWas);
		glGetIntegerv(GL_VIEWPORT, viewWas);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glViewport(0, 0, 200, 200);
		glBindVertexArray(probeVao());
		glUseProgram(prog);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, tex);
		glUniform1i(glGetUniformLocation(prog, "uTex"), 0);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		const GLenum err = glGetError();
		OSReport("[probe] control gradient -> default framebuffer bottom-left 200x200 err=0x%x\n", static_cast<unsigned int>(err));
		glViewport(viewWas[0], viewWas[1], viewWas[2], viewWas[3]);
		glUseProgram(static_cast<GLuint>(progWas));
		glBindVertexArray(static_cast<GLuint>(vaoWas));
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texWas));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
	}

	static void textureSizeTests(GLuint sampler, GLuint fbo, int fboW, int fboH)
	{
		const int sizes[5] = {2, 4, 8, 16, 32};
		for (int i = 0; i < 5; ++i) {
			const int n = sizes[i];
			std::vector<unsigned char> green(static_cast<size_t>(n) * n * 4);
			for (size_t p = 0; p < green.size(); p += 4) {
				green[p] = 0;
				green[p + 1] = 255;
				green[p + 2] = 0;
				green[p + 3] = 255;
			}
			GLuint t = 0;
			glGenTextures(1, &t);
			glBindTexture(GL_TEXTURE_2D, t);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, n, n, 0, GL_RGBA, GL_UNSIGNED_BYTE, green.data());
			char tag[32];
			snprintf(tag, sizeof(tag), "synth-rgba8-%d", n);
			sampleTextureProbe(sampler, t, tag, fbo, fboW, fboH);
			glDeleteTextures(1, &t);
		}
		/* RGB5_A1 16x16, green (5551 word 0x07C1), upload with data and as NULL then SubImage. */
		std::vector<unsigned short> g5(16 * 16, 0x07C1);
		GLuint a = 0, b = 0;
		glGenTextures(1, &a);
		glBindTexture(GL_TEXTURE_2D, a);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB5_A1, 16, 16, 0, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, g5.data());
		sampleTextureProbe(sampler, a, "synth-rgb5a1-16-data", fbo, fboW, fboH);
		glGenTextures(1, &b);
		glBindTexture(GL_TEXTURE_2D, b);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB5_A1, 16, 16, 0, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, nullptr);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 16, 16, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, g5.data());
		sampleTextureProbe(sampler, b, "synth-rgb5a1-16-subimage", fbo, fboW, fboH);
		glDeleteTextures(1, &a);
		glDeleteTextures(1, &b);
	}

	static void textureProbe(GLuint dummyOrNull, GLuint gradient, GLuint fbo, int fboW, int fboH)
	{
		GLuint prog = compileRawProgram("uniform sampler2D uTex;\nin vec2 vUV;\nout vec4 fragColor;\nvoid main() { fragColor = texture(uTex, vUV); }\n");
		if (prog == 0)
			return;
		/* The vertex shader of the raw programs is in compileRawProgram; the sampling programs use the same. */
		if (dummyOrNull != 0)
			sampleTextureProbe(prog, dummyOrNull, "bound-tex", fbo, fboW, fboH);
		if (gradient != 0)
			sampleTextureProbe(prog, gradient, "gradient", fbo, fboW, fboH);
		if (gradient != 0)
			defaultControl(prog, gradient);
		textureSizeTests(prog, fbo, fboW, fboH);
		glDeleteProgram(prog);
	}

	/* Marker present_uni: uniform isolation test. A vertex-stage uniform and a fragment-stage uniform (set with glUniform4f to
	 * known colours) are drawn into the FBO and read back. The same with lowp declarations and an extra vec2 uniform before. */
	static GLuint linkProgram(const char *tag, const char *vsSrc, const char *fsSrc, GLuint attrLoc0, const char *attr0, GLuint attrLoc1 = 0xffffffffu, const char *attr1 = nullptr)
	{
		GLuint vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER), prog = glCreateProgram();
		glShaderSource(vs, 1, &vsSrc, nullptr);
		glCompileShader(vs);
		glShaderSource(fs, 1, &fsSrc, nullptr);
		glCompileShader(fs);
		char log[512] = {0};
		GLint ok = 0;
		glGetShaderiv(vs, GL_COMPILE_STATUS, &ok);
		if (!ok) { glGetShaderInfoLog(vs, sizeof(log), nullptr, log); OSReport("[probe] case %s VS compile: %s\n", tag, log); }
		glGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
		if (!ok) { glGetShaderInfoLog(fs, sizeof(log), nullptr, log); OSReport("[probe] case %s FS compile: %s\n", tag, log); }
		glAttachShader(prog, vs);
		glAttachShader(prog, fs);
		glBindAttribLocation(prog, attrLoc0, attr0);
		if (attr1 != nullptr)
			glBindAttribLocation(prog, attrLoc1, attr1);
		glLinkProgram(prog);
		GLint linked = 0;
		glGetProgramiv(prog, GL_LINK_STATUS, &linked);
		glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
		OSReport("[probe] case %s link=%d log=%s\n", tag, linked, log);
		glDeleteShader(vs);
		glDeleteShader(fs);
		if (!linked) {
			glDeleteProgram(prog);
			return 0;
		}
		return prog;
	}

	/* One case: FBO2 cleared to a yellow sentinel (ffff00ff), then the program drawn into a 100x100 scissor box at the
	 * origin, with the viewport covering FBO2. Reads the centre texel before and after, and the GL errors and status. */
	static void uniformCase(const char *tag, GLuint prog, GLuint fbo, int fboW, int fboH, void (*setUniforms)(GLuint))
	{
		static GLuint s_vbo = 0, s_vao = 0;
		if (s_vao == 0) {
			glGenVertexArrays(1, &s_vao);
			glGenBuffers(1, &s_vbo);
		}
		for (int bound_ = 0; bound_ < 64 && glGetError() != GL_NO_ERROR; ++bound_) {
		}
		GLint readWas = 0, drawWas = 0, progWas = 0, vaoWas = 0, viewWas[4] = {0, 0, 0, 0};
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		glGetIntegerv(GL_CURRENT_PROGRAM, &progWas);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vaoWas);
		glGetIntegerv(GL_VIEWPORT, viewWas);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glDisable(GL_STENCIL_TEST);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glClearColor(1.0f, 1.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		unsigned char before[4] = {0, 0, 0, 0}, after[4] = {0, 0, 0, 0};
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
		glReadPixels(50, 50, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, before);
		const GLenum errClear = glGetError();
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		if (std::strncmp(tag, "N1", 2) == 0)
			glDisable(GL_SCISSOR_TEST);
		else {
			glEnable(GL_SCISSOR_TEST);
			glScissor(0, 0, 100, 100);
		}
		glViewport(0, 0, fboW, fboH);
		glUseProgram(prog);
		glBindVertexArray(s_vao);
		setUniforms(prog);
		if (std::strncmp(tag, "N0", 2) != 0)
			glDrawArrays(GL_TRIANGLES, 0, 3);
		const GLenum errDraw = glGetError();
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
		glReadPixels(50, 50, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, after);
		const GLenum errRead = glGetError();
		OSReport("[probe] uni %s status=0x%x before=%02x%02x%02x%02x after=%02x%02x%02x%02x err=0x%x/0x%x/0x%x\n", tag,
		         static_cast<unsigned int>(status), before[0], before[1], before[2], before[3], after[0], after[1], after[2], after[3],
		         static_cast<unsigned int>(errClear), static_cast<unsigned int>(errDraw), static_cast<unsigned int>(errRead));
		glDisable(GL_SCISSOR_TEST);
		glViewport(viewWas[0], viewWas[1], viewWas[2], viewWas[3]);
		glUseProgram(static_cast<GLuint>(progWas));
		glBindVertexArray(static_cast<GLuint>(vaoWas));
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
	}

	static void setFsGreen(GLuint prog) { glUniform4f(glGetUniformLocation(prog, "uFsColor"), 0.0f, 1.0f, 0.0f, 1.0f); }
	static void setVsBlue(GLuint prog)
	{
		const GLfloat v[4] = {0.0f, 0.0f, 1.0f, 1.0f};
		glUniform4fv(glGetUniformLocation(prog, "uVsColor"), 1, v);
	}
	static void setRect(GLuint prog)
	{
		const GLfloat c[4] = {0.0f, 0.0f, 1.0f, 1.0f};
		const GLfloat o[2] = {0.5f, 0.5f};
		glUniform4fv(glGetUniformLocation(prog, "uRectColor"), 1, c);
		glUniform2fv(glGetUniformLocation(prog, "uVertexOffset"), 1, o);
	}

	/* Resets the GL state a previous draw could leave behind, then dumps the values the harness relies on. */
	static void resetDrawState(void)
	{
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_COLOR_LOGIC_OP);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_STENCIL_TEST);
		glDisable(GL_CULL_FACE);
		glDisable(GL_RASTERIZER_DISCARD);
		glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
		glDisable(GL_SAMPLE_COVERAGE);
		glDisable(GL_POLYGON_OFFSET_FILL);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glDepthMask(GL_TRUE);
		glDepthFunc(GL_LESS);
	}

	static void dumpGlState(const char *tag)
	{
		GLboolean mask[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE}, dmask = GL_TRUE;
		GLint readFb = 0, drawFb = 0, drawBuf0 = 0, readBuf = 0, depthFunc = 0;
		glGetBooleanv(GL_COLOR_WRITEMASK, mask);
		glGetBooleanv(GL_DEPTH_WRITEMASK, &dmask);
		glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFb);
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFb);
		glGetIntegerv(GL_DRAW_BUFFER0, &drawBuf0);
		glGetIntegerv(GL_READ_BUFFER, &readBuf);
		OSReport("[probe] state %s mask=%d%d%d%d dmask=%d dfunc=0x%x blend=%d logicop=%d depth=%d stencil=%d cull=%d rdiscard=%d a2c=%d cov=%d dither=%d polyoff=%d drawbuf0=0x%x readbuf=0x%x readFb=%d drawFb=%d\n",
		         tag, mask[0], mask[1], mask[2], mask[3], dmask, static_cast<unsigned int>(depthFunc),
		         static_cast<int>(glIsEnabled(GL_BLEND)), static_cast<int>(glIsEnabled(GL_COLOR_LOGIC_OP)),
		         static_cast<int>(glIsEnabled(GL_DEPTH_TEST)), static_cast<int>(glIsEnabled(GL_STENCIL_TEST)),
		         static_cast<int>(glIsEnabled(GL_CULL_FACE)), static_cast<int>(glIsEnabled(GL_RASTERIZER_DISCARD)),
		         static_cast<int>(glIsEnabled(GL_SAMPLE_ALPHA_TO_COVERAGE)), static_cast<int>(glIsEnabled(GL_SAMPLE_COVERAGE)),
		         static_cast<int>(glIsEnabled(GL_DITHER)), static_cast<int>(glIsEnabled(GL_POLYGON_OFFSET_FILL)),
		         static_cast<unsigned int>(drawBuf0), static_cast<unsigned int>(readBuf), readFb, drawFb);
	}

	/* Probe-only toggles: present marker files M1..M4 (see the call sites). */
	bool markerOn(const char *name)
	{
		const std::string path = std::string("/vol/external01/wiiu/apps/RMG/") + name;
		FILE *f = std::fopen(path.c_str(), "rb");
		if (f)
			std::fclose(f);
		return f != nullptr;
	}

	static const char *attTypeName(GLint t)
	{
		return t == GL_TEXTURE ? "texture" : t == GL_RENDERBUFFER ? "renderbuffer" : t == GL_NONE ? "none" : "other";
	}

	/* Dumps the colour, depth and stencil attachments of fbo: type, object, internal format, size, samples, texture parameters,
	 * and the framebuffer status. Restores the bindings it changes. */
	void dumpFboAttachments(unsigned int fbo, const char *tag)
	{
		GLint readWas = 0, drawWas = 0, texWas = 0;
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &texWas);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
		const GLenum atts[3] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT, GL_STENCIL_ATTACHMENT};
		const char *names[3] = {"colour", "depth", "stencil"};
		OSReport("[probe] fbo %s id=%u status=0x%x\n", tag, fbo, static_cast<unsigned int>(status));
		for (int i = 0; i < 3; ++i) {
			GLint type = 0, obj = 0, level = 0;
			glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, atts[i], GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
			glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, atts[i], GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &obj);
			glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, atts[i], GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL, &level);
			if (type == GL_NONE) {
				OSReport("[probe]   %s: none\n", names[i]);
				continue;
			}
			GLint ifmt = 0, w = 0, h = 0, samples = 0;
			if (type == GL_RENDERBUFFER) {
				glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(obj));
				glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_INTERNAL_FORMAT, &ifmt);
				glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &w);
				glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &h);
				glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &samples);
				OSReport("[probe]   %s: %s name=%d internal=0x%x size=%dx%d samples=%d\n", names[i], attTypeName(type), obj,
				         static_cast<unsigned int>(ifmt), w, h, samples);
			} else {
				glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(obj));
				glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_INTERNAL_FORMAT, &ifmt);
				glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_WIDTH, &w);
				glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_HEIGHT, &h);
				GLint minF = 0, magF = 0, wrapS = 0, wrapT = 0, base = 0, maxL = 0, immut = 0;
				glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minF);
				glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &magF);
				glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrapS);
				glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &wrapT);
				glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, &base);
				glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, &maxL);
				glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_IMMUTABLE_FORMAT, &immut);
				OSReport("[probe]   %s: %s name=%d internal=0x%x size=%dx%d level=%d min=0x%x mag=0x%x wrap=0x%x,0x%x base=%d max=%d immutable=%d\n",
				         names[i], attTypeName(type), obj, static_cast<unsigned int>(ifmt), w, h, level, minF, magF, wrapS, wrapT, base,
				         maxL, immut);
			}
		}
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texWas));
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
	}

	/* B6: a fresh FBO built like FBO2: same colour internal format and size, depth (or stencil) attachment of the same kind and
	 * internal format (texture or renderbuffer). Sentinel, then the constant green shader over the whole target, then the centre. */
	void onFboCloneCase(unsigned int fbo, unsigned int w, unsigned int h)
	{
		GLint colType = 0, colName = 0, colLevel = 0, colFmt = 0, depType = 0, depName = 0, depFmt = 0;
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &colType);
		glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &colName);
		glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL, &colLevel);
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(colName));
		glGetTexLevelParameteriv(GL_TEXTURE_2D, colLevel, GL_TEXTURE_INTERNAL_FORMAT, &colFmt);
		glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &depType);
		glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &depName);
		if (depType == GL_RENDERBUFFER) {
			glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(depName));
			glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_INTERNAL_FORMAT, &depFmt);
		} else if (depType == GL_TEXTURE) {
			glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(depName));
			glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &depFmt);
		}
		GLuint tex = 0, rb = 0, fb = 0;
		glGenTextures(1, &tex);
		glBindTexture(GL_TEXTURE_2D, tex);
		glTexImage2D(GL_TEXTURE_2D, 0, colFmt, static_cast<GLsizei>(w), static_cast<GLsizei>(h), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glGenFramebuffers(1, &fb);
		glBindFramebuffer(GL_FRAMEBUFFER, fb);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
		if (depType == GL_RENDERBUFFER && depFmt != 0) {
			glGenRenderbuffers(1, &rb);
			glBindRenderbuffer(GL_RENDERBUFFER, rb);
			glRenderbufferStorage(GL_RENDERBUFFER, static_cast<GLenum>(depFmt), static_cast<GLsizei>(w), static_cast<GLsizei>(h));
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb);
		} else if (depType == GL_TEXTURE && depFmt != 0) {
			GLuint dtex = 0;
			glGenTextures(1, &dtex);
			glBindTexture(GL_TEXTURE_2D, dtex);
			glTexImage2D(GL_TEXTURE_2D, 0, depFmt, static_cast<GLsizei>(w), static_cast<GLsizei>(h), 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, dtex, 0);
		}
		const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
		const char *vsB = "in vec2 aPos;\nvoid main() { gl_Position = vec4(aPos, 0.0, 1.0); }\n";
		const char *fsB = "uniform vec4 uColor;\nout vec4 fragColor;\nvoid main() { fragColor = uColor; }\n";
		GLuint prog = linkProgram("B6-prog", vsB, fsB, 0, "aPos");
		resetDrawState();
		glClearColor(1.0f, 1.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		unsigned char before[4] = {0, 0, 0, 0}, after[4] = {0, 0, 0, 0};
		glReadPixels(static_cast<GLint>(w / 2), static_cast<GLint>(h / 2), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, before);
		if (prog != 0) {
			const float tri[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
			GLuint vao = 0, vbo = 0;
			glGenVertexArrays(1, &vao);
			glBindVertexArray(vao);
			glGenBuffers(1, &vbo);
			glBindBuffer(GL_ARRAY_BUFFER, vbo);
			glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
			glEnableVertexAttribArray(0);
			glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
			glViewport(0, 0, static_cast<GLsizei>(w), static_cast<GLsizei>(h));
			glUseProgram(prog);
			glUniform4f(glGetUniformLocation(prog, "uColor"), 0.0f, 1.0f, 0.0f, 1.0f);
			glDrawArrays(GL_TRIANGLES, 0, 3);
			glDeleteBuffers(1, &vbo);
			glDeleteVertexArrays(1, &vao);
			glDeleteProgram(prog);
		}
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fb);
		glReadPixels(static_cast<GLint>(w / 2), static_cast<GLint>(h / 2), 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, after);
		OSReport("[probe] B6 clone of fbo %u: colour internal=0x%x depth type=%s internal=0x%x status=0x%x before=%02x%02x%02x%02x after=%02x%02x%02x%02x\n",
		         fbo, static_cast<unsigned int>(colFmt), attTypeName(depType), static_cast<unsigned int>(depFmt),
		         static_cast<unsigned int>(status), before[0], before[1], before[2], before[3], after[0], after[1], after[2], after[3]);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glDeleteFramebuffers(1, &fb);
		if (rb != 0)
			glDeleteRenderbuffers(1, &rb);
		glDeleteTextures(1, &tex);
	}

	/* Swap bisect. Draws the constant green shader into fbo after the sentinel clear; reads the centre before and after. */
	static void swapDraw(const char *tag, GLuint fbo, int w, int h)
	{
		for (int bound_ = 0; bound_ < 64 && glGetError() != GL_NO_ERROR; ++bound_) {
		}
		const char *vsB = "in vec2 aPos;\nvoid main() { gl_Position = vec4(aPos, 0.0, 1.0); }\n";
		const char *fsB = "uniform vec4 uColor;\nout vec4 fragColor;\nvoid main() { fragColor = uColor; }\n";
		GLuint prog = linkProgram("swap-prog", vsB, fsB, 0, "aPos");
		resetDrawState();
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
		glClearColor(1.0f, 1.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		unsigned char before[4] = {0, 0, 0, 0}, after[4] = {0, 0, 0, 0};
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
		glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, before);
		const GLenum errClear = glGetError();
		if (prog != 0) {
			const float tri[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
			GLuint vao = 0, vbo = 0;
			glGenVertexArrays(1, &vao);
			glBindVertexArray(vao);
			glGenBuffers(1, &vbo);
			glBindBuffer(GL_ARRAY_BUFFER, vbo);
			glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
			glEnableVertexAttribArray(0);
			glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
			glBindFramebuffer(GL_FRAMEBUFFER, fbo);
			glViewport(0, 0, w, h);
			glUseProgram(prog);
			glUniform4f(glGetUniformLocation(prog, "uColor"), 0.0f, 1.0f, 0.0f, 1.0f);
			glDrawArrays(GL_TRIANGLES, 0, 3);
			glDeleteBuffers(1, &vbo);
			glDeleteVertexArrays(1, &vao);
			glDeleteProgram(prog);
		}
		const GLenum errDraw = glGetError();
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
		glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, after);
		const GLenum errRead = glGetError();
		OSReport("[probe] swap %s fbo=%u status=0x%x before=%02x%02x%02x%02x after=%02x%02x%02x%02x err=0x%x/0x%x/0x%x\n", tag, fbo,
		         static_cast<unsigned int>(status), before[0], before[1], before[2], before[3], after[0], after[1], after[2], after[3],
		         static_cast<unsigned int>(errClear), static_cast<unsigned int>(errDraw), static_cast<unsigned int>(errRead));
	}

	static GLuint newColourTex(int w, int h)
	{
		GLuint t = 0;
		glGenTextures(1, &t);
		glBindTexture(GL_TEXTURE_2D, t);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		return t;
	}

	static GLuint newDepthTex(int w, int h)
	{
		GLuint t = 0;
		glGenTextures(1, &t);
		glBindTexture(GL_TEXTURE_2D, t);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, w, h, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		return t;
	}

	/* R1..R4: single parts of resetDrawState applied before the A3 draw (which part of the reset makes FBO2 draw green). */
	static void applyReset(int which)
	{
		if (which == 1) {
			glDepthMask(GL_TRUE);
			glDepthFunc(GL_LESS);
		} else if (which == 2) {
			glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		} else if (which == 3) {
			glDisable(GL_SCISSOR_TEST);
			glDisable(GL_BLEND);
			glDisable(GL_COLOR_LOGIC_OP);
			glDisable(GL_DEPTH_TEST);
			glDisable(GL_STENCIL_TEST);
			glDisable(GL_CULL_FACE);
			glDisable(GL_RASTERIZER_DISCARD);
			glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
			glDisable(GL_SAMPLE_COVERAGE);
			glDisable(GL_POLYGON_OFFSET_FILL);
		} else if (which == 4) {
			glDisable(GL_DITHER);
		}
	}

	/* D1/D2: the attribute width and the scissor, one at a time, with the constant green shader on FBO2. */
	static void attrCase(const char *tag, GLuint fbo, int w, int h, int comps, bool scissor, bool doReset = true)
	{
		for (int bound_ = 0; bound_ < 64 && glGetError() != GL_NO_ERROR; ++bound_) {
		}
		const char *vsV = comps == 4 ? "in vec4 aPos;\nvoid main() { gl_Position = aPos; }\n" : "in vec2 aPos;\nvoid main() { gl_Position = vec4(aPos, 0.0, 1.0); }\n";
		const char *fsV = "uniform vec4 uColor;\nout vec4 fragColor;\nvoid main() { fragColor = uColor; }\n";
		GLuint prog = linkProgram(tag, vsV, fsV, 0, "aPos");
		if (doReset)
			resetDrawState();
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glClearColor(1.0f, 1.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		unsigned char before[4] = {0, 0, 0, 0}, after[4] = {0, 0, 0, 0};
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
		glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, before);
		if (prog != 0) {
			const float tri4[12] = {-1.0f, -1.0f, 0.0f, 1.0f, 3.0f, -1.0f, 0.0f, 1.0f, -1.0f, 3.0f, 0.0f, 1.0f};
			const float tri2[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
			GLuint vao = 0, vbo = 0;
			glGenVertexArrays(1, &vao);
			glBindVertexArray(vao);
			glGenBuffers(1, &vbo);
			glBindBuffer(GL_ARRAY_BUFFER, vbo);
			if (comps == 4) {
				glBufferData(GL_ARRAY_BUFFER, sizeof(tri4), tri4, GL_STATIC_DRAW);
				glEnableVertexAttribArray(0);
				glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
			} else {
				glBufferData(GL_ARRAY_BUFFER, sizeof(tri2), tri2, GL_STATIC_DRAW);
				glEnableVertexAttribArray(0);
				glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
			}
			glBindFramebuffer(GL_FRAMEBUFFER, fbo);
			glViewport(0, 0, w, h);
			if (scissor) {
				glEnable(GL_SCISSOR_TEST);
				glScissor(0, 0, 100, 100);
			}
			glUseProgram(prog);
			glUniform4f(glGetUniformLocation(prog, "uColor"), 0.0f, 1.0f, 0.0f, 1.0f);
			glDrawArrays(GL_TRIANGLES, 0, 3);
			glDisable(GL_SCISSOR_TEST);
			glDeleteBuffers(1, &vbo);
			glDeleteVertexArrays(1, &vao);
			glDeleteProgram(prog);
		}
		const GLenum errDraw = glGetError();
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
		glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, after);
		OSReport("[probe] attr %s comps=%d scissor=%d before=%02x%02x%02x%02x after=%02x%02x%02x%02x err=0x%x\n", tag, comps,
		         scissor ? 1 : 0, before[0], before[1], before[2], before[3], after[0], after[1], after[2], after[3],
		         static_cast<unsigned int>(errDraw));
	}

	/* C1..C6: which object is poisoned. colName/depName are FBO2's own colour and depth textures. */
	static void swapBisect(GLuint fbo, int w, int h)
	{
		GLint colName = 0, depName = 0;
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &colName);
		glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &depName);
		OSReport("[probe] swap FBO2 colour=%d depth=%d\n", colName, depName);
		// C1: fresh FBO with FBO2's textures
		GLuint f1 = 0;
		glGenFramebuffers(1, &f1);
		glBindFramebuffer(GL_FRAMEBUFFER, f1);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, static_cast<GLuint>(colName), 0);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, static_cast<GLuint>(depName), 0);
		swapDraw("C1-fresh-fbo-own-textures", f1, w, h);
		glDeleteFramebuffers(1, &f1);
		// C2: FBO2 object, colour replaced by a fresh texture, depth kept
		GLuint fresh = newColourTex(w, h);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fresh, 0);
		swapDraw("C2-fbo2-fresh-colour", fbo, w, h);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, static_cast<GLuint>(colName), 0);
		glDeleteTextures(1, &fresh);
		// C3: FBO2 object, depth detached
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
		swapDraw("C3-fbo2-no-depth", fbo, w, h);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, static_cast<GLuint>(depName), 0);
		// C4: FBO2 object, both attachments re-attached with the same textures
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, static_cast<GLuint>(colName), 0);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, static_cast<GLuint>(depName), 0);
		swapDraw("C4-fbo2-reattached", fbo, w, h);
		// C5: fresh FBO, fresh colour, FBO2's depth
		GLuint f5 = 0, c5 = newColourTex(w, h);
		glGenFramebuffers(1, &f5);
		glBindFramebuffer(GL_FRAMEBUFFER, f5);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, c5, 0);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, static_cast<GLuint>(depName), 0);
		swapDraw("C5-fresh-colour-fbo2-depth", f5, w, h);
		glDeleteFramebuffers(1, &f5);
		glDeleteTextures(1, &c5);
		// C6: fresh FBO, FBO2's colour, fresh depth
		GLuint f6 = 0, d6 = newDepthTex(w, h);
		glGenFramebuffers(1, &f6);
		glBindFramebuffer(GL_FRAMEBUFFER, f6);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, static_cast<GLuint>(colName), 0);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, d6, 0);
		swapDraw("C6-fbo2-colour-fresh-depth", f6, w, h);
		glDeleteFramebuffers(1, &f6);
		glDeleteTextures(1, &d6);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	}

	/* Real-draw replay (marker present_replay holds the program number, default 11). After the first draw into a non-zero
	 * target with that program, the same draw is replayed under one mutation each (R0..R11), reading the centre texel before
	 * and after. The mutations are restored after each replay. */
	static void snapshotState(const char *tag, GLenum mode, GLint first, GLsizei count)
	{
		GLint vp[4] = {0, 0, 0, 0}, sc[4] = {0, 0, 0, 0}, mask[4] = {0, 0, 0, 0}, prog = 0, vao = 0, abuf = 0, ebuf = 0, rfb = 0, dfb = 0;
		GLint bsrc = 0, bdst = 0, bsa = 0, bda = 0, beq = 0, beqa = 0, dfunc = 0, dmask = 0, draw0 = 0, read = 0, polym[2] = {0, 0};
		glGetIntegerv(GL_VIEWPORT, vp);
		glGetIntegerv(GL_SCISSOR_BOX, sc);
		glGetIntegerv(GL_COLOR_WRITEMASK, mask);
		glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
		glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &abuf);
		glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &ebuf);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &rfb);
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &dfb);
		glGetIntegerv(GL_BLEND_SRC_RGB, &bsrc);
		glGetIntegerv(GL_BLEND_DST_RGB, &bdst);
		glGetIntegerv(GL_BLEND_SRC_ALPHA, &bsa);
		glGetIntegerv(GL_BLEND_DST_ALPHA, &bda);
		glGetIntegerv(GL_BLEND_EQUATION_RGB, &beq);
		glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &beqa);
		glGetIntegerv(GL_DEPTH_FUNC, &dfunc);
		glGetIntegerv(GL_DEPTH_WRITEMASK, &dmask);
		glGetIntegerv(GL_DRAW_BUFFER0, &draw0);
		glGetIntegerv(GL_READ_BUFFER, &read);
		glGetIntegerv(GL_POLYGON_MODE, polym);
		OSReport("[probe] %s state vp=%d,%d,%dx%d scissor=%d box=%d,%d,%dx%d mask=%d%d%d%d blend=%d src=0x%x dst=0x%x srcA=0x%x dstA=0x%x eq=0x%x eqA=0x%x\n",
		         tag, vp[0], vp[1], vp[2], vp[3], static_cast<int>(glIsEnabled(GL_SCISSOR_TEST)), sc[0], sc[1], sc[2], sc[3],
		         mask[0], mask[1], mask[2], mask[3], static_cast<int>(glIsEnabled(GL_BLEND)), static_cast<unsigned int>(bsrc),
		         static_cast<unsigned int>(bdst), static_cast<unsigned int>(bsa), static_cast<unsigned int>(bda),
		         static_cast<unsigned int>(beq), static_cast<unsigned int>(beqa));
		OSReport("[probe] %s state depth=%d dmask=%d dfunc=0x%x stencil=%d cull=%d polymode=0x%x polyoff=%d drawbuf0=0x%x readbuf=0x%x rfb=%d dfb=%d\n",
		         tag, static_cast<int>(glIsEnabled(GL_DEPTH_TEST)), dmask, static_cast<unsigned int>(dfunc),
		         static_cast<int>(glIsEnabled(GL_STENCIL_TEST)), static_cast<int>(glIsEnabled(GL_CULL_FACE)),
		         static_cast<unsigned int>(polym[0]), static_cast<int>(glIsEnabled(GL_POLYGON_OFFSET_FILL)),
		         static_cast<unsigned int>(draw0), static_cast<unsigned int>(read), rfb, dfb);
		OSReport("[probe] %s state prog=%d vao=%d abuf=%d ebuf=%d mode=0x%x first=%d count=%d\n", tag, prog, vao, abuf, ebuf,
		         static_cast<unsigned int>(mode), first, count);
	}

	static void centreOf(GLuint fbo, unsigned char out[4])
	{
		GLint readWas = 0;
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
		glReadPixels(320, 240, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
	}

	static unsigned char s_replayScan[640 * 635 * 4];

	/* Counts non-zero texels of the target and reports the bounding box and the first hit. */
	static void scanTarget(GLuint fbo, char *out, size_t outSize)
	{
		GLint readWas = 0;
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
		glReadPixels(0, 0, 640, 635, GL_RGBA, GL_UNSIGNED_BYTE, s_replayScan);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		int count = 0, minX = 100000, minY = 100000, maxX = -1, maxY = -1, firstX = -1, firstY = -1;
		for (int y = 0; y < 635; ++y) {
			for (int x = 0; x < 640; ++x) {
				const unsigned char *p = &s_replayScan[(y * 640 + x) * 4];
				if (p[0] | p[1] | p[2] | p[3]) {
					++count;
					if (firstX < 0) { firstX = x; firstY = y; }
					if (x < minX) minX = x;
					if (y < minY) minY = y;
					if (x > maxX) maxX = x;
					if (y > maxY) maxY = y;
				}
			}
		}
		if (count == 0) {
			snprintf(out, outSize, "nonzero=0");
			return;
		}
		const unsigned char *f = &s_replayScan[(firstY * 640 + firstX) * 4];
		snprintf(out, outSize, "nonzero=%d bbox=%d,%d-%d,%d first@%d,%d=%02x%02x%02x%02x", count, minX, minY, maxX, maxY,
		         firstX, firstY, f[0], f[1], f[2], f[3]);
	}

	static void replayCase(const char *tag, GLenum mode, GLint first, GLsizei count, GLuint fbo, GLint fw, GLint fh, int which)
	{
		GLint prog = 0;
		glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
		unsigned char before[4] = {0, 0, 0, 0}, after[4] = {0, 0, 0, 0};
		centreOf(fbo, before);
		GLint vp[4] = {0, 0, 0, 0};
		glGetIntegerv(GL_VIEWPORT, vp);
		GLboolean scissorWas = glIsEnabled(GL_SCISSOR_TEST), blendWas = glIsEnabled(GL_BLEND), depthWas = glIsEnabled(GL_DEPTH_TEST);
		GLboolean maskWas[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE}, dmaskWas = GL_TRUE, stencilWas = glIsEnabled(GL_STENCIL_TEST);
		glGetBooleanv(GL_COLOR_WRITEMASK, maskWas);
		glGetBooleanv(GL_DEPTH_WRITEMASK, &dmaskWas);
		GLuint progUsed = static_cast<GLuint>(prog);
		GLuint constProg = 0;
		GLfloat rectWas[4] = {0, 0, 0, 0};
		glGetUniformfv(progUsed, glGetUniformLocation(progUsed, "uRectColor"), rectWas);
		switch (which) {
		case 1: glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); break;
		case 2: glDisable(GL_BLEND); break;
		case 3: glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); break;
		case 4: glDisable(GL_SCISSOR_TEST); break;
		case 5: glViewport(0, 0, 640, 635); break;
		case 6: glViewport(0, 0, fw, fh); glDisable(GL_SCISSOR_TEST); glDisable(GL_BLEND); break;
		case 7: { const GLenum b = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &b); } break;
		case 8: glDisable(GL_STENCIL_TEST); break;
		case 9: {
			// constant-colour fragment with the same vertex shader (text of the attached vertex shader)
			GLuint shaders[8] = {0};
			GLsizei n = 0;
			glGetAttachedShaders(progUsed, 8, &n, shaders);
			std::string vsText;
			for (GLsizei i = 0; i < n; ++i) {
				GLint type = 0, len = 0;
				glGetShaderiv(shaders[i], GL_SHADER_TYPE, &type);
				if (type != GL_VERTEX_SHADER) continue;
				glGetShaderiv(shaders[i], GL_SHADER_SOURCE_LENGTH, &len);
				std::vector<char> src(static_cast<size_t>(len) + 1, 0);
				glGetShaderSource(shaders[i], len + 1, nullptr, src.data());
				vsText = src.data();
			}
			const char *fsC = "out lowp vec4 fragColor;\nvoid main() { fragColor = vec4(0.0, 1.0, 0.0, 1.0); }\n";
			const GLuint vsh = glCreateShader(GL_VERTEX_SHADER), fsh = glCreateShader(GL_FRAGMENT_SHADER);
			const char *vsSrc = vsText.c_str();
			glShaderSource(vsh, 1, &vsSrc, nullptr);
			glCompileShader(vsh);
			glShaderSource(fsh, 1, &fsC, nullptr);
			glCompileShader(fsh);
			constProg = glCreateProgram();
			glAttachShader(constProg, vsh);
			glAttachShader(constProg, fsh);
			// keep every active attribute at its location in the real program so the VAO still feeds it
			GLint nAttr = 0;
			glGetProgramiv(progUsed, GL_ACTIVE_ATTRIBUTES, &nAttr);
			for (GLint a = 0; a < nAttr; ++a) {
				char an[64] = {0};
				GLint alen = 0, asize = 0;
				GLenum atype = 0;
				glGetActiveAttrib(progUsed, static_cast<GLuint>(a), sizeof(an), &alen, &asize, &atype, an);
				glBindAttribLocation(constProg, static_cast<GLuint>(glGetAttribLocation(progUsed, an)), an);
			}
			glLinkProgram(constProg);
			GLint linked = 0;
			glGetProgramiv(constProg, GL_LINK_STATUS, &linked);
			OSReport("[probe] R9 const program linked=%d attribs=%d\n", linked, nAttr);
			if (linked) glUseProgram(constProg); else { glDeleteProgram(constProg); constProg = 0; }
			glDeleteShader(vsh);
			glDeleteShader(fsh);
		} break;
		case 10: {
			const GLfloat c[4] = {0.25f, 0.5f, 0.75f, 1.0f};
			glUniform4fv(glGetUniformLocation(progUsed, "uRectColor"), 1, c);
		} break;
		case 11: for (GLuint u = 0; u < 8; ++u) { glActiveTexture(GL_TEXTURE0 + u); glBindTexture(GL_TEXTURE_2D, 0); } glActiveTexture(GL_TEXTURE0); break;
		default: break;
		}
		char scanBefore[160], scanAfter[160];
		scanTarget(fbo, scanBefore, sizeof(scanBefore));
		glDrawArrays(mode, first, count);
		const GLenum err = glGetError();
		centreOf(fbo, after);
		scanTarget(fbo, scanAfter, sizeof(scanAfter));
		OSReport("[probe] replay %s centre before=%02x%02x%02x%02x after=%02x%02x%02x%02x err=0x%x uRectColor_was=%.3f,%.3f,%.3f,%.3f\n", tag,
		         before[0], before[1], before[2], before[3], after[0], after[1], after[2], after[3], static_cast<unsigned int>(err),
		         rectWas[0], rectWas[1], rectWas[2], rectWas[3]);
		OSReport("[probe] replay %s scan before: %s | after: %s\n", tag, scanBefore, scanAfter);
		// restore
		if (which == 1) glColorMask(maskWas[0], maskWas[1], maskWas[2], maskWas[3]);
		if (which == 2 && blendWas) glEnable(GL_BLEND);
		if (which == 3) { if (depthWas) glEnable(GL_DEPTH_TEST); glDepthMask(dmaskWas); }
		if (which == 4 && scissorWas) glEnable(GL_SCISSOR_TEST);
		if (which == 5 || which == 6) glViewport(vp[0], vp[1], vp[2], vp[3]);
		if (which == 6) { if (scissorWas) glEnable(GL_SCISSOR_TEST); if (blendWas) glEnable(GL_BLEND); }
		if (which == 7) { const GLenum b = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &b); }
		if (which == 8 && stencilWas) glEnable(GL_STENCIL_TEST);
		if (which == 9) { glUseProgram(progUsed); if (constProg != 0) glDeleteProgram(constProg); }
		if (which == 10) { glUniform4fv(glGetUniformLocation(progUsed, "uRectColor"), 1, rectWas); }
		if (which == 11) { glUseProgram(progUsed); }
		if (which == 5 || which == 6) { (void)depthWas; }
	}

	static int markerValue(const char *name)
	{
		int v = 0;
		std::string path = std::string("/vol/external01/wiiu/apps/RMG/") + name;
		if (FILE *f = std::fopen(path.c_str(), "rb")) {
			if (std::fscanf(f, "%d", &v) != 1)
				v = 0;
			std::fclose(f);
		}
		return v;
	}

	static bool s_blendRestore = false;

	/* P7: with marker present_blend = 1, draws using glBlendFunc(ONE, ZERO) run with blending off. Restored after the draw. */
	static unsigned int s_regProg[512];
	static unsigned long s_regFp[512];
	static int s_regCount = 0;

	bool rectColorOverride()
	{
		static int s_ov = -1;
		if (s_ov < 0)
			s_ov = markerValue("present_rectcolor");
		return s_ov == 1;
	}

	void logRectUniform(bool force, int loc, const float *cached, const float *value)
	{
		if (gridOnly())
			return;
		static int s_n = 0;
		if (s_n >= 40)
			return;
		++s_n;
		const bool upload = loc >= 0 && (force || memcmp(cached, value, 4 * sizeof(float)) != 0);
		OSReport("[rect] n=%d force=%d loc=%d cache=%g,%g,%g,%g new=%g,%g,%g,%g upload=%d\n", s_n, force ? 1 : 0, loc, cached[0],
		         cached[1], cached[2], cached[3], value[0], value[1], value[2], value[3], upload ? 1 : 0);
	}

	void logVsFallback(unsigned long fp0)
	{
		if (gridOnly())
			return;
		OSReport("[warn] per-program vertex shader failed to compile, using the shared vertex shader fp0=%05lx\n", fp0);
	}

	void registerProgram(unsigned int glProgram, unsigned long fp0, int linked)
	{
		if (gridOnly())
			return;
		OSReport("[link] glId=%u fp0=%05lx linked=%d\n", glProgram, fp0, linked);
		if (!linked)
			OSReport("[link] LINK FAILED fp0=%05lx glId=%u\n", fp0, glProgram);
		if (s_regCount < 512) {
			s_regProg[s_regCount] = glProgram;
			s_regFp[s_regCount] = fp0;
			++s_regCount;
		}
	}

	static unsigned long fpOfProgram(unsigned int glProgram)
	{
		for (int i = s_regCount - 1; i >= 0; --i)
			if (s_regProg[i] == glProgram)
				return s_regFp[i];
		return 0;
	}

	/* present_drawlog = 1: prints the first 40 draws into FBO2 with the fingerprint of their program. */
	static void drawLogDraw(GLint prog, GLint drawFb, GLenum mode, GLsizei count)
	{
		{
			static int s_ut = -1;
			static int s_utn = 0;
			if (s_ut < 0)
				s_ut = markerValue("present_unitrace");
			if (s_ut == 1 && prog == 11 && drawFb == 2 && s_utn < 40) {
				++s_utn;
				const GLint lRect = glGetUniformLocation(11, "uRectColor");
				const GLint lOff = glGetUniformLocation(11, "uVertexOffset");
				float rc[4] = {0, 0, 0, 0}, vo[4] = {0, 0, 0, 0};
				glGetUniformfv(11, lRect, rc);
				glGetUniformfv(11, lOff, vo);
				OSReport("[unitrace-draw] n=%d lRect=%d (off=%d) rc=%g,%g,%g,%g lOff=%d (off=%d) vo=%g,%g mode=0x%x count=%d\n", s_utn,
				         lRect, lRect & 0xffff, rc[0], rc[1], rc[2], rc[3], lOff, lOff & 0xffff, vo[0], vo[1],
				         static_cast<unsigned int>(mode), count);
			}
		}
		static int s_drawLog = -1;
		static int s_printed = 0;
		if (s_drawLog < 0)
			s_drawLog = markerValue("present_drawlog");
		if (s_drawLog != 1 || drawFb != 2 || s_printed >= 40)
			return;
		++s_printed;
		GLint box[4] = {0, 0, 0, 0};
		glGetIntegerv(GL_SCISSOR_BOX, box);
		GLint bsrc = 0, bdst = 0, dfunc = 0;
		glGetIntegerv(GL_BLEND_SRC_RGB, &bsrc);
		glGetIntegerv(GL_BLEND_DST_RGB, &bdst);
		glGetIntegerv(GL_DEPTH_FUNC, &dfunc);
		OSReport("[drawlog] n=%d glprog=%d drawFb=%d mode=0x%x count=%d scissor=%d box=%d,%d,%d,%d blend=%d src=0x%x dst=0x%x depth=%d depthfunc=0x%x\n",
		         s_printed, prog, drawFb, static_cast<unsigned int>(mode), count, static_cast<int>(glIsEnabled(GL_SCISSOR_TEST)),
		         box[0], box[1], box[2], box[3], static_cast<int>(glIsEnabled(GL_BLEND)), static_cast<unsigned int>(bsrc),
		         static_cast<unsigned int>(bdst), static_cast<int>(glIsEnabled(GL_DEPTH_TEST)), static_cast<unsigned int>(dfunc));
	}

	void onPreDrawBlend(unsigned int mode, int count)
	{
		/* present_extra = 1: sets the probe uniforms uT0..uT3 for program 11 before its draws (E3). */
		{
			static int s_extra = -1;
			if (s_extra < 0)
				s_extra = markerValue("present_extra");
			if (s_extra == 1) {
				GLint cur = 0;
				glGetIntegerv(GL_CURRENT_PROGRAM, &cur);
				if (cur == 11) {
					const float vals[4][4] = {{0.1f, 0.1f, 0.1f, 0.1f}, {0.5f, 0.5f, 0.5f, 0.5f}, {0.9f, 0.9f, 0.9f, 0.9f}, {0.3f, 0.3f, 0.3f, 0.3f}};
					const char *names[4] = {"uT0", "uT1", "uT2", "uT3"};
					for (int k = 0; k < 4; ++k) {
						const GLint loc = glGetUniformLocation(11, names[k]);
						if (loc >= 0)
							glUniform4f(loc, vals[k][0], vals[k][1], vals[k][2], vals[k][3]);
					}
				}
			}
		}
		static int s_mode = -1;
		if (s_mode < 0)
			s_mode = (markerValue("present_p1") == 1 ? 1 : 0) | (markerValue("present_blend") == 1 ? 2 : 0);
		if ((s_mode & 2) == 0) {
			GLint prog0 = 0, fb0 = 0;
			glGetIntegerv(GL_CURRENT_PROGRAM, &prog0);
			glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fb0);
			drawLogDraw(prog0, fb0, static_cast<GLenum>(mode), static_cast<GLsizei>(count));
			return;
		}
		GLint src = 0, dst = 0;
		glGetIntegerv(GL_BLEND_SRC_RGB, &src);
		glGetIntegerv(GL_BLEND_DST_RGB, &dst);
		if (src == GL_ONE && dst == GL_ZERO && glIsEnabled(GL_BLEND)) {
			glDisable(GL_BLEND);
			s_blendRestore = true;
		}
	}

	/* present_sync = 1: GX2DrawDone() after every draw (tests whether late GPU reads of rewritten memory cause the red). */
	void syncAfterDraw()
	{
		static int s_sync = -1;
		if (s_sync < 0)
			s_sync = markerValue("present_sync");
		if (s_sync == 1)
			GX2DrawDone();
	}

	void logSubstitution(int fragsub, int variant, int applied, int hasAColor, int hasAModify, unsigned long fp0, unsigned long finalHash, int depthWrite)
	{
		static int s_count = 0;
		static int s_headers = 0;
		if (s_headers == 0) {
			++s_headers;
			OSReport("[subst] RUN present_var=%d present_fragsub=%d present_blend=%d present_prog=%d enableFragmentDepthWrite=%d\n",
			         variant, fragsub, markerValue("present_blend"), markerValue("present_prog"), depthWrite);
		}
		if (applied)
			++s_count;
		if (applied || (hasAColor && hasAModify))
			OSReport("[subst] var=%d fp0=%lu applied=%d aColor=%d aModify=%d finalHash=%08lx total=%d\n", variant, fp0, applied, hasAColor,
			         hasAModify, finalHash, s_count);
	}

void unitraceSetCall(const char *kind, int loc, int count, const float *v, bool force, bool uploaded)
{
	static int s_prog = -1;
	static int s_n = 0;
	if (s_prog < 0)
		s_prog = markerValue("present_unitrace");
	if (s_prog == 0 || s_n >= 60)
		return;
	GLint cur = 0;
	glGetIntegerv(GL_CURRENT_PROGRAM, &cur);
	if (cur != 11)
		return;
	++s_n;
	OSReport("[unitrace] n=%d prog=%d kind=%s loc=%d (word off=%d) count=%d force=%d uploaded=%d v=%g,%g,%g,%g\n", s_n, cur, kind, loc,
	         loc & 0xffff, count, force ? 1 : 0, uploaded ? 1 : 0, v[0], v[1], v[2], v[3]);
}

	static void p1Text(const char *tag, const std::string &text)
	{
		size_t at = 0;
		while (at <= text.size()) {
			size_t e = text.find('\n', at);
			if (e == std::string::npos)
				e = text.size();
			OSReport("[P1 %s] %s\n", tag, text.substr(at, e - at).c_str());
			at = e + 1;
		}
	}

	/* P1: dumps the linked shader text, the first vertices of each enabled attribute, and every active uniform. */
	static void p1Dump(GLuint prog, GLenum mode, int first, int count)
	{
		for (int bound_ = 0; bound_ < 64 && glGetError() != GL_NO_ERROR; ++bound_) {}
		OSReport("[P1] program=%u mode=0x%x first=%d count=%d\n", prog, static_cast<unsigned int>(mode), first, count);
		GLuint shaders[16] = {0};
		GLsizei nSh = 0;
		glGetAttachedShaders(prog, 16, &nSh, shaders);
		for (GLsizei i = 0; i < nSh; ++i) {
			GLint type = 0, len = 0;
			glGetShaderiv(shaders[i], GL_SHADER_TYPE, &type);
			glGetShaderiv(shaders[i], GL_SHADER_SOURCE_LENGTH, &len);
			std::vector<char> buf(static_cast<size_t>(len) + 1, 0);
			glGetShaderSource(shaders[i], len + 1, nullptr, buf.data());
			p1Text(type == GL_VERTEX_SHADER ? "VS" : "FS", std::string(buf.data()));
		}
		GLint nAttr = 0;
		glGetProgramiv(prog, GL_ACTIVE_ATTRIBUTES, &nAttr);
		GLint arrayWas = 0;
		glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayWas);
		for (GLint a = 0; a < nAttr; ++a) {
			char name[64] = {0};
			GLint sz = 0;
			GLenum ty = 0;
			glGetActiveAttrib(prog, static_cast<GLuint>(a), sizeof(name), nullptr, &sz, &ty, name);
			const GLint loc = glGetAttribLocation(prog, name);
			if (loc < 0)
				continue;
			GLint enabled = 0, buf = 0, comps = 0, atype = 0, stride = 0;
			void *ptr = nullptr;
			glGetVertexAttribiv(static_cast<GLuint>(loc), GL_VERTEX_ATTRIB_ARRAY_ENABLED, &enabled);
			glGetVertexAttribiv(static_cast<GLuint>(loc), GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &buf);
			glGetVertexAttribiv(static_cast<GLuint>(loc), GL_VERTEX_ATTRIB_ARRAY_SIZE, &comps);
			glGetVertexAttribiv(static_cast<GLuint>(loc), GL_VERTEX_ATTRIB_ARRAY_TYPE, &atype);
			glGetVertexAttribiv(static_cast<GLuint>(loc), GL_VERTEX_ATTRIB_ARRAY_STRIDE, &stride);
			glGetVertexAttribPointerv(static_cast<GLuint>(loc), GL_VERTEX_ATTRIB_ARRAY_POINTER, &ptr);
			OSReport("[P1 attr] %s loc=%d enabled=%d buf=%d comps=%d type=0x%x stride=%d offset=%u\n", name, loc, enabled, buf, comps,
			         static_cast<unsigned int>(atype), stride, static_cast<unsigned int>(reinterpret_cast<uintptr_t>(ptr)));
			if (!enabled || buf == 0 || atype != GL_FLOAT)
				continue;
			const GLint st = stride != 0 ? stride : comps * 4;
			glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(buf));
			{
				uint32_t raw[8] = {0, 0, 0, 0, 0, 0, 0, 0};
				const GLintptr at0 = static_cast<GLintptr>(reinterpret_cast<uintptr_t>(ptr)) + static_cast<GLintptr>(first) * st;
				glGetBufferSubData(GL_ARRAY_BUFFER, at0, 32, raw);
				OSReport("[P1 raw] %s v%d words=%08x %08x %08x %08x %08x %08x %08x %08x\n", name, first, raw[0], raw[1], raw[2], raw[3],
				         raw[4], raw[5], raw[6], raw[7]);
			}
			for (int v = 0; v < 6; ++v) {
				const GLintptr at = static_cast<GLintptr>(reinterpret_cast<uintptr_t>(ptr)) + static_cast<GLintptr>(first + v) * st;
				float f[4] = {0, 0, 0, 0};
				const GLint n = comps > 4 ? 4 : comps;
				glGetBufferSubData(GL_ARRAY_BUFFER, at, n * 4, f);
				const GLenum err = glGetError();
				OSReport("[P1 vtx] %s v%d = %.4f %.4f %.4f %.4f err=0x%x\n", name, v, f[0], f[1], f[2], f[3], static_cast<unsigned int>(err));
			}
		}
		glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(arrayWas));
		for (int bound_ = 0; bound_ < 64 && glGetError() != GL_NO_ERROR; ++bound_) {}
		GLint nUni = 0;
		glGetProgramiv(prog, GL_ACTIVE_UNIFORMS, &nUni);
		for (GLint u = 0; u < nUni; ++u) {
			char name[96] = {0};
			GLint sz = 0;
			GLenum ty = 0;
			glGetActiveUniform(prog, static_cast<GLuint>(u), sizeof(name), nullptr, &sz, &ty, name);
			const GLint loc = glGetUniformLocation(prog, name);
			const bool isFloat = ty == GL_FLOAT || (ty >= 0x8B50 && ty <= 0x8B52) || ty == 0x8B5A;
			float fv[64] = {0};
			int iv[64] = {0};
			if (isFloat) {
				glGetUniformfv(prog, loc, fv);
				OSReport("[P1 uni] %s type=0x%x size=%d f=%.4f %.4f %.4f %.4f\n", name, static_cast<unsigned int>(ty), sz, fv[0], fv[1], fv[2], fv[3]);
			} else {
				glGetUniformiv(prog, loc, iv);
				OSReport("[P1 uni] %s type=0x%x size=%d i=%d %d %d %d\n", name, static_cast<unsigned int>(ty), sz, iv[0], iv[1], iv[2], iv[3]);
			}
		}
	}

	static void p1MaybeDump(GLint drawFb, GLint prog, GLenum mode, int first, int count)
	{
		static int s_p1 = -1;
		static bool s_done11 = false, s_done39 = false;
		if (s_p1 < 0)
			s_p1 = markerValue("present_p1");
		if (s_p1 != 1 || (prog != 11 && prog != 39))
			return;
		bool &done = prog == 11 ? s_done11 : s_done39;
		if (done)
			return;
		done = true;
		OSReport("[P1 first] prog=%d drawFb=%d\n", prog, drawFb);
		p1Dump(static_cast<GLuint>(prog), mode, first, count);
	}

	void onP1Elements(unsigned int mode, int count)
	{
		static int s_p1 = -1;
		if (s_p1 < 0)
			s_p1 = markerValue("present_p1");
		if (s_p1 != 1)
			return;
		GLint drawFb = 0, prog = 0;
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFb);
		glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
		p1MaybeDump(drawFb, prog, static_cast<GLenum>(mode), 0, count);
	}

	void onReplayArrays(unsigned int mode, int first, int count)
	{
		if (s_blendRestore) {
			glEnable(GL_BLEND);
			s_blendRestore = false;
		}
		static int s_on = -1;
		if (s_on < 0)
			s_on = (markerValue("present_replay") > 0 || markerValue("present_p1") == 1) ? 1 : 0;
		if (s_on == 0)
			return;
		static bool s_done = false;
		if (s_done)
			return;
		GLint drawFb = 0, prog = 0;
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFb);
		glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
		p1MaybeDump(drawFb, prog, static_cast<GLenum>(mode), first, count);
		if (drawFb == 0)
			return;
		// FBO2 is the 640x635 game framebuffer; checked below once the colour attachment size is known.
		static int s_want = -1;
		if (s_want < 0)
			s_want = markerValue("present_replay");
		const int want = s_want;
		if (want <= 0)
			return;
		if (prog != want)
			return;
		GLint fw = 0, fh = 0;
		GLint colName = 0;
		glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &colName);
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(colName));
		glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &fw);
		glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &fh);
		glBindTexture(GL_TEXTURE_2D, 0);
		if (fw != 640 || fh != 635)
			return;
		s_done = true;
		OSReport("[probe] REPLAY program=%d drawFb=%d target=%dx%d mode=0x%x first=%d count=%d fbstatus=0x%x colName=%d\n", prog, drawFb, fw, fh, mode, first, count,
		         static_cast<unsigned int>(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)), colName);
		snapshotState("REAL", static_cast<GLenum>(mode), first, count);
		GLint lastProgram = prog;
		(void)lastProgram;
		GLfloat rect[4] = {0, 0, 0, 0}, off[4] = {0, 0, 0, 0};
		glGetUniformfv(static_cast<GLuint>(prog), glGetUniformLocation(static_cast<GLuint>(prog), "uRectColor"), rect);
		glGetUniformfv(static_cast<GLuint>(prog), glGetUniformLocation(static_cast<GLuint>(prog), "uVertexOffset"), off);
		OSReport("[probe] REPLAY uniforms uRectColor=%.4f,%.4f,%.4f,%.4f uVertexOffset=%.4f,%.4f\n", rect[0], rect[1], rect[2], rect[3], off[0], off[1]);
		static const char *names[12] = {"R0-unchanged", "R1-colourmask", "R2-blend-off", "R3-depth-off", "R4-scissor-off",
		                                "R5-viewport-640x635", "R6-viewport-full-scissor-blend-off", "R7-drawbuf0",
		                                "R8-stencil-off", "R9-const-fragment", "R10-uRectColor-unique", "R11-textures-unbound"};
		for (int r = 0; r < 12; ++r)
			replayCase(names[r], static_cast<GLenum>(mode), first, count, static_cast<GLuint>(colName), fw, fh, r == 0 ? 0 : r);
	}

	/* Ladder B: the constant green shader drawn into a FRESH target made by the harness (no GLideN64 involvement).
	 * Each case: sentinel yellow clear, reset the state, draw (full target, no scissor), read the centre before and after.
	 * storage selects glTexStorage2D instead of glTexImage2D; depth adds a DEPTH32F renderbuffer. */
	static GLuint s_bProg = 0, s_bVao = 0, s_bVbo = 0, s_bSampleProg = 0;

	static void freshCase(const char *tag, int w, int h, bool depth, bool storage, bool sampleToDefault)
	{
		for (int bound_ = 0; bound_ < 64 && glGetError() != GL_NO_ERROR; ++bound_) {
		}
		resetDrawState();
		GLint readWas = 0, drawWas = 0, progWas = 0, vaoWas = 0, texWas = 0, viewWas[4] = {0, 0, 0, 0};
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		glGetIntegerv(GL_CURRENT_PROGRAM, &progWas);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vaoWas);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &texWas);
		glGetIntegerv(GL_VIEWPORT, viewWas);
		GLuint tex = 0, fbo = 0, rb = 0;
		glGenTextures(1, &tex);
		glBindTexture(GL_TEXTURE_2D, tex);
		if (storage)
			glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
		else
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glGenFramebuffers(1, &fbo);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
		if (depth) {
			glGenRenderbuffers(1, &rb);
			glBindRenderbuffer(GL_RENDERBUFFER, rb);
			glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, w, h);
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb);
		}
		const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
		const GLenum drawBuf = GL_COLOR_ATTACHMENT0;
		glDrawBuffers(1, &drawBuf);
		glReadBuffer(GL_COLOR_ATTACHMENT0);
		glClearColor(1.0f, 1.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		unsigned char before[4] = {0, 0, 0, 0}, after[4] = {0, 0, 0, 0};
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
		glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, before);
		const GLenum errClear = glGetError();
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glViewport(0, 0, w, h);
		glUseProgram(s_bProg);
		glBindVertexArray(s_bVao);
		glUniform4f(glGetUniformLocation(s_bProg, "uColor"), 0.0f, 1.0f, 0.0f, 1.0f);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		const GLenum errDraw = glGetError();
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
		glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, after);
		const GLenum errRead = glGetError();
		OSReport("[probe] fresh %s %dx%d depth=%d storage=%d status=0x%x before=%02x%02x%02x%02x after=%02x%02x%02x%02x err=0x%x/0x%x/0x%x\n",
		         tag, w, h, depth ? 1 : 0, storage ? 1 : 0, static_cast<unsigned int>(status), before[0], before[1], before[2], before[3],
		         after[0], after[1], after[2], after[3], static_cast<unsigned int>(errClear), static_cast<unsigned int>(errDraw),
		         static_cast<unsigned int>(errRead));
		if (sampleToDefault) {
			// B5: sample the fresh texture into the default framebuffer, bottom-left 200x200 of the TV.
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
			glViewport(0, 0, 200, 200);
			glUseProgram(s_bSampleProg);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, tex);
			glUniform1i(glGetUniformLocation(s_bSampleProg, "uTex"), 0);
			glDrawArrays(GL_TRIANGLES, 0, 3);
			OSReport("[probe] fresh %s sampled into the default framebuffer bottom-left 200x200 err=0x%x\n", tag,
			         static_cast<unsigned int>(glGetError()));
		}
		glViewport(viewWas[0], viewWas[1], viewWas[2], viewWas[3]);
		glUseProgram(static_cast<GLuint>(progWas));
		glBindVertexArray(static_cast<GLuint>(vaoWas));
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texWas));
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
		if (sampleToDefault) {
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
		}
		glDeleteFramebuffers(1, &fbo);
		if (rb != 0)
			glDeleteRenderbuffers(1, &rb);
		glDeleteTextures(1, &tex);
	}

	static void ladderB(void)
	{
		const char *vsB = "in vec2 aPos;\nvoid main() { gl_Position = vec4(aPos, 0.0, 1.0); }\n";
		const char *fsB = "uniform vec4 uColor;\nout vec4 fragColor;\nvoid main() { fragColor = uColor; }\n";
		const char *fsSample = "uniform sampler2D uTex;\nin vec2 vUV;\nout vec4 fragColor;\nvoid main() { fragColor = texture(uTex, vUV); }\n";
		const char *vsSample = "in vec2 aPos;\nout vec2 vUV;\nvoid main() { vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.0, 1.0); }\n";
		s_bProg = linkProgram("B-const", vsB, fsB, 0, "aPos");
		s_bSampleProg = linkProgram("B-sample", vsSample, fsSample, 0, "aPos");
		if (s_bProg == 0)
			return;
		const float tri[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
		glGenVertexArrays(1, &s_bVao);
		glBindVertexArray(s_bVao);
		glGenBuffers(1, &s_bVbo);
		glBindBuffer(GL_ARRAY_BUFFER, s_bVbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
		dumpGlState("before-ladder-B");
		freshCase("B0-64x64-plain", 64, 64, false, false, false);
		freshCase("B1-64x64-depth32f", 64, 64, true, false, false);
		freshCase("B2-640x635", 640, 635, false, false, false);
		freshCase("B5-64x64-sample-default", 64, 64, false, false, true);
		glDeleteBuffers(1, &s_bVbo);
		glDeleteVertexArrays(1, &s_bVao);
		glDeleteProgram(s_bProg);
		if (s_bSampleProg)
			glDeleteProgram(s_bSampleProg);
	}

	/* Marker present_uni: the case ladder A0..A6 (one change per case), each with its link log, sentinel and before/after. */
	static void drawCase(const char *tag, const char *vsSrc, const char *fsSrc, int comps, GLuint loc0, const char *name0,
	                     GLuint loc1, const char *name1, void (*setter)(GLuint), GLuint fbo, int fboW, int fboH)
	{
		const float pos2[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
		const float pos4[12] = {-1.0f, -1.0f, 0.0f, 1.0f, 3.0f, -1.0f, 0.0f, 1.0f, -1.0f, 3.0f, 0.0f, 1.0f};
		const float bary[6] = {0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f};
		GLuint prog = name1 != nullptr ? linkProgram(tag, vsSrc, fsSrc, loc0, name0, loc1, name1) : linkProgram(tag, vsSrc, fsSrc, loc0, name0);
		if (prog == 0)
			return;
		GLuint vao = 0, vbo = 0;
		glGenVertexArrays(1, &vao);
		glBindVertexArray(vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		const size_t posBytes = comps == 2 ? sizeof(pos2) : sizeof(pos4);
		glBufferData(GL_ARRAY_BUFFER, posBytes + sizeof(bary), nullptr, GL_STATIC_DRAW);
		glBufferSubData(GL_ARRAY_BUFFER, 0, posBytes, comps == 2 ? static_cast<const void *>(pos2) : static_cast<const void *>(pos4));
		glBufferSubData(GL_ARRAY_BUFFER, posBytes, sizeof(bary), bary);
		glEnableVertexAttribArray(loc0);
		glVertexAttribPointer(loc0, comps, GL_FLOAT, GL_FALSE, 0, nullptr);
		if (name1 != nullptr) {
			glEnableVertexAttribArray(loc1);
			glVertexAttribPointer(loc1, 2, GL_FLOAT, GL_FALSE, 0, reinterpret_cast<const void *>(posBytes));
		}
		uniformCase(tag, prog, fbo, fboW, fboH, setter);
		glDeleteBuffers(1, &vbo);
		glDeleteVertexArrays(1, &vao);
		glDeleteProgram(prog);
	}

	static void setGreenFs(GLuint prog) { glUniform4f(glGetUniformLocation(prog, "uColor"), 0.0f, 1.0f, 0.0f, 1.0f); }
	static void setGreenVs(GLuint prog) { glUniform4f(glGetUniformLocation(prog, "uVsColor"), 0.0f, 1.0f, 0.0f, 1.0f); }
	static void setNone(GLuint) {}

	static void setRectF(GLuint prog)
	{
		glUniform4f(glGetUniformLocation(prog, "uRectColor"), 0.0f, 0.0f, 1.0f, 1.0f);
		glUniform2f(glGetUniformLocation(prog, "uVertexOffset"), 0.5f, 0.5f);
	}

	/* B2: cull enabled; the constant green fragment; a full-target triangle in CCW and CW winding; glCullFace BACK/FRONT;
	 * glFrontFace CCW/CW. Expected: the sentinel is kept when the triangle is culled, green when it is not. */
	static void cullMatrix(GLuint fbo, int w, int h)
	{
		const char *vsM = "in vec2 aPos;\nvoid main() { gl_Position = vec4(aPos, 0.0, 1.0); }\n";
		const char *fsM = "uniform vec4 uColor;\nout vec4 fragColor;\nvoid main() { fragColor = uColor; }\n";
		GLuint prog = linkProgram("B2-cull-prog", vsM, fsM, 0, "aPos");
		if (prog == 0)
			return;
		const float ccw[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
		const float cw[6] = {-1.0f, -1.0f, -1.0f, 3.0f, 3.0f, -1.0f};
		GLuint vao = 0, vbo = 0;
		glGenVertexArrays(1, &vao);
		glBindVertexArray(vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
		for (int wind = 0; wind < 2; ++wind)
			for (int cf = 0; cf < 2; ++cf)
				for (int ff = 0; ff < 2; ++ff) {
					const float *tri = wind == 0 ? ccw : cw;
					glBufferData(GL_ARRAY_BUFFER, sizeof(ccw), tri, GL_STATIC_DRAW);
					glBindFramebuffer(GL_FRAMEBUFFER, fbo);
					glClearColor(1.0f, 1.0f, 0.0f, 1.0f);
					glClear(GL_COLOR_BUFFER_BIT);
					glEnable(GL_CULL_FACE);
					glCullFace(cf == 0 ? GL_BACK : GL_FRONT);
					glFrontFace(ff == 0 ? GL_CCW : GL_CW);
					glViewport(0, 0, w, h);
					glUseProgram(prog);
					glUniform4f(glGetUniformLocation(prog, "uColor"), 0.0f, 1.0f, 0.0f, 1.0f);
					unsigned char before[4] = {0, 0, 0, 0}, after[4] = {0, 0, 0, 0};
					glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
					glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, before);
					glBindFramebuffer(GL_FRAMEBUFFER, fbo);
					glDrawArrays(GL_TRIANGLES, 0, 3);
					const GLenum err = glGetError();
					glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
					glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, after);
					OSReport("[probe] B2 winding=%s cull=%s frontface=%s before=%02x%02x%02x%02x after=%02x%02x%02x%02x err=0x%x\n",
					         wind == 0 ? "CCW" : "CW", cf == 0 ? "BACK" : "FRONT", ff == 0 ? "CCW" : "CW", before[0], before[1], before[2],
					         before[3], after[0], after[1], after[2], after[3], static_cast<unsigned int>(err));
					glDisable(GL_CULL_FACE);
				}
		glDeleteBuffers(1, &vbo);
		glDeleteVertexArrays(1, &vao);
		glDeleteProgram(prog);
	}

	/* T2: a plain glClear on a fresh 64x64 RGBA8 FBO for several colours; reads the centre texel. T1: the same target filled
	 * with a DRAW (no clear), then the green constant draw repeated with a readback after each. */
	static void coherenceTests(void)
	{
		const char *vsC = "in vec2 aPos;\nvoid main() { gl_Position = vec4(aPos, 0.0, 1.0); }\n";
		const char *fsC = "uniform vec4 uColor;\nout vec4 fragColor;\nvoid main() { fragColor = uColor; }\n";
		GLuint prog = linkProgram("T-prog", vsC, fsC, 0, "aPos");
		const float tri[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
		GLuint vao = 0, vbo = 0;
		glGenVertexArrays(1, &vao);
		glBindVertexArray(vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
		const float clears[6][4] = {{0, 0, 0, 0}, {0, 0, 0, 1}, {1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
		for (int i = 0; i < 6; ++i) {
			GLuint t = newColourTex(64, 64), f = 0;
			glGenFramebuffers(1, &f);
			glBindFramebuffer(GL_FRAMEBUFFER, f);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
			resetDrawState();
			glClearColor(clears[i][0], clears[i][1], clears[i][2], clears[i][3]);
			glClear(GL_COLOR_BUFFER_BIT);
			unsigned char px[4] = {0, 0, 0, 0};
			glBindFramebuffer(GL_READ_FRAMEBUFFER, f);
			glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
			OSReport("[probe] T2 glClear %.0f,%.0f,%.0f,%.0f -> %02x%02x%02x%02x err=0x%x\n", clears[i][0], clears[i][1], clears[i][2],
			         clears[i][3], px[0], px[1], px[2], px[3], static_cast<unsigned int>(glGetError()));
			glDeleteFramebuffers(1, &f);
			glDeleteTextures(1, &t);
		}
		if (prog != 0) {
			GLuint t = newColourTex(64, 64), f = 0;
			glGenFramebuffers(1, &f);
			glBindFramebuffer(GL_FRAMEBUFFER, f);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
			resetDrawState();
			glViewport(0, 0, 64, 64);
			glUseProgram(prog);
			glUniform4f(glGetUniformLocation(prog, "uColor"), 1.0f, 1.0f, 0.0f, 1.0f);
			glDrawArrays(GL_TRIANGLES, 0, 3);
			unsigned char px[4] = {0, 0, 0, 0};
			glBindFramebuffer(GL_READ_FRAMEBUFFER, f);
			glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
			OSReport("[probe] T1 draw-fill yellow -> %02x%02x%02x%02x\n", px[0], px[1], px[2], px[3]);
			for (int k = 0; k < 6; ++k) {
				glBindFramebuffer(GL_FRAMEBUFFER, f);
				glUniform4f(glGetUniformLocation(prog, "uColor"), 0.0f, 1.0f, 0.0f, 1.0f);
				glDrawArrays(GL_TRIANGLES, 0, 3);
				glBindFramebuffer(GL_READ_FRAMEBUFFER, f);
				glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
				OSReport("[probe] T1 green draw %d -> %02x%02x%02x%02x\n", k, px[0], px[1], px[2], px[3]);
			}
			glDeleteFramebuffers(1, &f);
			glDeleteTextures(1, &t);
			glDeleteProgram(prog);
		}
		glDeleteBuffers(1, &vbo);
		glDeleteVertexArrays(1, &vao);
	}

	/* Unique-colour uniform ladder (V-cases). Each case draws a full target; the centre texel must equal the expected colour
	 * within 2/255, else FAIL. Expected values use channel values that cannot be confused with another case's uniform. */
	static bool vPass(const char *tag, GLuint fbo, int w, int h, GLuint prog, void (*setup)(GLuint), const unsigned char expect[4],
	                  bool useSetupBeforeUse)
	{
		(void)useSetupBeforeUse;
		const float tri[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
		GLuint vao = 0, vbo = 0;
		glGenVertexArrays(1, &vao);
		glBindVertexArray(vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
		resetDrawState();
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glClearColor(1.0f, 1.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		glViewport(0, 0, w, h);
		glUseProgram(prog);
		if (setup != nullptr)
			setup(prog);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		unsigned char px[4] = {0, 0, 0, 0};
		glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
		glReadPixels(w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
		bool ok = true;
		for (int i = 0; i < 4; ++i) {
			const int d = static_cast<int>(px[i]) - static_cast<int>(expect[i]);
			if (d > 2 || d < -2)
				ok = false;
		}
		OSReport("[probe] V %s expect=%02x%02x%02x%02x got=%02x%02x%02x%02x %s\n", tag, expect[0], expect[1], expect[2], expect[3],
		         px[0], px[1], px[2], px[3], ok ? "PASS" : "FAIL");
		glDeleteBuffers(1, &vbo);
		glDeleteVertexArrays(1, &vao);
		return ok;
	}

	static void setV1(GLuint p) { const GLfloat v[4] = {0.25f, 0.5f, 0.75f, 1.0f}; glUniform4fv(glGetUniformLocation(p, "uV"), 1, v); }
	static void setVF(GLuint p) { glUniform4f(glGetUniformLocation(p, "uF"), 0.0f, 0.5f, 1.0f, 1.0f); }
	static void setVFboth(GLuint p) { setV1(p); setVF(p); }
	static void setRectUnique(GLuint p)
	{
		const GLfloat c[4] = {0.25f, 0.5f, 0.75f, 1.0f};
		const GLfloat o[2] = {0.0f, 0.0f};
		glUniform4fv(glGetUniformLocation(p, "uRectColor"), 1, c);
		glUniform2fv(glGetUniformLocation(p, "uVertexOffset"), 1, o);
	}
	static void setRectOffsetAfter(GLuint p)
	{
		setRectUnique(p);
		glUniform2f(glGetUniformLocation(p, "uVertexOffset"), 0.5f, 0.5f);
	}

	static void uniformUniqueLadder(GLuint fbo, int w, int h)
	{
		static const unsigned char e1[4] = {64, 128, 191, 255};
		static const unsigned char eF[4] = {0, 128, 255, 255};
		const char *vsV = "uniform highp vec4 uV;\nin vec4 aPos;\nout highp vec4 vC;\nvoid main() { vC = uV; gl_Position = aPos; }\n";
		const char *fsVonly = "in highp vec4 vC;\nout highp vec4 fragColor;\nvoid main() { fragColor = vC; }\n";
		const char *vsVF = "uniform highp vec4 uV;\nin vec4 aPos;\nout highp vec4 vC;\nvoid main() { vC = uV; gl_Position = aPos; }\n";
		const char *fsVF = "uniform highp vec4 uF;\nin highp vec4 vC;\nout highp vec4 fragColor;\nvoid main() { fragColor = uF; }\n";
		const char *fsVFvc = "uniform highp vec4 uF;\nin highp vec4 vC;\nout highp vec4 fragColor;\nvoid main() { fragColor = vC; }\n";
		GLuint pV1 = linkProgram("V1", vsV, fsVonly, 0, "aPos");
		if (pV1) vPass("V1-vertex-uniform-only", fbo, w, h, pV1, setV1, e1, false);
		// V0: no uniform set at all (the default register contents).
		if (pV1) vPass("V0-no-set-default", fbo, w, h, pV1, nullptr, e1, false);
		GLuint pV2 = linkProgram("V2a", vsVF, fsVF, 0, "aPos");
		if (pV2) vPass("V2a-fragment-uniform-with-vertex-uniform-set", fbo, w, h, pV2, setVFboth, eF, false);
		GLuint pV2b = linkProgram("V2b", vsVF, fsVFvc, 0, "aPos");
		if (pV2b) vPass("V2b-vertex-uniform-with-fragment-uniform-set", fbo, w, h, pV2b, setVFboth, e1, false);
		// V5: uniform set before glUseProgram (setter runs first on the same program object).
		if (pV1) {
			glUseProgram(pV1);
			setV1(pV1);
			vPass("V5-set-before-use", fbo, w, h, pV1, nullptr, e1, true);
		}
		// V6: program A (V1), program B (same VS, other value), then A again without setting.
		if (pV1 && pV2b) {
			vPass("V6a-A-set", fbo, w, h, pV1, setV1, e1, false);
			const GLfloat other[4] = {0.9f, 0.1f, 0.2f, 1.0f};
			(void)other;
			vPass("V6b-B-other-value", fbo, w, h, pV2b, setVFboth, e1, false);
			vPass("V6c-A-again-no-set", fbo, w, h, pV1, nullptr, e1, false);
		}
		// V3/V4: the rect vertex shader (program 8 text) with uRectColor unique; fragment = its colour input.
		const char *fsRectT = "in lowp vec4 vShadeColorNoperspective;\nout lowp vec4 fragColor;\nvoid main() { fragColor = vShadeColorNoperspective; }\n";
		const unsigned char e3[4] = {64, 128, 191, 255};
		GLuint pR = linkProgram("V3-rect", R"RMGVS(#version 330 core 
# define IN in
# define OUT out
uniform lowp vec2 uVertexOffset; 
const lowp float screenSizeDims = 640.0;
IN highp vec4 aRectPosition;						
IN highp vec2 aBaryCoords;							
													
OUT lowp vec4 vShadeColor;							
OUT highp vec4 vBaryCoords; 
OUT lowp float vNumLights;
OUT mediump vec2 vLodTexCoord;
OUT highp vec2 vTexCoord0;
OUT highp vec2 vTexCoord1;
noperspective OUT lowp vec4 vShadeColorNoperspective;
uniform lowp vec4 uRectColor;						
void main()										
{													
  gl_Position = aRectPosition;						
  vShadeColor = uRectColor;						
  vShadeColorNoperspective = uRectColor;			
  vBaryCoords = vec4(aBaryCoords, vec2(1.0) - aBaryCoords);
  vNumLights = 0.0;
  vLodTexCoord = vec2(0.0);
  vTexCoord0 = vec2(0.0);
  vTexCoord1 = vec2(0.0);
  gl_ClipDistance[0] = gl_Position.w - gl_Position.z;	
 gl_Position.xy += uVertexOffset * vec2(gl_Position.w);		
 gl_Position.xy -= vec2(0.5*screenSizeDims) * gl_Position.ww;	
 gl_Position.xy /= vec2(0.5*screenSizeDims);					
} 
)RMGVS", fsRectT, 5, "aRectPosition", 9, "aBaryCoords");
		if (pR) {
			vPass("V3-rect-vs-uRectColor-offset0", fbo, w, h, pR, setRectUnique, e3, false);
			vPass("V4-rect-vs-offset-set-after", fbo, w, h, pR, setRectOffsetAfter, e3, false);
		}
	}

	static void uniformProbe(GLuint fbo, int fboW, int fboH)
	{
		glDisable(GL_CULL_FACE);
		coherenceTests();
		uniformUniqueLadder(fbo, fboW, fboH);
		dumpFboAttachments(fbo, "FBO2-before-cases");
		if (markerOn("present_m3")) {
			// M3 toggle: NEAREST filters and CLAMP_TO_EDGE on the FBO2 colour texture before the cases.
			GLint colName = 0;
			glBindFramebuffer(GL_FRAMEBUFFER, fbo);
			glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &colName);
			glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(colName));
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			OSReport("[probe] M3 applied: NEAREST/CLAMP on FBO2 colour texture %d\n", colName);
		}
		const char *a0vs = "in vec2 aPos;\nout vec2 vUV;\nvoid main() { vUV = aPos; gl_Position = vec4(aPos, 0.0, 1.0); }\n";
		const char *a0fs = "uniform vec4 uColor;\nout vec4 fragColor;\nvoid main() { fragColor = uColor; }\n";
		drawCase("A0-fill-as-run-I", a0vs, a0fs, 2, 0, "aPos", 0xffffffffu, nullptr, setGreenFs, fbo, fboW, fboH);
		const char *a1vs = "in vec4 aPos;\nvoid main() { gl_Position = aPos; }\n";
		drawCase("A1-attr-vec4", a1vs, a0fs, 4, 0, "aPos", 0xffffffffu, nullptr, setGreenFs, fbo, fboW, fboH);
		const char *a2fs = "layout(location = 0) out vec4 fragColor;\nuniform vec4 uColor;\nvoid main() { fragColor = uColor; }\n";
		drawCase("A2-layout-out", a1vs, a2fs, 4, 0, "aPos", 0xffffffffu, nullptr, setGreenFs, fbo, fboW, fboH);
		const char *a3fs = "out vec4 fragColor;\nvoid main() { fragColor = vec4(0.0, 1.0, 0.0, 1.0); }\n";
		drawCase("A3-constant-colour", a1vs, a3fs, 4, 0, "aPos", 0xffffffffu, nullptr, setNone, fbo, fboW, fboH);
		const char *a3fs0 = "out vec4 fragColor;\nvoid main() { fragColor = vec4(0.0, 1.0, 0.0, 1.0); }\n";
		const char *a4vs = "uniform highp vec4 uVsColor;\nin vec4 aPos;\nout highp vec4 vColor;\nvoid main() { vColor = uVsColor; gl_Position = aPos; }\n";
		const char *a4fs = "in highp vec4 vColor;\nout highp vec4 fragColor;\nvoid main() { fragColor = vColor; }\n";
		drawCase("A4-vs-uniform-highp", a4vs, a4fs, 4, 0, "aPos", 0xffffffffu, nullptr, setGreenVs, fbo, fboW, fboH);
		const char *a5vs = "uniform lowp vec2 uVertexOffset;\nuniform lowp vec4 uVsColor;\nin vec4 aPos;\nout lowp vec4 vColor;\nvoid main() { vColor = uVsColor + vec4(uVertexOffset, 0.0, 0.0) * 0.0; gl_Position = aPos; }\n";
		const char *a5fs = "in lowp vec4 vColor;\nout lowp vec4 fragColor;\nvoid main() { fragColor = vColor; }\n";
		drawCase("A5-vs-uniform-lowp", a5vs, a5fs, 4, 0, "aPos", 0xffffffffu, nullptr, setGreenVs, fbo, fboW, fboH);
		// A6: the exact GLideN64 rect program 8 (dumped sources), attributes 5 and 9 as the rect path binds them.
		const std::string rectVs = R"RMGVS(#version 330 core 
# define IN in
# define OUT out
uniform lowp vec2 uVertexOffset; 
const lowp float screenSizeDims = 640.0;
IN highp vec4 aRectPosition;						
IN highp vec2 aBaryCoords;							
													
OUT lowp vec4 vShadeColor;							
OUT highp vec4 vBaryCoords; 
OUT lowp float vNumLights;
OUT mediump vec2 vLodTexCoord;
OUT highp vec2 vTexCoord0;
OUT highp vec2 vTexCoord1;
noperspective OUT lowp vec4 vShadeColorNoperspective;
uniform lowp vec4 uRectColor;						
void main()										
{													
  gl_Position = aRectPosition;						
  vShadeColor = uRectColor;						
  vShadeColorNoperspective = uRectColor;			
  vBaryCoords = vec4(aBaryCoords, vec2(1.0) - aBaryCoords);
  vNumLights = 0.0;
  vLodTexCoord = vec2(0.0);
  vTexCoord0 = vec2(0.0);
  vTexCoord1 = vec2(0.0);
  gl_ClipDistance[0] = gl_Position.w - gl_Position.z;	
 gl_Position.xy += uVertexOffset * vec2(gl_Position.w);		
 gl_Position.xy -= vec2(0.5*screenSizeDims) * gl_Position.ww;	
 gl_Position.xy /= vec2(0.5*screenSizeDims);					
} 
)RMGVS";
		const std::string rectFs = R"RMGVS(#version 330 core 
# define IN in
# define OUT out
# define texture2D texture
  #define STVEC(pos) (step(float(pos), vec4(0.5,1.5,2.5,3.5)) - step(float(pos), vec4(-0.5,0.5,1.5,2.5))) 
const mediump int mipmapTileWidth = 256;
uniform lowp vec4 uFogColor;	
uniform lowp vec4 uCenterColor;
uniform lowp vec4 uScaleColor;	
uniform lowp vec4 uBlendColor;	
uniform lowp vec4 uEnvColor;	
uniform lowp vec4 uPrimColor;	
uniform lowp float uPrimLod;	
uniform lowp float uK4;		
uniform lowp float uK5;		
uniform lowp int uAlphaCompareMode;	
uniform lowp ivec2 uFbMonochrome;		
uniform lowp ivec2 uFbFixedAlpha;		
uniform lowp int uEnableAlphaTest;		
uniform lowp int uCvgXAlpha;			
uniform lowp int uAlphaCvgSel;			
uniform lowp float uAlphaTestValue;	
uniform lowp int uDepthSource;			
uniform highp float uPrimDepth;		
uniform mediump vec2 uScreenScale;		
uniform lowp int uScreenSpaceTriangle;	
uniform lowp int uCvgDest; 
uniform lowp int uBlendAlphaMode; 
lowp float cvg; 
uniform lowp ivec4 uBlendMux1;		
uniform lowp int uForceBlendCycle1;
uniform sampler2D uDepthTex;		
uniform lowp int uAlphaDitherMode;	
uniform lowp int uColorDitherMode;	
uniform lowp int uRenderTarget;	
uniform mediump vec2 uDepthScale;	
noperspective IN lowp vec4 vShadeColorNoperspective;	
IN lowp vec4 vShadeColor;	
IN lowp float vNumLights;	
IN highp vec4 vBaryCoords; 
OUT lowp vec4 fragColor;								
lowp vec4 fragColor1;									
#define LAST_FRAG_COLOR vec4(0.0)						
#define LAST_FRAG_ALPHA 1.0							
lowp float snoise();
highp float writeDepth();
void main() 
{			 
  highp float fragDepth = writeDepth();	
  lowp vec4 vec_color;				
  lowp float alpha1;				
  lowp vec3 color1, input_color;	
  lowp vec4 shadeColor = vShadeColorNoperspective;	
#define WRAP(x, low, high) (mod((x)-(low), (high)-(low)) + (low)) 
cvg = 1.0; 

  input_color = shadeColor.rgb;
  vec_color = vec4(input_color, shadeColor.a);
  alpha1 = (vec_color.a );
  color1 = (vec_color.rgb );
  lowp vec4 cmbRes = vec4(color1, alpha1);
  lowp vec4 clampedColor = clamp(cmbRes, 0.0, 1.0);
  fragColor = clampedColor;

  if (uRenderTarget == 1) {					
    fragDepth = fragColor.r;					
  } else if (uRenderTarget == 2) {				
    ivec2 coord = ivec2(gl_FragCoord.xy);		
    if (fragDepth >= texelFetch(uDepthTex, coord, 0).r) discard;	
    fragDepth = fragColor.r;					
  }											
  gl_FragDepth = fragDepth;	
} 

uniform mediump float uNoiseSeed;						
lowp float snoise()									
{														
  highp vec2 coord = floor(gl_FragCoord.xy/uScreenScale);
  highp vec3 p3 = vec3(uNoiseSeed, coord);				
  p3 = fract(p3 * .1031);								
  p3 += dot(p3, p3.zyx + 31.32);						
  return fract((p3.x + p3.y) * p3.z);					
}														
highp float writeDepth()						        									
{																							
  if (uDepthSource != 0) return uPrimDepth;												
  return clamp((gl_FragCoord.z * 2.0 - 1.0) * uDepthScale.s + uDepthScale.t, 0.0, 1.0);	
}																							
)RMGVS";
		ladderB();
		onFboCloneCase(fbo, static_cast<unsigned int>(fboW), static_cast<unsigned int>(fboH));
		swapBisect(fbo, fboW, fboH);
		attrCase("D1-vec4-noscissor", fbo, fboW, fboH, 4, false);
		attrCase("D2-vec2-scissor", fbo, fboW, fboH, 2, true);
		attrCase("D3-vec2-noscissor", fbo, fboW, fboH, 2, false);
		attrCase("D4-vec4-scissor", fbo, fboW, fboH, 4, true);
		dumpFboAttachments(fbo, "FBO2-after-cases");
		drawCase("N0-sentinel-only", a3fs0, a3fs, 4, 0, "aPos", 0xffffffffu, nullptr, setNone, fbo, fboW, fboH);
		drawCase("N1-A3-no-scissor", a1vs, a3fs, 4, 0, "aPos", 0xffffffffu, nullptr, setNone, fbo, fboW, fboH);
		drawCase("A6-glideN64-rect-program8", rectVs.c_str(), rectFs.c_str(), 4, 5, "aRectPosition", 9, "aBaryCoords", setNone, fbo, fboW, fboH);
		// A7: the same as A6, with uRectColor set through glUniform4f instead of glUniform4fv.
		drawCase("A7-rect-program8-uniform4f", rectVs.c_str(), rectFs.c_str(), 4, 5, "aRectPosition", 9, "aBaryCoords", setRectF, fbo, fboW, fboH);
		// A8: a vertex uniform declared FIRST, before uVertexOffset (ordering and offset check).
		const char *a8vs = "uniform highp vec4 uVsColor;\nuniform lowp vec2 uVertexOffset;\nin vec4 aPos;\nout lowp vec4 vColor;\nvoid main() { vColor = uVsColor + vec4(uVertexOffset, 0.0, 0.0) * 0.0; gl_Position = aPos; }\n";
		const char *a8fs = "in lowp vec4 vColor;\nout lowp vec4 fragColor;\nvoid main() { fragColor = vColor; }\n";
		drawCase("A8-vs-uniform-first", a8vs, a8fs, 4, 0, "aPos", 0xffffffffu, nullptr, setGreenVs, fbo, fboW, fboH);
		// B2: cull ON, full-target triangle in both windings, glCullFace BACK/FRONT, glFrontFace CCW/CW.
		cullMatrix(fbo, fboW, fboH);
	}

	static bool uniRequested()
	{
		static const bool requested = [] {
			FILE *f = std::fopen("/vol/external01/wiiu/apps/RMG/present_uni", "rb");
			if (f) std::fclose(f);
			return f != nullptr;
		}();
		return requested;
	}

	/* Present variants (marker present_s): 1 = S1 fresh FBO green sampled in the corner after the copy; 2 = S2 green
	 * constant drawn into FBO2 before the copy and FBO2 texture sampled in the corner after the copy. */
	static int presentVariant()
	{
		int v = 0;
		if (FILE *f = std::fopen("/vol/external01/wiiu/apps/RMG/present_s", "rb")) {
			if (std::fscanf(f, "%d", &v) != 1)
				v = 0;
			std::fclose(f);
		}
		return v;
	}

	static GLuint s_pvVao = 0, s_pvVbo = 0, s_pvGreen = 0, s_pvTex = 0, s_pvFb = 0, s_pvTexTarget = 0;

	static void presentVariantSetup()
	{
		if (s_pvVao != 0)
			return;
		const char *vs = "layout(location = 0) in vec2 aPos;\nlayout(location = 1) in vec2 aUV;\nout vec2 vUV;\nvoid main() { gl_Position = vec4(aPos, 0.0, 1.0); vUV = aUV; }\n";
		const char *fsGreen = "out vec4 fragColor;\nvoid main() { fragColor = vec4(0.0, 1.0, 0.0, 1.0); }\n";
		s_pvGreen = linkProgram("PV-green", vs, fsGreen, 0, "aPos", 1, "aUV");
		s_pvTex = linkProgram("PV-sample", vs, "in vec2 vUV;\nuniform sampler2D uTex;\nout vec4 fragColor;\nvoid main() { fragColor = texture(uTex, vUV); }\n", 0, "aPos", 1, "aUV");
		glGenVertexArrays(1, &s_pvVao);
		glBindVertexArray(s_pvVao);
		glGenBuffers(1, &s_pvVbo);
		glBindBuffer(GL_ARRAY_BUFFER, s_pvVbo);
		glEnableVertexAttribArray(0);
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, nullptr);
		glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, reinterpret_cast<const void *>(8));
		glGenTextures(1, &s_pvTexTarget);
		glBindTexture(GL_TEXTURE_2D, s_pvTexTarget);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glBindTexture(GL_TEXTURE_2D, 0);
		glGenFramebuffers(1, &s_pvFb);
		glBindFramebuffer(GL_FRAMEBUFFER, s_pvFb);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_pvTexTarget, 0);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		OSReport("[probe] PV setup green=%u sample=%u fb=%u\n", s_pvGreen, s_pvTex, s_pvFb);
	}

	/* Fills the whole target with one of two quads: the full target (green fill) or a corner (sampled texture). */
	static void presentVariantDraw(GLuint prog, bool corner, GLuint tex)
	{
		const float full[16] = {-1.0f, -1.0f, 0.0f, 0.0f, 1.0f, -1.0f, 1.0f, 0.0f, -1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
		const float cornerQuad[16] = {0.5f, -1.0f, 0.0f, 0.0f, 1.0f, -1.0f, 1.0f, 0.0f, 0.5f, -0.5f, 0.0f, 1.0f, 1.0f, -0.5f, 1.0f, 1.0f};
		glBindBuffer(GL_ARRAY_BUFFER, s_pvVbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(full), corner ? cornerQuad : full, GL_STATIC_DRAW);
		glUseProgram(prog);
		if (tex != 0) {
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, tex);
			glUniform1i(glGetUniformLocation(prog, "uTex"), 0);
		}
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	}

	void onPresentVariantBefore(unsigned int srcFb)
	{
		if (presentVariant() != 2)
			return;
		presentVariantSetup();
		GLint drawWas = 0, readWas = 0, progWas = 0, vaoWas = 0, viewWas[4] = {0, 0, 0, 0};
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glGetIntegerv(GL_CURRENT_PROGRAM, &progWas);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vaoWas);
		glGetIntegerv(GL_VIEWPORT, viewWas);
		glBindFramebuffer(GL_FRAMEBUFFER, srcFb);
		glViewport(0, 0, 640, 635);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glBindVertexArray(s_pvVao);
		presentVariantDraw(s_pvGreen, false, 0);
		OSReport("[probe] PV S2 green drawn into fb=%u err=0x%x\n", srcFb, static_cast<unsigned int>(glGetError()));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		glViewport(viewWas[0], viewWas[1], viewWas[2], viewWas[3]);
		glUseProgram(static_cast<GLuint>(progWas));
		glBindVertexArray(static_cast<GLuint>(vaoWas));
	}

	void onPresentVariantAfter(unsigned int srcTex, unsigned int drawFb, int dstW, int dstH)
	{
		const int v = presentVariant();
		if (v != 1 && v != 2)
			return;
		presentVariantSetup();
		GLint drawWas = 0, readWas = 0, progWas = 0, vaoWas = 0, texWas = 0, viewWas[4] = {0, 0, 0, 0};
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glGetIntegerv(GL_CURRENT_PROGRAM, &progWas);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vaoWas);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &texWas);
		glGetIntegerv(GL_VIEWPORT, viewWas);
		GLuint sampled = srcTex;
		if (v == 1) {
			glBindFramebuffer(GL_FRAMEBUFFER, s_pvFb);
			glViewport(0, 0, 64, 64);
			glDisable(GL_SCISSOR_TEST);
			glDisable(GL_BLEND);
			glDisable(GL_DEPTH_TEST);
			glDisable(GL_CULL_FACE);
			glBindVertexArray(s_pvVao);
			presentVariantDraw(s_pvGreen, false, 0);
			sampled = s_pvTexTarget;
		}
		glBindFramebuffer(GL_FRAMEBUFFER, drawFb);
		glViewport(0, 0, dstW, dstH);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glBindVertexArray(s_pvVao);
		presentVariantDraw(s_pvTex, true, sampled);
		OSReport("[probe] PV S%d corner sampled tex=%u draw=%u err=0x%x\n", v, sampled, drawFb, static_cast<unsigned int>(glGetError()));
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texWas));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		glViewport(viewWas[0], viewWas[1], viewWas[2], viewWas[3]);
		glUseProgram(static_cast<GLuint>(progWas));
		glBindVertexArray(static_cast<GLuint>(vaoWas));
	}

	void onPresentCopy(unsigned int readFb, unsigned int texName, int x0, int y0, int x1, int y1)
	{
		static std::atomic<unsigned int> s_copies{0};
		const unsigned int n = s_copies.fetch_add(1);
		s_copiesDone.fetch_add(1);
		s_drawsInPresent.store(0);
		if (n < 5 && texName != 0) {
			GLint minF = 0, magF = 0, wrapS = 0, wrapT = 0, texWas = 0;
			glGetIntegerv(GL_TEXTURE_BINDING_2D, &texWas);
			glBindTexture(GL_TEXTURE_2D, texName);
			glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &minF);
			glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &magF);
			glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrapS);
			glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &wrapT);
			glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texWas));
			OSReport("[probe] present copy #%u readFb=%u tex=%u min=0x%x mag=0x%x wrap=0x%x,0x%x src=%d,%d,%d,%d\n",
			         n, readFb, texName, minF, magF, wrapS, wrapT, x0, y0, x1, y1);
		}
		if ((selfTestRequested() || selfTest2Requested() || texRequested()) && n == 0)
			textureUploadSelfTest();
		if (uniRequested() && n == 0 && readFb != 0)
			uniformProbe(readFb, 640, 635);
		if (texRequested() && n == 0) {
			GLint bound = 0;
			glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
			GLint fw = 0, fh = 0;
			glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texName));
			glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &fw);
			glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &fh);
			glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(bound));
			textureProbe(static_cast<GLuint>(bound), s_gradientTex, readFb, fw, fh);
		}
		if (selfTest2Requested() && n < 60 && readFb != 0)
			plainFillQuadrants(readFb, x0 < x1 ? x0 : x1, y0 < y1 ? y0 : y1, x0 < x1 ? x1 : x0, y0 < y1 ? y1 : y0);
		if (selfTestRequested() && n < 60 && readFb != 0)
			selfTestFill(readFb, x0 < x1 ? x0 : x1, y0 < y1 ? y0 : y1, x0 < x1 ? x1 : x0, y0 < y1 ? y1 : y0);
		if (readFb != 0)
			samplePresentGrid(readFb, x0, y0, x1, y1);
		if (n % 60 == 0)
			OSReport("[probe] present #%u at %u ms\n", n, static_cast<unsigned int>(OSTicksToMilliseconds(OSGetTime())));
	}

	void drainBeforeBlit()
	{
		static std::atomic<unsigned int> s_drained{0};
		for (int bound = 0; bound < 64; ++bound) {
			const GLenum err = ptrGetError();
			if (err == GL_NO_ERROR)
				break;
			const unsigned int n = s_drained.fetch_add(1);
			if (n < 20)
				OSReport("[probe] stale GL error 0x%x drained before glBlitFramebuffer (#%u)\n",
				         static_cast<unsigned int>(err), n);
		}
	}
	void onPresentColours(unsigned int fill, const float *blend, const float *env, const float *prim)
	{
		if (gridOnly())
			return;
		static std::atomic<unsigned int> s_colours{0};
		if (s_colours.fetch_add(1) >= 3)
			return;
		OSReport("[probe] colours fill=%08x blend=%.3f,%.3f,%.3f,%.3f env=%.3f,%.3f,%.3f,%.3f prim=%.3f,%.3f,%.3f,%.3f\n",
		         fill, blend[0], blend[1], blend[2], blend[3], env[0], env[1], env[2], env[3], prim[0], prim[1], prim[2], prim[3]);
	}
	/* Clear hook (after glClearBufferfv): the first 3 seconds of clears with colour, scissor and draw framebuffer; the grid
	 * of the draw target after the first 3 clears. */
	void onViewportUpdate(int x, int y, int w, int h, float sx, float sy, const float *vscale, const float *vtrans,
	                      unsigned int texW, unsigned int texH, unsigned int fbo)
	{
		if (gridOnly())
			return;
		static std::atomic<unsigned int> s_vp{0};
		if (s_vp.fetch_add(1) >= 5)
			return;
		OSReport("[probe] viewport update #%u glViewport=%d,%d,%d,%d scale=%.3f,%.3f target fbo=%u %ux%u\n",
		         s_vp.load() - 1, x, y, w, h, sx, sy, fbo, texW, texH);
		OSReport("[probe] viewport gSP vscale=%.3f,%.3f,%.3f,%.3f vtrans=%.3f,%.3f,%.3f,%.3f\n",
		         vscale[0], vscale[1], vscale[2], vscale[3], vtrans[0], vtrans[1], vtrans[2], vtrans[3]);
	}

	/* Solid rectangle in the default framebuffer (window coordinates, bottom-left origin), plain shader, state restored. */
	static void solidRectDefault(GLint x, GLint y, GLint w, GLint h, float r, float g, float b, float a)
	{
		static GLuint s_prog = 0, s_vbo = 0, s_vao = 0;
		if (s_prog == 0) {
			s_prog = compileRawProgram("uniform vec4 uColor;\nout vec4 fragColor;\nvoid main() { fragColor = uColor; }\n");
			glGenVertexArrays(1, &s_vao);
			glBindVertexArray(s_vao);
			glGenBuffers(1, &s_vbo);
			glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
			const float tri[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
			glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
			glEnableVertexAttribArray(0);
			glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
		}
		if (s_prog == 0)
			return;
		GLint readWas = 0, drawWas = 0, progWas = 0, vaoWas = 0, viewWas[4] = {0, 0, 0, 0};
		const GLboolean scissorWas = glIsEnabled(GL_SCISSOR_TEST);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		glGetIntegerv(GL_CURRENT_PROGRAM, &progWas);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vaoWas);
		glGetIntegerv(GL_VIEWPORT, viewWas);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glBindVertexArray(s_vao);
		glUseProgram(s_prog);
		glUniform4f(glGetUniformLocation(s_prog, "uColor"), r, g, b, a);
		glViewport(x, y, w, h);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glViewport(viewWas[0], viewWas[1], viewWas[2], viewWas[3]);
		if (scissorWas) glEnable(GL_SCISSOR_TEST);
		glUseProgram(static_cast<GLuint>(progWas));
		glBindVertexArray(static_cast<GLuint>(vaoWas));
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
	}

	void onFbCleared(unsigned int fbo, unsigned int w, unsigned int h)
	{
		if (gridOnly())
			return;
		static std::atomic<unsigned int> s_n{0};
		if (s_n.fetch_add(1) >= 2)
			return;
		OSReport("[probe] FBO cleared fbo=%u %ux%u\n", fbo, w, h);
		dumpGridRows(fbo, static_cast<int>(w), static_cast<int>(h), "after-fb-clear");
	}

	/* Copy destination (TV pixels, bottom-left origin) and the viewport in use; draws a magenta 8 px border around it
	 * (default framebuffer, after the copy) so the placement can be seen on the screen. Logs once per second at most. */
	void onCopyDst(int x0, int y0, int x1, int y1, int tvW, int tvH)
	{
		static std::atomic<unsigned int> s_n{0};
		if (s_n.fetch_add(1) >= 2)
			return;
		GLint vp[4] = {0, 0, 0, 0};
		glGetIntegerv(GL_VIEWPORT, vp);
		OSReport("[probe] copy dst=%d,%d..%d,%d tv=%dx%d viewport=%d,%d,%dx%d\n", x0, y0, x1, y1, tvW, tvH, vp[0], vp[1], vp[2], vp[3]);
		const int b = 8;
		solidRectDefault(x0, y0, x1 - x0, b, 1, 0, 1, 1);
		solidRectDefault(x0, y1 - b, x1 - x0, b, 1, 0, 1, 1);
		solidRectDefault(x0, y0, b, y1 - y0, 1, 0, 1, 1);
		solidRectDefault(x1 - b, y0, b, y1 - y0, 1, 0, 1, 1);
	}

	void onClearColor(float r, float g, float b, float a)
	{
		static std::atomic<unsigned int> s_clears{0};
		const unsigned int n = s_clears.fetch_add(1);
		const OSTime now = OSGetTime();
		if (s_clearT0 == 0)
			s_clearT0 = now;
		if (OSTicksToMilliseconds(now - s_clearT0) > 3000)
			return;
		GLint drawFb = 0, scissorOn = 0, box[4] = {0, 0, 0, 0};
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFb);
		scissorOn = glIsEnabled(GL_SCISSOR_TEST);
		glGetIntegerv(GL_SCISSOR_BOX, box);
		if (s_clearsLogged.fetch_add(1) < 200)
			OSReport("[probe] clear #%u colour=%.3f,%.3f,%.3f,%.3f drawFb=%d scissor=%d box=%d,%d,%d,%d\n",
			         n, r, g, b, a, drawFb, scissorOn, box[0], box[1], box[2], box[3]);
		if (n < 3)
			dumpGridRows(static_cast<unsigned int>(drawFb), 640, 480, "after-clear");
	}

	/* Copy shader probe: program, its active uniforms with values, the quad corners and the bound texture (first copy and
	 * copy #60 only). */
	void onCopyProgram(float c0x, float c0y, float c0s, float c0t, float c3x, float c3y, float c3s, float c3t)
	{
		static std::atomic<unsigned int> s_copies{0};
		const unsigned int n = s_copies.fetch_add(1);
		if (!(n == 0 || n == 60))
			return;
		GLint prog = 0, uniforms = 0, texWas = 0, texW = 0, texH = 0;
		glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
		glGetProgramiv(static_cast<GLuint>(prog), GL_ACTIVE_UNIFORMS, &uniforms);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &texWas);
		glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &texW);
		glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &texH);
		OSReport("[probe] copy #%u prog=%d uniforms=%d tex2d=%d size=%dx%d corners 0=(%.1f,%.1f,%.3f,%.3f) 3=(%.1f,%.1f,%.3f,%.3f)\n",
		         n, prog, uniforms, texWas, texW, texH, c0x, c0y, c0s, c0t, c3x, c3y, c3s, c3t);
		for (GLint i = 0; i < uniforms && i < 40; ++i) {
			char name[64] = {0};
			GLint len = 0, size = 0;
			GLenum type = 0;
			glGetActiveUniform(static_cast<GLuint>(prog), static_cast<GLuint>(i), sizeof(name), &len, &size, &type, name);
			const GLint loc = glGetUniformLocation(static_cast<GLuint>(prog), name);
			if (type == GL_FLOAT) {
				GLfloat v[4] = {0, 0, 0, 0};
				glGetUniformfv(static_cast<GLuint>(prog), loc, v);
				OSReport("[probe] copy uniform %s type=0x%x f=%.4f\n", name, static_cast<unsigned int>(type), v[0]);
			} else if (type == GL_FLOAT_VEC2 || type == GL_FLOAT_VEC4) {
				GLfloat v[4] = {0, 0, 0, 0};
				glGetUniformfv(static_cast<GLuint>(prog), loc, v);
				OSReport("[probe] copy uniform %s type=0x%x v=%.4f,%.4f,%.4f,%.4f\n", name, static_cast<unsigned int>(type),
				         v[0], v[1], v[2], v[3]);
			} else if (type == GL_INT || type == GL_SAMPLER_2D) {
				GLint v = 0;
				glGetUniformiv(static_cast<GLuint>(prog), loc, &v);
				OSReport("[probe] copy uniform %s type=0x%x i=%d\n", name, static_cast<unsigned int>(type), v);
			} else {
				OSReport("[probe] copy uniform %s type=0x%x (not read)\n", name, static_cast<unsigned int>(type));
			}
		}
	}

	/* Raw GL sampling test (bypasses the GLideN64 copy program): draws the FBO2 colour texture into a 200x200 viewport at
	 * the top left of the TV, and the 64x64 gradient next to it, with a minimal shader pair. Once, after the first copy. */
	void rawSampleTest(unsigned int fboTex, unsigned int tvHeight)
	{
		static std::atomic<unsigned int> s_runs{0};
		if (fboTex == 0 || s_gradientTex == 0)
			return;
		if (!selfTest2Requested() && s_runs.fetch_add(1) != 0)
			return; /* once, unless experiment H is on (then after every copy) */
		const char *vsSrc = "in vec2 aPos;\nout vec2 vUV;\nvoid main() { vUV = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.0, 1.0); }\n";
		const char *fsSrc = "uniform sampler2D uTex;\nin vec2 vUV;\nout vec4 fragColor;\nvoid main() { fragColor = texture(uTex, vUV); }\n";
		GLuint vs = glCreateShader(GL_VERTEX_SHADER), fs = glCreateShader(GL_FRAGMENT_SHADER), prog = glCreateProgram();
		glShaderSource(vs, 1, &vsSrc, nullptr);
		glCompileShader(vs);
		glShaderSource(fs, 1, &fsSrc, nullptr);
		glCompileShader(fs);
		glAttachShader(prog, vs);
		glAttachShader(prog, fs);
		glBindAttribLocation(prog, 0, "aPos");
		glLinkProgram(prog);
		GLint linked = 0;
		glGetProgramiv(prog, GL_LINK_STATUS, &linked);
		OSReport("[probe] raw sample test: fboTex=%u gradTex=%u tvH=%u linked=%d\n", fboTex, s_gradientTex, tvHeight, linked);
		if (!linked)
			return;
		GLint progWas = 0, vaoWas = 0, texWas = 0, readWas = 0, drawWas = 0, scissorWas = 0;
		glGetIntegerv(GL_CURRENT_PROGRAM, &progWas);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vaoWas);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &texWas);
		glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readWas);
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawWas);
		scissorWas = glIsEnabled(GL_SCISSOR_TEST);
		GLuint vao = 0, vbo = 0;
		glGenVertexArrays(1, &vao);
		glBindVertexArray(vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		const float tri[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
		glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glUseProgram(prog);
		const GLint uTex = glGetUniformLocation(prog, "uTex");
		glActiveTexture(GL_TEXTURE0);
		glUniform1i(uTex, 0);
		const GLint y = static_cast<GLint>(tvHeight) - 200;
		glViewport(0, y, 200, 200);
		glBindTexture(GL_TEXTURE_2D, fboTex);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glViewport(200, y, 200, 200);
		glBindTexture(GL_TEXTURE_2D, s_gradientTex);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		/* Restore. */
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texWas));
		glUseProgram(static_cast<GLuint>(progWas));
		glBindVertexArray(static_cast<GLuint>(vaoWas));
		glDeleteBuffers(1, &vbo);
		glDeleteVertexArrays(1, &vao);
		glDeleteProgram(prog);
		glDeleteShader(vs);
		glDeleteShader(fs);
		if (scissorWas) glEnable(GL_SCISSOR_TEST);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readWas));
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawWas));
	}

	void onCopyFallback(unsigned int drawFb)
	{
		if (gridOnly())
			return;
		static std::atomic<unsigned int> s_fallbacks{0};
		const unsigned int n = s_fallbacks.fetch_add(1);
		if (n < 10)
			OSReport("[probe] copyTexturedRect fallback #%u draw=%u (blit rejected)\n", n, drawFb);
	}
	void onDlistCmd(unsigned int pc, unsigned int w0, unsigned int w1)
	{
		if (gridOnly())
			return;
		static std::atomic<unsigned int> s_cmds{0};
		if (s_cmds.fetch_add(1) < 3)
			OSReport("[probe] dlist cmd pc=0x%08x w0=0x%08x (cmd 0x%02x) w1=0x%08x\n", pc, w0, w0 >> 24, w1);
	}

	void onViewport(const unsigned char *raw, const float *vscale, const float *vtrans)
	{
		if (gridOnly())
			return;
		static std::atomic<unsigned int> s_viewports{0};
		if (s_viewports.fetch_add(1) >= 5)
			return;
		OSReport("[probe] viewport raw16: %02x%02x %02x%02x %02x%02x %02x%02x %02x%02x %02x%02x %02x%02x %02x%02x\n",
		         raw[0], raw[1], raw[2], raw[3], raw[4], raw[5], raw[6], raw[7],
		         raw[8], raw[9], raw[10], raw[11], raw[12], raw[13], raw[14], raw[15]);
		OSReport("[probe] viewport vscale=%.2f,%.2f,%.2f,%.2f vtrans=%.2f,%.2f,%.2f,%.2f\n",
		         vscale[0], vscale[1], vscale[2], vscale[3], vtrans[0], vtrans[1], vtrans[2], vtrans[3]);
	}

	void onFrameBufferInit(unsigned int addr, unsigned int width, unsigned int height, float scale,
	                       unsigned int size, unsigned int format, unsigned int texW, unsigned int texH,
	                       unsigned int viWidth, unsigned int viHeight, unsigned int viStatus,
	                       unsigned int viXScale, unsigned int viYScale, unsigned int viVStart,
	                       unsigned int viHStart, unsigned int ciWidth, unsigned int ciAddress,
	                       float winScaleX, float winScaleY, unsigned int winW, unsigned int winH)
	{
		if (gridOnly())
			return;
		static std::atomic<unsigned int> s_fbInits{0};
		if (s_fbInits.fetch_add(1) >= 10)
			return;
		OSReport("[probe] fb_init #%u addr=%08x w=%u h=%u scale=%.3f size=%u fmt=%u tex=%ux%u\n",
		         s_fbInits.load(), addr, width, height, scale, size, format, texW, texH);
		OSReport("[probe] fb_init VI w=%u h=%u status=%08x xscale=%08x yscale=%08x vstart=%08x hstart=%08x\n",
		         viWidth, viHeight, viStatus, viXScale, viYScale, viVStart, viHStart);
		OSReport("[probe] fb_init colorImage w=%u addr=%08x win scale=%.3f,%.3f win=%ux%u\n",
		         ciWidth, ciAddress, winScaleX, winScaleY, winW, winH);
	}
}
#endif
