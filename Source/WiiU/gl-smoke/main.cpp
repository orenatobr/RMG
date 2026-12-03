// Wii U smoke test for the GL backend (gx2gl + CafeGLSL).
// NOTE: fragment outputs MUST carry an explicit layout(location = N). Without it CafeGLSL emits a wrong
// cb_shader_mask (0xf1) and everything renders black.
// Original description: compiles GLSL 330 at runtime (CafeGLSL), draws a triangle, logs GL state.
#include <gl/gl.h>
#include <gx2gl/present.h>
#include <coreinit/debug.h>
#include <whb/proc.h>
#include <cstdio>
#include <cstring>
#include <string>

// Three variants isolate where vertex color is lost: A = constant in the pixel shader,
// B = constant in the vertex shader passed through a varying, C = per-vertex attribute passed through a varying.
// XOFF shifts each triangle so all three are visible in one frame.
static const char *kVsB = R"(#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec3 aCol;
out vec3 vCol;
void main() { vCol = XCOL; gl_Position = vec4(aPos * 0.3 + vec2(XOFF, 0.0), 0.0, 1.0); }
)";
static const char *kFsVarying = R"(#version 330 core
in vec3 vCol;
layout(location = 0) out vec4 oColor;
void main() { oColor = vec4(vCol, 1.0); }
)";
static const char *kFsConst = R"(#version 330 core
in vec3 vCol;
layout(location = 0) out vec4 oColor;
void main() { oColor = vec4(0.0, 1.0, 0.0, 1.0); }
)";

static std::string subst(std::string src, const char *key, const char *value)
{
    size_t pos = src.find(key);
    if (pos != std::string::npos) src.replace(pos, strlen(key), value);
    return src;
}

static GLuint compile(GLenum type, const char *src)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    char log[512] = {};
    glGetShaderInfoLog(s, sizeof(log), nullptr, log);
    OSReport("[smoke] shader type=0x%x ok=%d log=%s\n", type, ok, log);
    return s;
}

int main()
{
    GX2GL_Context ctx = GX2GL_CreateContext();
    if (!ctx) { OSReport("[smoke] FAIL: GX2GL_CreateContext\n"); return 1; }
    OSReport("[smoke] GL_VERSION=%s RENDERER=%s\n", (const char *)glGetString(GL_VERSION), (const char *)glGetString(GL_RENDERER));

    auto makeProg = [](const char *xcol, const char *xoff, const char *fs) {
        GLuint prog = glCreateProgram();
        glAttachShader(prog, compile(GL_VERTEX_SHADER, subst(subst(kVsB, "XCOL", xcol), "XOFF", xoff).c_str()));
        glAttachShader(prog, compile(GL_FRAGMENT_SHADER, fs));
        glLinkProgram(prog);
        GLint linked = 0;
        glGetProgramiv(prog, GL_LINK_STATUS, &linked);
        OSReport("[smoke] link ok=%d glError=0x%x\n", linked, glGetError());
        return prog;
    };
    GLuint progA = makeProg("vec3(0.0)", "-0.65", kFsConst);                  // A: constant green from the PS
    GLuint progB = makeProg("vec3(1.0, 0.0, 0.0)", "0.0", kFsVarying);        // B: constant red via varying
    GLuint progC = makeProg("aCol", "0.65", kFsVarying);                      // C: attribute via varying

    const float verts[] = { -0.6f, -0.6f, 1, 0, 0,   0.6f, -0.6f, 0, 1, 0,   0.0f, 0.7f, 0, 0, 1 };
    GLuint vao = 0, vbo = 0;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void *)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void *)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    int frame = 0;
    while (WHBProcIsRunning()) {
        glClearColor(0.20f, 0.05f, 0.35f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        const GLuint progs[3] = {progA, progB, progC};
        for (GLuint p : progs) {
            glUseProgram(p);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        GX2GL_Present();
        if (++frame % 120 == 0) OSReport("[smoke] frame %d glError=0x%x\n", frame, glGetError());
    }
    GX2GL_DeleteContext(ctx);
    return 0;
}
