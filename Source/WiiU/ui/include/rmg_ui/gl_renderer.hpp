// Batched 2D renderer on OpenGL 3.3 core (gx2gl over GX2).
#ifndef RMG_UI_GL_RENDERER_HPP
#define RMG_UI_GL_RENDERER_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

#include <gl/gl.h>

#include "rmg_ui/geometry.hpp"

namespace rmg_ui {

// Renderer that batches quads into one dynamic VBO and draws them with a single
// shader program that samples one RGBA8 atlas. Solid quads sample the white texel
// reserved at (0, 0) of the atlas.
//
// Usage per frame: beginFrame(), any number of draw calls and setClip(), endFrame().
// beginFrame() re-establishes every GL state the renderer relies on, so the
// renderer can share the context with the emulator core (which changes GL state).
class GlRenderer {
  public:
    GlRenderer() = default;
    ~GlRenderer();
    GlRenderer(const GlRenderer &) = delete;
    GlRenderer &operator=(const GlRenderer &) = delete;

    // Creates the GL objects. Requires a current GL context. Returns false on failure.
    bool init(int atlasWidth, int atlasHeight);

    // Releases the GL objects. Safe to call twice.
    void shutdown();

    // Starts a frame. canvasWidth x canvasHeight is the logical canvas all draw calls use;
    // it is stretched over the pixelWidth x pixelHeight framebuffer.
    void beginFrame(int canvasWidth, int canvasHeight, int pixelWidth, int pixelHeight);

    // Flushes pending quads. Clears the clip rectangle.
    void endFrame();

    // Uploads RGBA8 pixels into the atlas at (x, y). Row stride is width * 4 bytes.
    bool uploadAtlas(int x, int y, int width, int height, const uint8_t *rgba);

    // Draws an RGBA8 texture over the whole canvas. The texture's row 0 is its bottom edge (GL convention).
    void drawFramebufferCopy(GLuint texture);

    // Framebuffer the next frames render into. 0 selects the default framebuffer (the TV).
    void setRenderTarget(GLuint framebuffer);
    // true (default): attribute pointers are re-specified before every submit. false: they are set once at init
    // and submits only bind the VAO and VBO. Used for the crash A/B; see the report.
    void setPerSubmitAttribs(bool enabled);
    // Logs every flush's vertex layout through OSReport. Debugging only.
    void setTrace(bool enabled);

    void drawSolid(const Rect &r, const Color &c);
    void drawTriangle(float x0, float y0, float x1, float y1, float x2, float y2, const Color &c);
    void drawTexture(const Rect &dst, const UvRect &uv, const Color &tint);

    // Restricts drawing to r (pixels). Pass a rectangle of zero size to clear the clip.
    void setClip(const Rect &r);

    int canvasWidth() const { return canvasWidth_; }
    int canvasHeight() const { return canvasHeight_; }
    bool isReady() const { return ready_; }

  private:
    struct Vertex {
        float x, y, u, v, r, g, b, a;
    };

    // One draw of consecutive quads that share a texture and clip rectangle.
    struct Run {
        std::size_t firstQuad = 0;
        std::size_t quadCount = 0;
        GLuint texture = 0;
        bool clipActive = false;
        Rect clip;
    };

    // Uploads everything queued since the last submit into one ring slot and draws it run by run.
    void submit();
    // Opens a new run when the texture or the clip changed. Call before adding each quad.
    void ensureRun();
    // Binds ring slot `slot` (VAO, VBO) and re-specifies every attribute from kUiVertexLayout. Called before each
    // draw so the renderer never depends on attribute state left behind by the emulator core or an earlier draw.
    void bindVertexState(std::size_t slot);
    void applyClip(const Run &run);
    void pushQuad(const Rect &dst, const UvRect &uv, const Color &c);

    static constexpr std::size_t kMaxQuads = 4096;
    // Each submit uses the next VBO of this ring. A slot is reused only after kRingSize submits.
    static constexpr std::size_t kRingSize = 8;

    bool ready_ = false;
    int atlasWidth_ = 0;
    int atlasHeight_ = 0;
    int canvasWidth_ = 0;
    int canvasHeight_ = 0;
    int pixelWidth_ = 0;
    int pixelHeight_ = 0;
    GLuint program_ = 0;
    GLuint vao_[kRingSize] = {};
    GLuint vbo_[kRingSize] = {};
    std::size_t ringNext_ = 0;
    GLuint ibo_ = 0;
    std::size_t quadCount_ = 0;
    GLuint atlas_ = 0;
    GLuint target_ = 0;
    bool trace_ = false;
    bool perSubmitAttribs_ = true;
    GLint uScreen_ = -1;
    GLint uTex_ = -1;
    bool clipActive_ = false;
    Rect clip_;
    std::vector<Vertex> vertices_;
    std::vector<Run> runs_;
    GLuint activeTexture_ = 0;
    std::size_t submitsThisFrame_ = 0;
};

}  // namespace rmg_ui

#endif  // RMG_UI_GL_RENDERER_HPP
