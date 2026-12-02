// Implementation of the batched GL 3.3 renderer. See gl_renderer.hpp.
#include "rmg_ui/gl_renderer.hpp"

#include <algorithm>

#include <coreinit/debug.h>

namespace rmg_ui {
namespace {

// Logs through OSReport, the console debug channel used by the rest of the port.
#define RMG_UI_LOG(...) OSReport("[rmgui] " __VA_ARGS__)

const char kVertexShader[] = R"(#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUv;
layout(location = 2) in vec4 aColor;
uniform vec2 uScreen;
out vec2 vUv;
out vec4 vColor;
void main() {
    vec2 ndc = vec2(aPos.x / uScreen.x * 2.0 - 1.0, 1.0 - aPos.y / uScreen.y * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    vUv = aUv;
    vColor = aColor;
}
)";

const char kFragmentShader[] = R"(#version 330 core
in vec2 vUv;
in vec4 vColor;
uniform sampler2D uTex;
layout(location = 0) out vec4 oColor;
void main() {
    oColor = texture(uTex, vUv) * vColor;
}
)";

// Compiles and links the program. Returns 0 on failure and logs the driver message.
GLuint buildProgram() {
    const char *vsSrc = kVertexShader;
    const char *fsSrc = kFragmentShader;
    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vsSrc, nullptr);
    glCompileShader(vs);
    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fsSrc, nullptr);
    glCompileShader(fs);

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glBindAttribLocation(prog, 0, "aPos");
    glBindAttribLocation(prog, 1, "aUv");
    glBindAttribLocation(prog, 2, "aColor");
    glLinkProgram(prog);

    GLint linked = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[512] = {};
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        RMG_UI_LOG("program link failed: %s\n", log);
        glDeleteProgram(prog);
        prog = 0;
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

}  // namespace

GlRenderer::~GlRenderer() { shutdown(); }

bool GlRenderer::init(int atlasWidth, int atlasHeight) {
    if (ready_) return true;
    if (atlasWidth <= 0 || atlasHeight <= 0) return false;

    program_ = buildProgram();
    if (program_ == 0) return false;
    uScreen_ = glGetUniformLocation(program_, "uScreen");
    uTex_ = glGetUniformLocation(program_, "uTex");

    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    // One allocation for the lifetime of the renderer. gx2gl reallocates GX2 storage on every
    // glBufferData, which is slow and leaves the attribute bound to a briefly invalid buffer.
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(kMaxQuads * 4 * sizeof(Vertex)), nullptr, GL_STREAM_DRAW);
    const GLsizei stride = sizeof(Vertex);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(0));
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(2 * sizeof(float)));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(4 * sizeof(float)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);

    // Index pattern: two triangles per quad, shared across frames.
    std::vector<uint16_t> indices(kMaxQuads * 6);
    for (std::size_t q = 0; q < kMaxQuads; ++q) {
        const uint16_t base = static_cast<uint16_t>(q * 4);
        const std::size_t i = q * 6;
        indices[i + 0] = base + 0;
        indices[i + 1] = base + 1;
        indices[i + 2] = base + 2;
        indices[i + 3] = base + 0;
        indices[i + 4] = base + 2;
        indices[i + 5] = base + 3;
    }
    glGenBuffers(1, &ibo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(uint16_t)),
                 indices.data(), GL_STATIC_DRAW);

    glGenTextures(1, &atlas_);
    glBindTexture(GL_TEXTURE_2D, atlas_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, atlasWidth, atlasHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    atlasWidth_ = atlasWidth;
    atlasHeight_ = atlasHeight;

    // Reserved opaque white texel for solid fills.
    const uint8_t white[4] = {255, 255, 255, 255};
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, white);

    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    vertices_.reserve(kMaxQuads * 4);
    ready_ = true;
    RMG_UI_LOG("renderer ready, atlas %dx%d, glError=0x%x\n", atlasWidth, atlasHeight, glGetError());
    return true;
}

void GlRenderer::shutdown() {
    if (!ready_) return;
    glDeleteTextures(1, &atlas_);
    glDeleteBuffers(1, &ibo_);
    glDeleteBuffers(1, &vbo_);
    glDeleteVertexArrays(1, &vao_);
    glDeleteProgram(program_);
    atlas_ = ibo_ = vbo_ = vao_ = program_ = 0;
    vertices_.clear();
    ready_ = false;
}

bool GlRenderer::uploadAtlas(int x, int y, int width, int height, const uint8_t *rgba) {
    if (!ready_ || rgba == nullptr || x < 0 || y < 0 || width <= 0 || height <= 0) return false;
    if (x + width > atlasWidth_ || y + height > atlasHeight_) return false;
    glBindTexture(GL_TEXTURE_2D, atlas_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

void GlRenderer::beginFrame(int canvasWidth, int canvasHeight, int pixelWidth, int pixelHeight) {
    if (!ready_) return;
    canvasWidth_ = canvasWidth;
    canvasHeight_ = canvasHeight;
    pixelWidth_ = pixelWidth;
    pixelHeight_ = pixelHeight;
    vertices_.clear();
    quadCount_ = 0;
    clipActive_ = false;

    // Re-establish all state: the emulator core may have changed any of it.
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, pixelWidth, pixelHeight);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(program_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas_);
    glUniform1i(uTex_, 0);
    glUniform2f(uScreen_, static_cast<float>(canvasWidth), static_cast<float>(canvasHeight));
}

void GlRenderer::endFrame() {
    if (!ready_) return;
    flush();
    glDisable(GL_SCISSOR_TEST);
    glBindVertexArray(0);
}

void GlRenderer::drawSolid(const Rect &r, const Color &c) {
    // Sample the center of the reserved white texel so filtering never bleeds neighbors in.
    const float u = 0.5f / static_cast<float>(atlasWidth_);
    const float v = 0.5f / static_cast<float>(atlasHeight_);
    const UvRect white{u, v, u, v};
    pushQuad(r, white, c);
}

void GlRenderer::drawTexture(const Rect &dst, const UvRect &uv, const Color &tint) {
    pushQuad(dst, uv, tint);
}

GLuint GlRenderer::captureDefaultFramebuffer(int pixelWidth, int pixelHeight) {
    if (!ready_ || pixelWidth <= 0 || pixelHeight <= 0) return 0;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 0, 0, pixelWidth, pixelHeight, 0);
    const GLenum error = glGetError();
    glBindTexture(GL_TEXTURE_2D, atlas_);
    if (error != GL_NO_ERROR) {
        RMG_UI_LOG("framebuffer capture failed, glError=0x%x\n", error);
        glDeleteTextures(1, &texture);
        return 0;
    }
    return texture;
}

void GlRenderer::releaseTexture(GLuint texture) {
    if (texture != 0) glDeleteTextures(1, &texture);
}

void GlRenderer::drawFramebufferCopy(GLuint texture) {
    if (!ready_ || texture == 0) return;
    flush();
    glBindTexture(GL_TEXTURE_2D, texture);
    // Copies have a bottom-left origin, so the top of the canvas samples v = 1.
    const UvRect uv{0.0f, 1.0f, 1.0f, 0.0f};
    pushQuad(Rect{0.0f, 0.0f, static_cast<float>(canvasWidth_), static_cast<float>(canvasHeight_)}, uv,
             Color{1.0f, 1.0f, 1.0f, 1.0f});
    flush();
    glBindTexture(GL_TEXTURE_2D, atlas_);
}

void GlRenderer::drawTriangle(float x0, float y0, float x1, float y1, float x2, float y2, const Color &c) {
    // A degenerate quad: the fourth vertex repeats the third, so the second triangle has zero area.
    if (!ready_) return;
    const float u = 0.5f / static_cast<float>(atlasWidth_);
    const float v = 0.5f / static_cast<float>(atlasHeight_);
    if (quadCount_ >= kMaxQuads) flush();
    const Vertex verts[4] = {
        {x0, y0, u, v, c.r, c.g, c.b, c.a},
        {x1, y1, u, v, c.r, c.g, c.b, c.a},
        {x2, y2, u, v, c.r, c.g, c.b, c.a},
        {x2, y2, u, v, c.r, c.g, c.b, c.a},
    };
    vertices_.insert(vertices_.end(), verts, verts + 4);
    ++quadCount_;
}

void GlRenderer::setClip(const Rect &r) {
    if (!ready_) return;
    flush();
    clip_ = r;
    clipActive_ = r.w > 0.0f && r.h > 0.0f;
    applyClip();
}

void GlRenderer::applyClip() {
    if (!clipActive_) {
        glDisable(GL_SCISSOR_TEST);
        return;
    }
    // GL scissor uses a bottom-left origin in pixels; the clip is in canvas units.
    const float sx = static_cast<float>(pixelWidth_) / static_cast<float>(canvasWidth_);
    const float sy = static_cast<float>(pixelHeight_) / static_cast<float>(canvasHeight_);
    const int x = std::max(0, static_cast<int>(clip_.x * sx));
    const int w = static_cast<int>(clip_.w * sx);
    const int h = static_cast<int>(clip_.h * sy);
    const int y = std::max(0, pixelHeight_ - static_cast<int>(clip_.y * sy) - h);
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, y, w, h);
}

void GlRenderer::pushQuad(const Rect &dst, const UvRect &uv, const Color &c) {
    if (!ready_) return;
    if (quadCount_ >= kMaxQuads) flush();
    const float x0 = dst.x;
    const float y0 = dst.y;
    const float x1 = dst.x + dst.w;
    const float y1 = dst.y + dst.h;
    const Vertex v[4] = {
        {x0, y0, uv.u0, uv.v0, c.r, c.g, c.b, c.a},
        {x1, y0, uv.u1, uv.v0, c.r, c.g, c.b, c.a},
        {x1, y1, uv.u1, uv.v1, c.r, c.g, c.b, c.a},
        {x0, y1, uv.u0, uv.v1, c.r, c.g, c.b, c.a},
    };
    vertices_.insert(vertices_.end(), v, v + 4);
    ++quadCount_;
}

void GlRenderer::flush() {
    if (quadCount_ == 0) return;
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    // Orphan the previous storage so the GPU never waits on the frame in flight.
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(Vertex)), vertices_.data(),
                 GL_STREAM_DRAW);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(quadCount_ * 6), GL_UNSIGNED_SHORT,
                   reinterpret_cast<const void *>(0));
    vertices_.clear();
    quadCount_ = 0;
}

}  // namespace rmg_ui
