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

    // Copies the default framebuffer (pixelWidth x pixelHeight) into a new RGBA8 texture. Returns 0 on failure.
    // Caller owns the texture and must release it with releaseTexture().
    GLuint captureDefaultFramebuffer(int pixelWidth, int pixelHeight);
    void releaseTexture(GLuint texture);
    // Draws a texture made by captureDefaultFramebuffer() over the whole canvas.
    void drawFramebufferCopy(GLuint texture);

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

    void flush();
    void applyClip();
    void pushQuad(const Rect &dst, const UvRect &uv, const Color &c);

    static constexpr std::size_t kMaxQuads = 4096;

    bool ready_ = false;
    int atlasWidth_ = 0;
    int atlasHeight_ = 0;
    int canvasWidth_ = 0;
    int canvasHeight_ = 0;
    int pixelWidth_ = 0;
    int pixelHeight_ = 0;
    GLuint program_ = 0;
    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint ibo_ = 0;
    std::size_t quadCount_ = 0;
    GLuint atlas_ = 0;
    GLint uScreen_ = -1;
    GLint uTex_ = -1;
    bool clipActive_ = false;
    Rect clip_;
    std::vector<Vertex> vertices_;
};

}  // namespace rmg_ui

#endif  // RMG_UI_GL_RENDERER_HPP
