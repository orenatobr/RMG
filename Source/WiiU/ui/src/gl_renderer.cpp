// Implementation of the batched GL 3.3 renderer. See gl_renderer.hpp.
#include "rmg_ui/gl_renderer.hpp"

#include "rmg_ui/vertex_layout.hpp"

#include <algorithm>
#include <iterator>

#include <coreinit/debug.h>

namespace rmg_ui {
namespace {

// Attribute slots the context exposes to the renderer. Slots above the layout are disabled every flush.
constexpr GLuint kMaxVertexAttribs = 16;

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

// Logs and clears every pending GL error, tagged with the step that raised it.
void reportGlErrors(const char *where) {
    for (GLenum error = glGetError(); error != GL_NO_ERROR; error = glGetError()) {
        RMG_UI_LOG("%s: glError=0x%x\n", where, error);
    }
}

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
    reportGlErrors("renderer: program");

    // Index pattern: two triangles per quad, shared by every ring slot.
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

    // One VAO and one VBO per ring slot, allocated once. The VAO records the attribute layout and the index buffer.
    // gx2gl only accepts a GL_ELEMENT_ARRAY_BUFFER binding while a VAO is bound, so the index buffer is set up here.
    for (std::size_t slot = 0; slot < kRingSize; ++slot) {
        glGenVertexArrays(1, &vao_[slot]);
        glBindVertexArray(vao_[slot]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
        if (slot == 0) {
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(uint16_t)),
                         indices.data(), GL_STATIC_DRAW);
        }
        glGenBuffers(1, &vbo_[slot]);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_[slot]);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(kMaxQuads * 4 * sizeof(Vertex)), nullptr, GL_STREAM_DRAW);
        bindVertexState(slot);
    }
    reportGlErrors("renderer: vertex ring and index buffer");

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
    reportGlErrors("renderer: atlas");

    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    vertices_.reserve(kMaxQuads * 4);
    ready_ = true;
    RMG_UI_LOG("renderer ready, atlas %dx%d\n", atlasWidth, atlasHeight);
    return true;
}

void GlRenderer::shutdown() {
    if (!ready_) return;
    glDeleteTextures(1, &atlas_);
    glDeleteBuffers(1, &ibo_);
    glDeleteBuffers(static_cast<GLsizei>(kRingSize), vbo_);
    glDeleteVertexArrays(static_cast<GLsizei>(kRingSize), vao_);
    glDeleteProgram(program_);
    atlas_ = ibo_ = program_ = 0;
    std::fill(std::begin(vbo_), std::end(vbo_), 0u);
    std::fill(std::begin(vao_), std::end(vao_), 0u);
    ringNext_ = 0;
    vertices_.clear();
    runs_.clear();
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
    runs_.clear();
    quadCount_ = 0;
    clipActive_ = false;
    activeTexture_ = atlas_;
    submitsThisFrame_ = 0;

    // Re-establish all state: the emulator core may have changed any of it.
    glBindFramebuffer(GL_FRAMEBUFFER, target_);
    glViewport(0, 0, pixelWidth, pixelHeight);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(program_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas_);
    glUniform1i(uTex_, 0);
    glUniform2f(uScreen_, static_cast<float>(canvasWidth), static_cast<float>(canvasHeight));
}

void GlRenderer::endFrame() {
    if (!ready_) return;
    submit();
    if (trace_) RMG_UI_LOG("trace frame submits=%u\n", static_cast<unsigned>(submitsThisFrame_));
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

void GlRenderer::setRenderTarget(GLuint framebuffer) { target_ = framebuffer; }

void GlRenderer::setTrace(bool enabled) { trace_ = enabled; }

void GlRenderer::setPerSubmitAttribs(bool enabled) { perSubmitAttribs_ = enabled; }

void GlRenderer::drawFramebufferCopy(GLuint texture) {
    if (!ready_ || texture == 0) return;
    // Copies have a bottom-left origin, so the top of the canvas samples v = 1.
    const UvRect uv{0.0f, 1.0f, 1.0f, 0.0f};
    activeTexture_ = texture;
    pushQuad(Rect{0.0f, 0.0f, static_cast<float>(canvasWidth_), static_cast<float>(canvasHeight_)}, uv,
             Color{1.0f, 1.0f, 1.0f, 1.0f});
    activeTexture_ = atlas_;
}

void GlRenderer::drawTriangle(float x0, float y0, float x1, float y1, float x2, float y2, const Color &c) {
    // A degenerate quad: the fourth vertex repeats the third, so the second triangle has zero area.
    if (!ready_) return;
    const float u = 0.5f / static_cast<float>(atlasWidth_);
    const float v = 0.5f / static_cast<float>(atlasHeight_);
    if (quadCount_ >= kMaxQuads) submit();
    ensureRun();
    const Vertex verts[4] = {
        {x0, y0, u, v, c.r, c.g, c.b, c.a},
        {x1, y1, u, v, c.r, c.g, c.b, c.a},
        {x2, y2, u, v, c.r, c.g, c.b, c.a},
        {x2, y2, u, v, c.r, c.g, c.b, c.a},
    };
    vertices_.insert(vertices_.end(), verts, verts + 4);
    ++quadCount_;
    ++runs_.back().quadCount;
}

void GlRenderer::setClip(const Rect &r) {
    if (!ready_) return;
    clip_ = r;
    clipActive_ = r.w > 0.0f && r.h > 0.0f;
}

void GlRenderer::ensureRun() {
    if (!runs_.empty()) {
        const Run &last = runs_.back();
        const bool sameClip = last.clipActive == clipActive_ &&
                              (!clipActive_ || (last.clip.x == clip_.x && last.clip.y == clip_.y &&
                                                last.clip.w == clip_.w && last.clip.h == clip_.h));
        if (last.texture == activeTexture_ && sameClip) return;
    }
    Run run;
    run.firstQuad = quadCount_;
    run.texture = activeTexture_;
    run.clipActive = clipActive_;
    run.clip = clip_;
    runs_.push_back(run);
}

void GlRenderer::applyClip(const Run &run) {
    if (!run.clipActive) {
        glDisable(GL_SCISSOR_TEST);
        return;
    }
    // GL scissor uses a bottom-left origin in pixels; the clip is in canvas units.
    const float sx = static_cast<float>(pixelWidth_) / static_cast<float>(canvasWidth_);
    const float sy = static_cast<float>(pixelHeight_) / static_cast<float>(canvasHeight_);
    const int x = std::max(0, static_cast<int>(run.clip.x * sx));
    const int w = static_cast<int>(run.clip.w * sx);
    const int h = static_cast<int>(run.clip.h * sy);
    const int y = std::max(0, pixelHeight_ - static_cast<int>(run.clip.y * sy) - h);
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, y, w, h);
}

void GlRenderer::pushQuad(const Rect &dst, const UvRect &uv, const Color &c) {
    if (!ready_) return;
    if (quadCount_ >= kMaxQuads) submit();
    ensureRun();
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
    ++runs_.back().quadCount;
}

void GlRenderer::bindVertexState(std::size_t slot) {
    glBindVertexArray(vao_[slot]);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_[slot]);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    static_assert(sizeof(Vertex) == kUiVertexStride, "Vertex must match kUiVertexLayout");
    // Every attribute the layout does not use is disabled, so no stale array from an earlier draw can reach gx2gl.
    for (GLuint location = 0; location < kMaxVertexAttribs; ++location) {
        bool used = false;
        for (const VertexAttribLayout &attrib : kUiVertexLayout) used = used || attrib.location == location;
        if (!used) glDisableVertexAttribArray(location);
    }
    for (const VertexAttribLayout &attrib : kUiVertexLayout) {
        const GLenum type = attrib.type == VertexComponentType::kFloat ? GL_FLOAT
                            : attrib.type == VertexComponentType::kUnsignedByte ? GL_UNSIGNED_BYTE
                                                                                : GL_UNSIGNED_SHORT;
        glVertexAttribPointer(attrib.location, attrib.components, type, attrib.normalized ? GL_TRUE : GL_FALSE,
                              static_cast<GLsizei>(kUiVertexStride), reinterpret_cast<const void *>(attrib.offset));
        glEnableVertexAttribArray(attrib.location);
    }
}

void GlRenderer::submit() {
    if (quadCount_ == 0) return;
    const std::size_t slot = ringNext_;
    ringNext_ = (ringNext_ + 1) % kRingSize;
    if (perSubmitAttribs_) {
        bindVertexState(slot);
    } else {
        glBindVertexArray(vao_[slot]);
    }
    if (trace_) {
        GLint program = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        RMG_UI_LOG("trace submit slot=%u vao=%u vbo=%u ibo=%u program=%d quads=%u runs=%u target=%u\n",
                   static_cast<unsigned>(slot), static_cast<unsigned>(vao_[slot]), static_cast<unsigned>(vbo_[slot]),
                   static_cast<unsigned>(ibo_), program, static_cast<unsigned>(quadCount_),
                   static_cast<unsigned>(runs_.size()), static_cast<unsigned>(target_));
        for (const VertexAttribLayout &attrib : kUiVertexLayout) {
            RMG_UI_LOG("trace  attrib loc=%u comps=%d type=%d norm=%d offset=%u stride=%u\n", attrib.location,
                       attrib.components, static_cast<int>(attrib.type), attrib.normalized ? 1 : 0,
                       static_cast<unsigned>(attrib.offset), static_cast<unsigned>(kUiVertexStride));
        }
    }
    if (trace_) {
        // What gx2gl sees for every attribute slot at draw time, not what the renderer intended.
        for (GLuint location = 0; location < kMaxVertexAttribs; ++location) {
            GLint enabled = 0;
            GLint type = 0;
            GLint size = 0;
            GLint normalized = 0;
            GLint integer = 0;
            glGetVertexAttribiv(location, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &enabled);
            if (enabled == 0) continue;
            glGetVertexAttribiv(location, GL_VERTEX_ATTRIB_ARRAY_TYPE, &type);
            glGetVertexAttribiv(location, GL_VERTEX_ATTRIB_ARRAY_SIZE, &size);
            glGetVertexAttribiv(location, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &normalized);
            glGetVertexAttribiv(location, GL_VERTEX_ATTRIB_ARRAY_INTEGER, &integer);
            RMG_UI_LOG("trace  gx2gl loc=%u type=0x%x size=%d norm=%d int=%d\n", static_cast<unsigned>(location),
                       static_cast<unsigned>(type), size, normalized, integer);
        }
    }
    // glBufferData (not SubData): gx2gl's SubData path is the one that crashed on device (see README). One upload
    // per submit, then one draw per run.
    glBindBuffer(GL_ARRAY_BUFFER, vbo_[slot]);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices_.size() * sizeof(Vertex)), vertices_.data(),
                 GL_STREAM_DRAW);
    for (const Run &run : runs_) {
        applyClip(run);
        glBindTexture(GL_TEXTURE_2D, run.texture);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(run.quadCount * 6), GL_UNSIGNED_SHORT,
                       reinterpret_cast<const void *>(run.firstQuad * 6 * sizeof(uint16_t)));
    }
    glBindTexture(GL_TEXTURE_2D, atlas_);
    ++submitsThisFrame_;
    vertices_.clear();
    runs_.clear();
    quadCount_ = 0;
}

}  // namespace rmg_ui
