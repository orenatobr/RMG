// Wii U GL grid test (gx2gl + CafeGLSL, no emulator). Not part of the default build.
// Every cell has a left half drawn with a constant reference colour and a right half drawn by the feature under test.
// A cell passes when both halves look the same on the TV. The log maps each cell index to its name and expected colour,
// and lists every active uniform with its gx2gl location.
//
// Known failures under Cemu 2.6 with the patched gx2gl (all other cells pass):
//   T4, T8, T9, T10: texelFetch with a constant, non zero coordinate returns black. Dynamic coordinates work.
//   F7: glBlitFramebuffer from a texture target to the TV buffer reports GL_INVALID_OPERATION.
#include <gl/gl.h>
#include <gx2gl/present.h>
#include <coreinit/debug.h>
#include <whb/proc.h>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace {

// Vertex layout that mirrors the GLideN64 SPVertex stride: position at 0, float colour at 16, byte colour at 48.
struct GridVertex {
    float pos[2];
    float spare0[2];
    float col[4];
    unsigned char spare1[16];
    unsigned char bcol[4];
};
static_assert(sizeof(GridVertex) == 52, "grid vertex must match the SPVertex stride");

const int kCols = 6;
const int kRows = 9;

const char *kVsHead =
    "#version 330 core\n"
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec4 aCol;\n"
    "layout(location = 2) in vec4 aBCol;\n"
    "out vec4 vCol;\n";

const char *kFsHead =
    "#version 330 core\n"
    "in vec4 vCol;\n"
    "layout(location = 0) out vec4 oColor;\n";

struct Test {
    const char *name;
    const char *vsDecl;
    const char *vsBody;
    const char *fsDecl;
    const char *fsBody;
    float expect[3];
    std::function<void(GLuint)> setup;
    int kind; // 0 plain, 1 blend, 2 depth, 3 reuse, 4 render to texture
};

GLenum texUnit(int n) { return (GLenum)(GL_TEXTURE0 + n); }

GLint uloc(GLuint p, const char *n) {
    GLint l = glGetUniformLocation(p, n);
    return l;
}

GLuint buildProgram(const char *name, const std::string &vs, const std::string &fs) {
    GLuint v = glCreateShader(GL_VERTEX_SHADER);
    const char *vsrc = vs.c_str();
    glShaderSource(v, 1, &vsrc, nullptr);
    glCompileShader(v);
    GLuint f = glCreateShader(GL_FRAGMENT_SHADER);
    const char *fsrc = fs.c_str();
    glShaderSource(f, 1, &fsrc, nullptr);
    glCompileShader(f);
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLint linked = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &linked);
    char log[512] = {};
    glGetProgramInfoLog(p, sizeof(log), nullptr, log);
    OSReport("[grid] prog %s id=%u linked=%d err=0x%x log=%s\n", name, p, linked, glGetError(), log);
    GLint n = 0;
    glGetProgramiv(p, GL_ACTIVE_UNIFORMS, &n);
    for (GLint i = 0; i < n; ++i) {
        char un[64] = {};
        GLsizei len = 0;
        GLint size = 0;
        GLenum type = 0;
        glGetActiveUniform(p, i, sizeof(un), &len, &size, &type, un);
        OSReport("[grid]   uniform %s size=%d type=0x%x loc=%d\n", un, size, type, glGetUniformLocation(p, un));
    }
    return p;
}

std::string vsFor(const char *decl, const char *body) {
    return std::string(kVsHead) + (decl ? decl : "") + "\nvoid main() {\n" + body +
           "\ngl_Position = vec4(aPos, 0.0, 1.0);\n}\n";
}

std::string fsFor(const char *decl, const char *body) {
    return std::string(kFsHead) + (decl ? decl : "") + "\nvoid main() {\n" + body + "\n}\n";
}

std::string constFs(float r, float g, float b, float a) {
    char body[160];
    snprintf(body, sizeof(body), "oColor = vec4(%.4f, %.4f, %.4f, %.4f);", r, g, b, a);
    return fsFor("", body);
}

std::string depthFs(float r, float g, float b, float d) {
    char body[200];
    snprintf(body, sizeof(body), "oColor = vec4(%.4f, %.4f, %.4f, 1.0);\ngl_FragDepth = %.4f;", r, g, b, d);
    return fsFor("", body);
}

// Draws one quad (two triangles) with the grid vertex layout in NDC.
void drawRect(float x0, float x1, float y0, float y1) {
    GridVertex v[6];
    const float xs[6] = {x0, x1, x1, x0, x1, x0};
    const float ys[6] = {y0, y0, y1, y0, y1, y1};
    for (int i = 0; i < 6; ++i) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].pos[0] = xs[i];
        v[i].pos[1] = ys[i];
        v[i].col[0] = 0.4f; v[i].col[1] = 0.7f; v[i].col[2] = 0.2f; v[i].col[3] = 1.0f;
        v[i].bcol[0] = 102; v[i].bcol[1] = 178; v[i].bcol[2] = 51; v[i].bcol[3] = 255;
    }
    glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

GLuint makeTexture(GLsizei w, GLsizei h, GLint internal, GLenum fmt, GLenum type, const void *data, GLenum unit) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glActiveTexture(unit);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, fmt, type, data);
    OSReport("[grid] texture %u %dx%d internal=0x%x err=0x%x\n", t, w, h, internal, glGetError());
    return t;
}

} // namespace

int main() {
    GX2GL_Context ctx = GX2GL_CreateContext();
    if (!ctx) { OSReport("[grid] FAIL: GX2GL_CreateContext\n"); return 1; }
    OSReport("[grid] GL_VERSION=%s\n", (const char *)glGetString(GL_VERSION));

    // Textures. Texel values are chosen so that each channel is distinct.
    const unsigned char tex8[4 * 4] = {51, 153, 230, 255, 230, 25, 102, 255, 76, 204, 25, 255, 128, 128, 128, 255};
    const unsigned char tex8x3[9 * 4] = {
        10, 10, 10, 255, 20, 20, 20, 255, 30, 30, 30, 255,
        40, 40, 40, 255, 204, 51, 102, 255, 60, 60, 60, 255,
        70, 70, 70, 255, 80, 80, 80, 255, 90, 90, 90, 255};
    const unsigned char red1x1[4] = {255, 0, 0, 255};
    // RGBA4 texel r=3 g=9 b=14 a=15 packed as R in the top nibble.
    const unsigned short tex4 = (unsigned short)((3 << 12) | (9 << 8) | (14 << 4) | 15);
    // RGB5_A1 texel r=6 g=18 b=28 a=1.
    const unsigned short tex5 = (unsigned short)((6 << 11) | (18 << 6) | (28 << 1) | 1);
    GLuint texA = makeTexture(2, 2, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, tex8, GL_TEXTURE0);
    GLuint texB = makeTexture(1, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, red1x1, texUnit(2));
    GLuint tex4Id = makeTexture(1, 1, GL_RGBA4, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, &tex4, texUnit(3));
    GLuint tex5Id = makeTexture(1, 1, GL_RGB5_A1, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, &tex5, texUnit(4));
    GLuint tex3x3 = makeTexture(3, 3, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, tex8x3, texUnit(5));

    // Mipmapped 16x16 texture: level 0 red, level 1 green, level 2 blue, uploaded like GLideN64 does (level by level).
    GLuint texMip = makeTexture(1, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, red1x1, texUnit(7));
    {
        std::vector<unsigned char> level;
        const unsigned char colors[3][4] = {{255, 0, 0, 255}, {0, 255, 0, 255}, {0, 0, 255, 255}};
        for (int l = 0; l < 3; ++l) {
            const int size = 16 >> l;
            level.assign((size_t)size * size * 4, 0);
            for (size_t i = 0; i < level.size(); ++i) level[i] = colors[l][i % 4];
            glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, level.data());
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 2);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
        OSReport("[grid] mip texture err=0x%x\n", glGetError());
    }

    const float kUV[2] = {0.25f, 0.25f};
    std::vector<Test> tests = {
        {"control const green", "", "vCol = vec4(1.0);", "", "oColor = vec4(0.0, 1.0, 0.0, 1.0);", {0.0f, 1.0f, 0.0f}, nullptr, 0},
        {"U1 vs vec2 then vec4", "uniform vec2 uP;\nuniform vec4 uC;", "vCol = vec4(uC.rgb, step(-100.0, uP.x));", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform2f(uloc(p, "uP"), 0.9f, 0.8f); glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f); }, 0},
        {"U2 vs vec4 then vec2", "uniform vec4 uC;\nuniform vec2 uP;", "vCol = vec4(uC.rgb, step(-100.0, uP.x));", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform2f(uloc(p, "uP"), 0.9f, 0.8f); glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f); }, 0},
        {"U3 vs vec4 only", "uniform vec4 uC;", "vCol = vec4(uC.rgb, 1.0);", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f); }, 0},
        {"U4 vs float then vec4", "uniform float uS;\nuniform vec4 uC;", "vCol = vec4(uC.rgb, uS);", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform1f(uloc(p, "uS"), 1.0f); glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f); }, 0},
        {"U5 vs vec2 vec3 vec4", "uniform vec2 uP;\nuniform vec3 uD;\nuniform vec4 uC;", "vCol = vec4(uC.rgb * step(-100.0, uD.x), step(-100.0, uP.x));", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform2f(uloc(p, "uP"), 0.9f, 0.8f); glUniform3f(uloc(p, "uD"), 0.6f, 0.6f, 0.6f); glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f); }, 0},
        {"U6 vs int and ivec4", "uniform int uI;\nuniform ivec4 uIV;", "vCol = vec4(vec3(uIV.rgb) / 255.0, step(-100.0, float(uI)));", "", "oColor = vCol;", {25.0f / 255.0f, 76.0f / 255.0f, 127.0f / 255.0f},
         [](GLuint p) { glUniform1i(uloc(p, "uI"), 3); glUniform4i(uloc(p, "uIV"), 25, 76, 127, 200); }, 0},
        {"U7 vs vec4 array", "uniform vec4 uArr[2];", "vCol = vec4(uArr[1].rgb, 1.0);", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { const float v[8] = {0.6f, 0.6f, 0.6f, 0.6f, 0.1f, 0.3f, 0.5f, 0.7f}; glUniform4fv(uloc(p, "uArr"), 2, v); }, 0},
        {"U8 fs vec2 then vec4", "", "vCol = vec4(1.0);", "uniform vec2 uP;\nuniform vec4 uC;", "oColor = vec4(uC.rgb, step(-100.0, uP.x));", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform2f(uloc(p, "uP"), 0.9f, 0.8f); glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f); }, 0},
        {"U9 fs vec4 then vec2", "", "vCol = vec4(1.0);", "uniform vec4 uC;\nuniform vec2 uP;", "oColor = vec4(uC.rgb, step(-100.0, uP.x));", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform2f(uloc(p, "uP"), 0.9f, 0.8f); glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f); }, 0},
        {"T1 rgba8 texture()", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;\nuniform vec2 uUV;", "oColor = texture(uTex, uUV);", {0.2f, 0.6f, 0.9f},
         [texA, kUV](GLuint p) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texA); glUniform1i(uloc(p, "uTex"), 0); glUniform2f(uloc(p, "uUV"), kUV[0], kUV[1]); }, 0},
        {"T2 rgba4 texture()", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;\nuniform vec2 uUV;", "oColor = texture(uTex, uUV);", {0.2f, 0.6f, 14.0f / 15.0f},
         [tex4Id, kUV](GLuint p) { glActiveTexture(texUnit(3)); glBindTexture(GL_TEXTURE_2D, tex4Id); glUniform1i(uloc(p, "uTex"), 3); glUniform2f(uloc(p, "uUV"), kUV[0], kUV[1]); }, 0},
        {"T3 rgb5_a1 texture()", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;\nuniform vec2 uUV;", "oColor = texture(uTex, uUV);", {6.0f / 31.0f, 18.0f / 31.0f, 28.0f / 31.0f},
         [tex5Id, kUV](GLuint p) { glActiveTexture(texUnit(4)); glBindTexture(GL_TEXTURE_2D, tex5Id); glUniform1i(uloc(p, "uTex"), 4); glUniform2f(uloc(p, "uUV"), kUV[0], kUV[1]); }, 0},
        {"T4 npot texelFetch", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "oColor = texelFetch(uTex, ivec2(1, 1), 0);", {0.8f, 0.2f, 0.4f},
         [tex3x3](GLuint p) { glActiveTexture(texUnit(5)); glBindTexture(GL_TEXTURE_2D, tex3x3); glUniform1i(uloc(p, "uTex"), 5); }, 0},
        {"T5 two texture units","", "vCol = vec4(1.0);", "uniform sampler2D uTexA;\nuniform sampler2D uTexB;\nuniform vec2 uUV;", "oColor = texture(uTexB, uUV);", {0.2f, 0.6f, 0.9f},
         [texA, texB, kUV](GLuint p) {
             glActiveTexture(texUnit(2)); glBindTexture(GL_TEXTURE_2D, texB);
             glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texA);
             glUniform1i(uloc(p, "uTexA"), 2); glUniform1i(uloc(p, "uTexB"), 0);
             glUniform2f(uloc(p, "uUV"), kUV[0], kUV[1]); }, 0},
        {"A1 float colour attribute", "", "vCol = aCol;", "", "oColor = vCol;", {0.4f, 0.7f, 0.2f}, nullptr, 0},
        {"A2 byte colour attribute", "", "vCol = aBCol;", "", "oColor = vCol;", {0.4f, 0.7f, 0.2f}, nullptr, 0},
        {"B1 blend src alpha", "", "vCol = vec4(1.0);", "", "oColor = vec4(1.0, 0.0, 0.0, 0.5);", {0.5f, 0.0f, 0.5f}, nullptr, 1},
        {"B2 blend add", "", "vCol = vec4(1.0);", "", "oColor = vec4(0.2, 0.3, 0.0, 1.0);", {0.2f, 0.3f, 0.5f}, nullptr, 1},
        {"D1 depth hides far", "", "vCol = vec4(1.0);", "", "oColor = vec4(0.0);", {0.0f, 0.0f, 1.0f}, nullptr, 2},
        {"D2 depth closer wins", "", "vCol = vec4(1.0);", "", "oColor = vec4(0.0);", {0.0f, 1.0f, 0.0f}, nullptr, 2},
        {"U10 vs five vec4 uniforms", "uniform vec2 uP;\nuniform vec4 uC;\nuniform vec4 uD;\nuniform vec4 uE;\nuniform vec4 uF;",
         "vCol = vec4(uC.rgb, step(-100.0, uP.x) * step(-100.0, uD.x + uE.y + uF.z));", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform2f(uloc(p, "uP"), 0.9f, 0.8f); glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f);
             glUniform4f(uloc(p, "uD"), 0.2f, 0.2f, 0.2f, 0.2f); glUniform4f(uloc(p, "uE"), 0.3f, 0.3f, 0.3f, 0.3f); glUniform4f(uloc(p, "uF"), 0.4f, 0.4f, 0.4f, 0.4f); }, 0},
        {"U11 vs vec3 vec2 vec4", "uniform vec3 uD;\nuniform vec2 uP;\nuniform vec4 uC;", "vCol = vec4(uC.rgb * step(-100.0, uD.x), step(-100.0, uP.x));", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform3f(uloc(p, "uD"), 0.6f, 0.6f, 0.6f); glUniform2f(uloc(p, "uP"), 0.9f, 0.8f); glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f); }, 0},
        {"U12 vs vec4 then float", "uniform vec4 uC;\nuniform float uS;", "vCol = vec4(uC.rgb * uS, 1.0);", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f); glUniform1f(uloc(p, "uS"), 1.0f); }, 0},
        {"V1 vs vec2 then vec4 array", "uniform vec2 uP;\nuniform vec4 uA[2];", "vCol = vec4(uA[1].rgb, step(-100.0, uP.x));", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform2f(uloc(p, "uP"), 0.9f, 0.8f); const float v[8] = {0.6f, 0.6f, 0.6f, 0.6f, 0.1f, 0.3f, 0.5f, 0.7f}; glUniform4fv(uloc(p, "uA"), 2, v); }, 0},
        {"V2 vs vec2 then mat4", "uniform vec2 uP;\nuniform mat4 uM;", "vCol = vec4(uM[3].rgb, step(-100.0, uP.x));", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform2f(uloc(p, "uP"), 0.9f, 0.8f); const float m[16] = {0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.1f, 0.3f, 0.5f, 0.7f}; glUniformMatrix4fv(uloc(p, "uM"), 1, GL_FALSE, m); }, 0},
        {"S1 vs three floats then vec4", "uniform float sa;\nuniform float sb;\nuniform float sc;\nuniform vec4 uC;", "vCol = vec4(uC.rgb, step(-100.0, sa + sb + sc));", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform1f(uloc(p, "sa"), 1.0f); glUniform1f(uloc(p, "sb"), 2.0f); glUniform1f(uloc(p, "sc"), 3.0f); glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f); }, 0},
        {"S2 vs three ints then vec4", "uniform int ia;\nuniform int ib;\nuniform int ic;\nuniform vec4 uC;", "vCol = vec4(uC.rgb, step(-100.0, float(ia + ib + ic)));", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform1i(uloc(p, "ia"), 1); glUniform1i(uloc(p, "ib"), 2); glUniform1i(uloc(p, "ic"), 3); glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f); }, 0},
        {"I1 vs float then ivec2", "uniform float uS;\nuniform ivec2 uI2;", "vCol = vec4(float(uI2.x) / 255.0, float(uI2.y) / 255.0, uS * 0.5, 1.0);", "", "oColor = vCol;", {76.0f / 255.0f, 127.0f / 255.0f, 0.5f},
         [](GLuint p) { glUniform1f(uloc(p, "uS"), 1.0f); glUniform2i(uloc(p, "uI2"), 76, 127); }, 0},
        {"V3 vs vec2 array", "uniform vec2 uA2[2];", "vCol = vec4(uA2[1], uA2[0].x, 1.0);", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { const float v[4] = {0.5f, 0.9f, 0.1f, 0.3f}; glUniform2fv(uloc(p, "uA2"), 2, v); }, 0},
        {"V4 fs float array", "", "vCol = vec4(1.0);", "uniform float uF1[3];", "oColor = vec4(uF1[0], uF1[1], uF1[2], 1.0);", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { const float v[3] = {0.1f, 0.3f, 0.5f}; glUniform1fv(uloc(p, "uF1"), 3, v); }, 0},
        {"R1 uniform changed after draw", "uniform vec4 uC;", "vCol = vec4(uC.rgb, 1.0);", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform4f(uloc(p, "uC"), 0.1f, 0.3f, 0.5f, 0.7f); }, 3},
        {"T6 npot texture()", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "oColor = texture(uTex, vec2(0.5, 0.5));", {0.8f, 0.2f, 0.4f},
         [tex3x3](GLuint p) { glActiveTexture(texUnit(5)); glBindTexture(GL_TEXTURE_2D, tex3x3); glUniform1i(uloc(p, "uTex"), 5); }, 0},
        {"T7 2x2 texelFetch", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "oColor = texelFetch(uTex, ivec2(0, 0), 0);", {0.2f, 0.6f, 0.9f},
         [texA](GLuint p) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texA); glUniform1i(uloc(p, "uTex"), 0); }, 0},
        {"T8 npot texelFetch unit 0", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "oColor = texelFetch(uTex, ivec2(1, 1), 0);", {0.8f, 0.2f, 0.4f},
         [tex3x3](GLuint p) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex3x3); glUniform1i(uloc(p, "uTex"), 0); }, 0},
        {"F1 fbo halves sampled low", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;\nuniform float uV;", "oColor = texture(uTex, vec2(0.5, uV));", {0.0f, 1.0f, 0.0f}, nullptr, 4},
        {"F2 fbo partial viewport inside", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;\nuniform float uV;", "oColor = texture(uTex, vec2(0.5, uV));", {0.0f, 1.0f, 0.0f}, nullptr, 4},
        {"F3 fbo partial viewport outside", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;\nuniform float uV;", "oColor = texture(uTex, vec2(0.5, uV));", {0.0f, 0.0f, 1.0f}, nullptr, 4},
        {"F4 fbo scissored clear", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;\nuniform float uV;", "oColor = texture(uTex, vec2(0.5, uV));", {0.0f, 1.0f, 0.0f}, nullptr, 4},
        {"F5 fbo gl_FragCoord", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;\nuniform float uV;", "oColor = texture(uTex, vec2(0.5, uV));", {0.0f, 1.0f, 0.0f}, nullptr, 4},
        {"F6 fbo glReadPixels", "", "vCol = vec4(1.0);", "uniform vec4 uC;", "oColor = vec4(uC.rgb, 1.0);", {0.0f, 1.0f, 0.0f}, nullptr, 4},
        {"F7 fbo blit to screen", "", "vCol = vec4(1.0);", "", "oColor = vec4(0.0);", {0.0f, 1.0f, 0.0f}, nullptr, 4},
        {"T9 2x2 texelFetch (1,1)", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "oColor = texelFetch(uTex, ivec2(1, 1), 0);", {128.0f / 255.0f, 128.0f / 255.0f, 128.0f / 255.0f},
         [texA](GLuint p) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texA); glUniform1i(uloc(p, "uTex"), 0); }, 0},
        {"T10 2x2 texelFetch (1,0)", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "oColor = texelFetch(uTex, ivec2(1, 0), 0);", {230.0f / 255.0f, 25.0f / 255.0f, 102.0f / 255.0f},
         [texA](GLuint p) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texA); glUniform1i(uloc(p, "uTex"), 0); }, 0},
        {"T11 3x3 texelFetch (0,0)", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "oColor = texelFetch(uTex, ivec2(0, 0), 0);", {10.0f / 255.0f, 10.0f / 255.0f, 10.0f / 255.0f},
         [tex3x3](GLuint p) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex3x3); glUniform1i(uloc(p, "uTex"), 0); }, 0},
        {"T12 3x3 textureSize", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "oColor = vec4(vec2(textureSize(uTex, 0)) / 10.0, 1.0, 1.0);", {0.3f, 0.3f, 1.0f},
         [tex3x3](GLuint p) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex3x3); glUniform1i(uloc(p, "uTex"), 0); }, 0},
        {"T13 3x3 texelFetch dynamic", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "oColor = texelFetch(uTex, ivec2(vCol.xy), 0);", {204.0f / 255.0f, 51.0f / 255.0f, 102.0f / 255.0f},
         [tex3x3](GLuint p) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex3x3); glUniform1i(uloc(p, "uTex"), 0); }, 0},
        {"T14 3x3 texelFetch ivec3", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "ivec2 c = ivec2(gl_FragCoord.x > -1.0 ? 1 : 0); oColor = texelFetch(uTex, c, 0);", {204.0f / 255.0f, 51.0f / 255.0f, 102.0f / 255.0f},
         [tex3x3](GLuint p) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex3x3); glUniform1i(uloc(p, "uTex"), 0); }, 0},
        {"E1 element [1] of vec2 array by name", "uniform vec2 uE2[2];", "vCol = vec4(uE2[1], uE2[0].x, 1.0);", "", "oColor = vCol;", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform2f(uloc(p, "uE2[0]"), 0.5f, 0.9f); glUniform2f(uloc(p, "uE2[1]"), 0.1f, 0.3f); }, 0},
        {"E2 fs element [2] of float array by name", "", "vCol = vec4(1.0);", "uniform float uE1[3];", "oColor = vec4(uE1[0], uE1[1], uE1[2], 1.0);", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { glUniform1f(uloc(p, "uE1[0]"), 0.1f); glUniform1f(uloc(p, "uE1[1]"), 0.3f); glUniform1f(uloc(p, "uE1[2]"), 0.5f); }, 0},
        {"E3 fs vec4 array from element [1]", "", "vCol = vec4(1.0);", "uniform vec4 uE4[3];", "oColor = vec4(uE4[2].rgb, 1.0);", {0.1f, 0.3f, 0.5f},
         [](GLuint p) { const float v[8] = {0.6f, 0.6f, 0.6f, 0.6f, 0.1f, 0.3f, 0.5f, 0.7f}; glUniform4fv(uloc(p, "uE4[1]"), 2, v); }, 0},
        {"M0 mipmap level 0", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "oColor = textureLod(uTex, vec2(0.5, 0.5), 0.0);", {1.0f, 0.0f, 0.0f},
         [texMip](GLuint p) { glActiveTexture(texUnit(7)); glBindTexture(GL_TEXTURE_2D, texMip); glUniform1i(uloc(p, "uTex"), 7); }, 0},
        {"M1 mipmap level 1", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "oColor = textureLod(uTex, vec2(0.5, 0.5), 1.0);", {0.0f, 1.0f, 0.0f},
         [texMip](GLuint p) { glActiveTexture(texUnit(7)); glBindTexture(GL_TEXTURE_2D, texMip); glUniform1i(uloc(p, "uTex"), 7); }, 0},
        {"M2 mipmap level 2", "", "vCol = vec4(1.0);", "uniform sampler2D uTex;", "oColor = textureLod(uTex, vec2(0.5, 0.5), 2.0);", {0.0f, 0.0f, 1.0f},
         [texMip](GLuint p) { glActiveTexture(texUnit(7)); glBindTexture(GL_TEXTURE_2D, texMip); glUniform1i(uloc(p, "uTex"), 7); }, 0},
    };
    int firstFbo = 0;
    while (firstFbo < (int)tests.size() && tests[firstFbo].kind != 4) ++firstFbo;
    const int n = (int)tests.size();

    // Programs. Each test has its own program and a constant reference program for its expected colour.
    std::vector<GLuint> progs(n), refs(n);
    for (int i = 0; i < n; ++i) {
        const Test &t = tests[i];
        std::string vs = vsFor(t.vsDecl, t.vsBody);
        std::string fs = t.fsBody[0] ? fsFor(t.fsDecl, t.fsBody) : constFs(0, 0, 0, 1);
        progs[i] = buildProgram(t.name, vs, fs);
        refs[i] = buildProgram(t.name, vsFor("", "vCol = vec4(1.0);"),
                               constFs(t.expect[0], t.expect[1], t.expect[2], 1.0f));
        OSReport("[grid] cell %d %s expect=(%.3f, %.3f, %.3f)\n", i, t.name, t.expect[0], t.expect[1], t.expect[2]);
    }
    GLuint bgBlue = buildProgram("bgBlue", vsFor("", "vCol = vec4(1.0);"), constFs(0, 0, 1, 1));
    GLuint bgHalf = buildProgram("bgHalf", vsFor("", "vCol = vec4(1.0);"), constFs(0, 0, 0.5f, 1));
    GLuint blendRed = buildProgram("blendRed", vsFor("", "vCol = vec4(1.0);"), constFs(1, 0, 0, 0.5f));
    GLuint addRgb = buildProgram("addRgb", vsFor("", "vCol = vec4(1.0);"), constFs(0.2f, 0.3f, 0, 1));
    GLuint depBlue = buildProgram("depBlue", vsFor("", "vCol = vec4(1.0);"), depthFs(0, 0, 1, 0.5f));
    GLuint depRed = buildProgram("depRed", vsFor("", "vCol = vec4(1.0);"), depthFs(1, 0, 0, 0.8f));
    GLuint depGreen = buildProgram("depGreen", vsFor("", "vCol = vec4(1.0);"), depthFs(0, 1, 0, 0.5f));

    GLuint solidGreen = buildProgram("solidGreen", vsFor("", "vCol = vec4(1.0);"), constFs(0, 1, 0, 1));
    GLuint solidRed = buildProgram("solidRed", vsFor("", "vCol = vec4(1.0);"), constFs(1, 0, 0, 1));
    GLuint fragSplit = buildProgram("fragSplit", vsFor("", "vCol = vec4(1.0);"),
                                    fsFor("", "oColor = gl_FragCoord.y < 32.0 ? vec4(0.0, 1.0, 0.0, 1.0) : vec4(1.0, 0.0, 0.0, 1.0);"));
    GLuint fboTex = makeTexture(64, 100, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, texUnit(6));
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fboTex, 0);
    OSReport("[grid] fbo status=0x%x\n", glCheckFramebufferStatus(GL_FRAMEBUFFER));
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    GLint screen[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, screen);
    OSReport("[grid] screen viewport %d %d %d %d\n", screen[0], screen[1], screen[2], screen[3]);

    GLuint vao = 0, vbo = 0;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(GridVertex), (void *)offsetof(GridVertex, pos));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(GridVertex), (void *)offsetof(GridVertex, col));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GridVertex), (void *)offsetof(GridVertex, bcol));
    glEnableVertexAttribArray(2);

    int frame = 0;
    while (WHBProcIsRunning()) {
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClearDepth(1.0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        for (int i = 0; i < n; ++i) {
            const Test &t = tests[i];
            const float x0 = -1.0f + (float)(i % kCols) * (2.0f / kCols);
            const float x1 = x0 + 2.0f / kCols;
            const float y1 = 1.0f - (float)(i / kCols) * (2.0f / kRows);
            const float y0 = y1 - 2.0f / kRows;
            const float xm = 0.5f * (x0 + x1);

            glUseProgram(refs[i]);
            drawRect(x0, xm, y0, y1);

            switch (t.kind) {
            case 0:
                glUseProgram(progs[i]);
                if (t.setup) t.setup(progs[i]);
                drawRect(xm, x1, y0, y1);
                break;
            case 1:
                glUseProgram(bgBlue);
                drawRect(xm, x1, y0, y1);
                glEnable(GL_BLEND);
                if (i == 17) {
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    glUseProgram(blendRed);
                } else {
                    glBlendFunc(GL_ONE, GL_ZERO);
                    glUseProgram(bgHalf);
                    drawRect(xm, x1, y0, y1);
                    glBlendFunc(GL_ONE, GL_ONE);
                    glUseProgram(addRgb);
                }
                drawRect(xm, x1, y0, y1);
                glDisable(GL_BLEND);
                break;
            case 4: {
                const int mode = i - firstFbo;
                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                glViewport(0, 0, 64, 100);
                glClearColor(0.0f, 0.0f, 1.0f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);
                glViewport(0, 0, 64, 64);
                if (mode == 0 || mode == 5 || mode == 6) {
                    glUseProgram(solidGreen);
                    drawRect(-1.0f, 1.0f, -1.0f, 0.0f);
                    glUseProgram(solidRed);
                    drawRect(-1.0f, 1.0f, 0.0f, 1.0f);
                } else if (mode == 1 || mode == 2) {
                    glUseProgram(solidGreen);
                    drawRect(-1.0f, 1.0f, -1.0f, 1.0f);
                } else if (mode == 3) {
                    glEnable(GL_SCISSOR_TEST);
                    glScissor(0, 0, 64, 32);
                    glClearColor(0.0f, 1.0f, 0.0f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT);
                    glDisable(GL_SCISSOR_TEST);
                } else {
                    glUseProgram(fragSplit);
                    drawRect(-1.0f, 1.0f, -1.0f, 1.0f);
                }
                unsigned char read[4] = {0, 0, 0, 0};
                if (mode == 5) glReadPixels(32, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, read);
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glViewport(screen[0], screen[1], screen[2], screen[3]);
                if (mode == 6) {
                    const int px0 = (int)((xm + 1.0f) * 0.5f * screen[2] + 0.5f), px1 = (int)((x1 + 1.0f) * 0.5f * screen[2] + 0.5f);
                    const int py0 = (int)((y0 + 1.0f) * 0.5f * screen[3] + 0.5f), py1 = (int)((y1 + 1.0f) * 0.5f * screen[3] + 0.5f);
                    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
                    glBlitFramebuffer(0, 0, 64, 32, px0, py0, px1, py1, GL_COLOR_BUFFER_BIT, GL_NEAREST);
                    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
                    break;
                }
                glUseProgram(progs[i]);
                if (mode == 5) {
                    glUniform4f(uloc(progs[i], "uC"), read[0] / 255.0f, read[1] / 255.0f, read[2] / 255.0f, 1.0f);
                } else {
                    glActiveTexture(texUnit(6));
                    glBindTexture(GL_TEXTURE_2D, fboTex);
                    glUniform1i(uloc(progs[i], "uTex"), 6);
                    glUniform1f(uloc(progs[i], "uV"), mode == 1 ? 0.2f : (mode == 2 ? 0.9f : 0.16f));
                }
                drawRect(xm, x1, y0, y1);
                break;
            }
            case 3:
                glUseProgram(progs[i]);
                t.setup(progs[i]);
                drawRect(xm, x1, y0, y1);
                glUniform4f(uloc(progs[i], "uC"), 1.0f, 0.0f, 0.0f, 1.0f);
                drawRect(2.0f, 2.1f, y0, y1);
                break;
            case 2:
                glEnable(GL_DEPTH_TEST);
                glDepthFunc(GL_LESS);
                if (i == 19) {
                    glUseProgram(depBlue);
                    drawRect(xm, x1, y0, y1);
                    glUseProgram(depRed);
                    drawRect(xm, x1, y0, y1);
                } else {
                    glUseProgram(depRed);
                    drawRect(xm, x1, y0, y1);
                    glUseProgram(depGreen);
                    drawRect(xm, x1, y0, y1);
                }
                glDisable(GL_DEPTH_TEST);
                break;
            }
        }
        GX2GL_Present();
        if (++frame % 120 == 0) OSReport("[grid] frame %d err=0x%x\n", frame, glGetError());
    }
    GX2GL_DeleteContext(ctx);
    return 0;
}
