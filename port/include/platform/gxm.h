#ifndef PLATFORM_GXM_H_
#define PLATFORM_GXM_H_

#include <platform/render.h>
#include <cstdint>

namespace pf { namespace gxm {

enum
{
    DisplayWidth    = 960,
    DisplayHeight   = 544,
    MaxWindowWidth  = 1024,
    MaxWindowHeight = 768
};

struct Rect
{
    int x0, y0, x1, y1;

    bool empty() const { return x0 >= x1 || y0 >= y1; }
    void unite(const Rect& r);
};

class Device
{
public:
    static Device& get();

    bool init();
    void shutdown();

    void writeFront(const uint16_t* pixels, uint32_t stride, uint32_t width, uint32_t height, const Rect& area);

    void setGamma(float gamma);
    static Rect windowRect(uint32_t width, uint32_t height);

    render::Frame* beginFrame(uint32_t width, uint32_t height);
    void submitFrame(render::Frame* frame, uint32_t vblanks);
    bool lastVblank(uint32_t* number, uint32_t* us) const;
    uint32_t latePictures();
    uint32_t repeatedPictures();
    uint32_t lateness(uint32_t* inRow) const;
    uint32_t completedFrame();
    void limitFramesAhead(uint32_t ahead);
    bool inputDelay(uint32_t* average, uint32_t* longest);
    uint32_t lastBegunFrame() const;
    void usePrograms(const char* path);
    bool busy(const render::Resource& resource) { return resource.lastUse > completedFrame(); }

    render::TextureStorage* createTexture(const render::TextureDesc& desc);
    void writeTexture(render::TextureStorage* texture, uint32_t face, uint32_t level, const void* data,
                      uint32_t pitch);
    void readTexture(const render::TextureStorage* texture, uint32_t face, uint32_t level, void* data,
                     uint32_t pitch);
    void copyTexture(render::TextureStorage* to, const render::TextureStorage* from);
    uint32_t writeTextureAsync(render::TextureStorage* texture, uint32_t face, uint32_t level, const void* data,
                               uint32_t pitch);
    uint32_t copyTextureAsync(render::TextureStorage* to, const render::TextureStorage* from);
    bool uploadDone(uint32_t ticket);
    void waitUpload(uint32_t ticket);
    render::DepthStorage* createDepth(uint32_t width, uint32_t height, uint32_t samples);
    render::BufferStorage* createBuffer(uint32_t size);
    void release(render::TextureStorage* texture);
    void release(render::DepthStorage* depth);
    void release(render::BufferStorage* buffer);

private:
    Device();
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    struct Impl;
    Impl*       m_impl;
};

}}

#endif
