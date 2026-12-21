#ifndef PLATFORM_GXM_RENDER_H_
#define PLATFORM_GXM_RENDER_H_

#include <platform/render.h>
#include <platform/sync.h>
#include <psp2/gxm.h>
#include <psp2/kernel/sysmem.h>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>

namespace pf { namespace gxm {

class GpuHeap
{
public:
    GpuHeap(const char* name, SceKernelMemBlockType type, uint32_t chunkSize, uint32_t attributes);
    ~GpuHeap();
    void* allocate(uint32_t size, uint32_t alignment);
    void free(void* pointer);

private:
    struct Chunk
    {
        SceUID                          uid;
        uint8_t*                        base;
        uint32_t                        size;
        std::map<uint32_t, uint32_t>    holes;
    };
    bool addChunk(uint32_t minimum);

    const char*                         m_name;
    SceKernelMemBlockType               m_type;
    uint32_t                            m_chunkSize;
    uint32_t                            m_attributes;
    std::vector<Chunk*>                 m_chunks;
    std::unordered_map<void*, std::pair<Chunk*, uint32_t>> m_used;
};

class FramePool
{
public:
    typedef bool (*Finished)(void* context, uint32_t frameIndex);

    FramePool(const char* name, uint32_t chunkSize) : m_name(name), m_chunkSize(chunkSize) {}
    ~FramePool();
    void begin(uint32_t frameIndex, Finished finished, void* context);
    void* allocate(uint32_t size, uint32_t alignment);
    void* take(uint32_t minimum, uint32_t* size);
    void reserve(uint32_t chunks);

private:
    struct Chunk
    {
        SceUID      uid;
        uint8_t*    base;
        uint32_t    size, used, lastUse;
    };
    int freeChunk(uint32_t minimum);
    void addChunk(uint32_t minimum);

    const char*         m_name;
    uint32_t            m_chunkSize;
    std::vector<Chunk>  m_chunks;
    int                 m_current = -1;
    uint32_t            m_frame = 0;
    Finished            m_finished = nullptr;
    void*               m_context = nullptr;
};

class HostArena
{
public:
    ~HostArena();
    void reset() { m_block = 0; m_used = 0; }
    void* allocate(uint32_t size);

private:
    enum { BlockSize = 64 * 1024 };
    std::vector<uint8_t*>   m_blocks;
    size_t                  m_block = 0;
    uint32_t                m_used = 0;
};

struct Texture : render::TextureStorage
{
    void*               data;
    uint32_t            bytes;
    uint32_t            faceStride;
    uint32_t            stride;
    SceGxmTexture       texture;
    SceGxmColorSurface  surfaces[6];
    uint32_t            lastTicket = 0;
};

struct Depth : render::DepthStorage
{
    void*                       data;
    void*                       stencil;
    SceGxmDepthStencilSurface   surface;
    SceGxmDepthStencilSurface   msaaSurface;
    uint8_t                     samples = 1;
};

struct Buffer : render::BufferStorage
{
};

class FrameRenderer
{
public:
    enum
    {
        Slots = 3
    };

    bool init(SceGxmContext* context, SceGxmShaderPatcher* patcher, volatile unsigned int* notifications);
    void shutdown();

    render::Frame* beginFrame(uint32_t width, uint32_t height);
    void submitted(render::Frame* frame, uint32_t vblanks);
    uint32_t completedFrame();
    void limitAhead(uint32_t ahead);
    uint32_t lastIndex() const { return m_lastIndex; }
    uint32_t loadPrograms(const char* path);
    void savePrograms(const char* path) const;
    render::TextureStorage* createTexture(const render::TextureDesc& desc);
    void writeTexture(render::TextureStorage* texture, uint32_t face, uint32_t level, const void* data, uint32_t pitch);
    void readTexture(const render::TextureStorage* texture, uint32_t face, uint32_t level, void* data, uint32_t pitch);
    void copyTexture(render::TextureStorage* to, const render::TextureStorage* from);
    uint32_t writeTextureAsync(render::TextureStorage* texture, uint32_t face, uint32_t level, const void* data,
                               uint32_t pitch);
    uint32_t copyTextureAsync(render::TextureStorage* to, const render::TextureStorage* from);
    render::DepthStorage* createDepth(uint32_t width, uint32_t height, uint32_t samples);
    render::BufferStorage* createBuffer(uint32_t size);
    void release(render::TextureStorage* texture);
    void release(render::DepthStorage* depth);
    void release(render::BufferStorage* buffer);

    bool uploadDone(uint32_t ticket);
    void waitUpload(uint32_t ticket);
    void waitWrites(const render::TextureStorage* texture);

    struct Shown
    {
        bool                presentScene;
        bool                offscreen;
        SceGxmTexture       texture;
        SceGxmNotification* done;
        uint32_t            vblanks;
        uint32_t            showAt;
    };
    Shown drawFrame(const render::Frame& frame, const SceGxmColorSurface* display, SceGxmSyncObject* displaySync,
                    bool stretchDirect);

private:
    struct Slot
    {
        render::Frame                   frame;
        std::vector<render::Scene>      scenes;
        std::vector<render::DrawCall>   draws;
        std::vector<render::Viewport>   viewports;
        std::vector<float>              constants;
        void*                           vertices = nullptr;
        SceGxmNotification              done = {};
        bool                            inFlight = false;
        uint32_t                        vblanks = 2;
        Texture*                        offscreen = nullptr;
        bool                            direct = false;
    };
    struct ScenePlan
    {
        bool        depthUsed;
        bool        skipped;
        uint32_t    carriedTo;
        bool        msaa;
        bool        storesDepth;
        SceGxmColorSurface          msaaColor;
        const SceGxmColorSurface*   color;
        SceGxmSyncObject*           sync;
        uint32_t                    width, height;
        float                       scaleX, scaleY;
        uint32_t                    firstOrder, orderCount;
        uint32_t                    firstJob, jobCount;
    };
    void planFrame(const render::Frame& frame, bool stretchDirect);
    bool presentScene(const render::Frame& frame) const;
    const SceGxmTexture* offscreen(const render::Frame& frame) const;
    void sortScene(const render::Frame& frame, uint32_t scene);
    struct SortStats
    {
        uint32_t    frames = 0;
        uint64_t    draws = 0, discards = 0, before = 0, after = 0;
        uint64_t    allBefore = 0, allAfter = 0;
        uint32_t    largest = 0, largestDiscards = 0, largestBefore = 0, largestAfter = 0;
    };
    struct Pending
    {
        int         kind;
        void*       object;
        uint32_t    after;
    };
    struct VertexProgram
    {
        SceGxmShaderPatcherId           id = nullptr;
        const SceGxmProgram*            program = nullptr;
        std::vector<const SceGxmProgramParameter*> fields;
        uint32_t                        uniformBytes = 0;
    };
    struct FragmentProgram
    {
        SceGxmShaderPatcherId           id = nullptr;
        const SceGxmProgram*            program = nullptr;
        std::vector<const SceGxmProgramParameter*> fields;
        uint32_t                        uniformBytes = 0;
        unsigned int                    units[render::MaxSamplers] = {};
        bool                            owned = false;
    };
    enum
    {
        Variants = 1 + render::FactorCount
    };

    struct VertexEntry
    {
        SceGxmVertexProgram*    program = nullptr;
        uint8_t                 source = 0;
        uint32_t                drawSize = 0, stateSize = 0, uniformBytes = 0;
    };
    struct FragmentEntry
    {
        SceGxmFragmentProgram*  program = nullptr;
        uint32_t                stateSize = 0, uniformBytes = 0;
    };
    struct DrawPrograms
    {
        const VertexEntry*      vertex;
        const FragmentEntry*    fragment;
    };
    struct ContextState
    {
        render::DrawState       last;
        bool                    valid = false;
        uint32_t                vertexConstants = 0, fragmentConstants = 0;
        uint16_t                viewport = 0xffff;
        const VertexEntry*      vertex = nullptr;
        const FragmentEntry*    fragment = nullptr;
        float                   scaleX = 1.0f, scaleY = 1.0f;

        void reset(float x, float y) { valid = false; viewport = 0xffff; scaleX = x; scaleY = y; }
    };
    struct Recorder
    {
        SceGxmContext*          context = nullptr;
        ContextState            state;
        bool                    precomputed = false;
        FramePool               data{"gxm_draws", 512 * 1024};
        HostArena               words;
    };
    struct Worker
    {
        FrameRenderer*          owner = nullptr;
        Recorder                recorder;
        FramePool               vdm{"gxm_list_vdm", 64 * 1024};
        FramePool               vertex{"gxm_list_vertex", 256 * 1024};
        FramePool               fragment{"gxm_list_fragment", 64 * 1024};
        void*                   hostMem = nullptr;
        uint32_t                frame = 0;
        Thread*                 thread = nullptr;
        uint8_t                 index = 0;
        uint8_t                 core = 1;
    };
    struct Job
    {
        uint32_t                scene, begin, end;
        SceGxmCommandList       lists[2];
        bool                    ok[2];
        std::atomic<int8_t>     used{-1};
        std::atomic<bool>       abandon{false};
    };
    enum : uint32_t
    {
        MaxJobs = 511,
        ClaimCountShift = 10,
        ClaimGenerationShift = 20,
        ClaimIndexMask = (1u << ClaimCountShift) - 1
    };

    struct Upload
    {
        FrameRenderer*      owner;
        uint32_t            ticket, after;
        Texture*            to;
        const Texture*      from;
        uint32_t            face, level, pitch;
        const void*         data;
    };
    uint32_t queueUpload(Upload* upload);
    static void runUpload(void* upload);
    void settle(const Texture* texture);
    void waitFrameUploads(const render::Frame& frame);
    void freePending();
    void destroy(int kind, void* object);
    const VertexEntry* vertexProgram(uint8_t program, uint8_t layout);
    const FragmentEntry* fragmentProgram(const render::DrawState& state, bool msaa);
    bool halfPrecision(const render::DrawState& state) const;
    const FragmentEntry* createFragment(uint64_t key);
    SceGxmRenderTarget* renderTarget(uint32_t width, uint32_t height, bool msaa);
    static bool finished(void* self, uint32_t frameIndex);
    void preparePrograms(const render::Frame& frame);
    void draw(Recorder& recorder, const render::Frame& frame, uint32_t index);
    void drawPrecomputed(Recorder& recorder, const render::Frame& frame, uint32_t index);
    void setFixedState(ContextState& c, SceGxmContext* context, const render::Frame& frame, const render::DrawCall& d,
                       bool first);
    SceGxmTexture samplerTexture(const render::DrawState& s, uint32_t i) const;
    void upload(void* buffer, const render::UniformField* fields, uint8_t count,
                const std::vector<const SceGxmProgramParameter*>& parameters, const float* constants);
    void initLists();
    void shutdownLists();
    bool createWorker(Worker& worker);
    static int workerEntry(void* worker);
    static void* listMemory(FramePool& pool, SceSize requested, SceSize* size);
    static void* vdmMemory(void* worker, SceSize requested, SceSize* size);
    static void* vertexMemory(void* worker, SceSize requested, SceSize* size);
    static void* fragmentMemory(void* worker, SceSize requested, SceSize* size);
    bool recordLists(const render::Frame& frame);
    void runJobs(Worker& worker);
    bool recordJob(Worker& worker, const render::Frame& frame, const Job& job, SceGxmCommandList* list);
    void beginWorkerFrame(Worker& worker, const render::Frame& frame);
    static bool finishJob(Job& job, uint32_t recording, bool ok, const SceGxmCommandList& list);
    void stealJobs(const render::Frame& frame);
    void leaveRecording();
    void waitRecorders();

    SceGxmContext*          m_context = nullptr;
    SceGxmShaderPatcher*    m_patcher = nullptr;
    GpuHeap*                m_textureHeap = nullptr;
    GpuHeap*                m_bufferHeap = nullptr;
    Slot                    m_slots[Slots];
    uint32_t                m_lastIndex = 0;
    uint32_t                m_shownSize = 0;
    bool                    m_shownDirect = false;
    uint32_t                m_shownLogs = 0;
    SceGxmMultisampleMode   m_msaa = SCE_GXM_MULTISAMPLE_NONE;
    uint32_t                m_msaaSamples = 1;
    uint32_t                m_msaaModeShown = 1;
    bool                    m_msaaFailed = false;
    uint32_t                m_msaaShown = ~0u;
    uint32_t                m_msaaLogs = 0;
    uint32_t                m_depthLogs = 0;
    std::vector<uint8_t>    m_drawMsaa;
    uint32_t                m_completed = 0;
    std::vector<Pending>    m_pending;
    SceUID                  m_sequenceUid = -1;
    uint16_t*               m_sequence = nullptr;
    SceUID                  m_arenaUid = -1;
    Texture*                m_black = nullptr;
    uint32_t                m_nextTicket = 1;
    Mutex*                  m_uploadLock = nullptr;
    CondVar*                m_uploadDone = nullptr;
    std::vector<uint32_t>   m_uploading;
    std::atomic<uint32_t>   m_firstUploading{0xffffffffu};

    VertexProgram           m_vertexPrograms[render::VpCount];
    FragmentProgram         m_fragmentPrograms[render::FpCount][Variants];
    SceGxmShaderPatcherId   m_worldHalf = nullptr;
    bool                    m_particleHalf = false;
    std::unordered_map<uint32_t, VertexEntry>              m_vertexCache;
    std::unordered_map<uint64_t, FragmentEntry>            m_fragmentCache;
    bool                    m_loadingPrograms = false;
    std::map<uint32_t, SceGxmRenderTarget*>                 m_targets;

    std::atomic<bool>           m_precomputed{true};
    bool                        m_cullSwap = false;
    Recorder                    m_main;
    std::vector<DrawPrograms>   m_programs;
    std::vector<ScenePlan>      m_plan;
    std::vector<uint32_t>       m_order;
    bool                        m_drawSort = true;
    bool                        m_sceneLog = false;
    struct HeldDraw
    {
        const void*             vertices;
        const uint16_t*         indices;
        uint32_t                count;
        uint32_t                index;
    };
    std::vector<HeldDraw>       m_held;
    SortStats                   m_sortStats;

    std::vector<Worker*>        m_workers;
    Mutex*                      m_jobLock = nullptr;
    CondVar*                    m_recordersDone = nullptr;
    Semaphore*                  m_wake = nullptr;
    std::unique_ptr<Job[]>      m_jobs;
    uint32_t                    m_jobCount = 0;
    const render::Frame*        m_jobFrame = nullptr;
    std::atomic<uint32_t>       m_claim{0};
    uint32_t                    m_jobGeneration = 0;
    std::atomic<uint32_t>       m_recording{0};
    std::atomic<uint32_t>       m_recorderWaiters{0};
    std::atomic<bool>           m_stop{false};
};

}}

#endif
