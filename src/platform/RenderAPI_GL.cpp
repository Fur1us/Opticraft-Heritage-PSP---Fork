#include "platform/RenderAPI.h"


#if defined(PLATFORM_PSP)
#include <GL/gl.h>
#include <GL/glu.h>
#ifndef APIENTRY
#define APIENTRY
#endif
#ifndef APIENTRYP
#define APIENTRYP APIENTRY *
#endif
#include <SDL.h>
#else
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#endif
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#if PLATFORM_PSP && defined(PSP_VERTEX_LIGHTING) && PSP_VERTEX_LIGHTING
#include <array>
#include "psp/render/PspVertexLighting.h"

#include "platform/Log.h"
#include "platform/PlatformCompat.h"
static void mcGlErrProbe(const char* where) {
    (void)where;
}

#endif


#ifndef GL_NEAREST_MIPMAP_LINEAR
#define GL_NEAREST_MIPMAP_LINEAR 0x2702
#endif

#ifndef GL_TEXTURE_BASE_LEVEL
#define GL_TEXTURE_BASE_LEVEL 0x813C
#endif
#ifndef GL_TEXTURE_MAX_LEVEL
#define GL_TEXTURE_MAX_LEVEL 0x813D
#endif

#define GL_MATERIAL_FACE GL_FRONT_AND_BACK
#ifndef GL_RESCALE_NORMAL
#define GL_RESCALE_NORMAL 0x803A
#endif

#ifndef GL_SAMPLES_PASSED_ARB
#define GL_SAMPLES_PASSED_ARB 0x8914
#endif
#ifndef GL_QUERY_RESULT_ARB
#define GL_QUERY_RESULT_ARB 0x8866
#endif
#ifndef GL_QUERY_RESULT_AVAILABLE_ARB
#define GL_QUERY_RESULT_AVAILABLE_ARB 0x8867
#endif

static bool desktopHasOpenGL12()
{
#if PLATFORM_PSP
    return false;
#else
    const char *version = reinterpret_cast<const char *>(glGetString(GL_VERSION));
    if (version == nullptr)
        return false;
    int major = 0;
    int minor = 0;
    if (std::sscanf(version, "%d.%d", &major, &minor) != 2)
        return false;
    return major > 1 || (major == 1 && minor >= 2);
#endif
}

#if PLATFORM_PSP
bool renderDrawCaptured(const RenderCapturedMesh& mesh);
bool renderCaptureInterleaved(const RenderInterleavedMesh& mesh, RenderCapturedMesh& out,
                              bool append = false);
void pspUploadCapturedMeshVbo(RenderCapturedMesh& mesh);
void pspReleaseCapturedMeshVbo(RenderCapturedMesh& mesh);
static void pspRecycleCapturedMeshVbo(RenderCapturedMesh& mesh);

enum class PspDisplayCmdType {
    DrawCaptured,
    PushMatrix,
    PopMatrix,
    Translate,
    Scale,
    Rotate,
    Color4f,
    BindTexture,
    CallList,
    LoadTerrainTransform
};

struct PspDisplayCmd
{
    PspDisplayCmdType type;
    union {
        struct { float x, y, z; } translate;
        struct { float x, y, z; } scale;
        struct { float tx, ty, tz, scale; } terrainTransform;
        struct { float angle, x, y, z; } rotate;
        struct { float r, g, b, a; } color;
        int integer;
        std::uint32_t meshIndex;
    } data;
};

struct PspDisplayList
{
    std::vector<PspDisplayCmd> commands;
    std::vector<RenderCapturedMesh> meshes;
    bool inUse = false;
    bool compactTerrainMeshes = false;
    bool reservedForStaging = false;

    void clear()
    {
        for (RenderCapturedMesh& mesh : meshes)
            pspReleaseCapturedMeshVbo(mesh);
        std::vector<PspDisplayCmd>().swap(commands);
        std::vector<RenderCapturedMesh>().swap(meshes);
        inUse = false;
        compactTerrainMeshes = false;
    }

    void resetForRecord()
    {
        for (RenderCapturedMesh& mesh : meshes)
            pspRecycleCapturedMeshVbo(mesh);
        commands.clear();
        meshes.clear();
        inUse = false;
        compactTerrainMeshes = false;
    }
};

static std::vector<PspDisplayList> s_pspLists;
static int s_pspCurrentRecordingList = 0;
static int s_pspTerrainStagingListIds[2] = { 0, 0 };
struct PspTerrainStagingSlot {
    int dstList = 0;
    int listId = 0;
};
static std::vector<PspTerrainStagingSlot> s_pspTerrainStagingSlots;
#if PLATFORM_PSP && defined(PSP_VERTEX_LIGHTING) && PSP_VERTEX_LIGHTING
static std::array<std::uint32_t, 256> s_pspVertexLightmap = [] {
    std::array<std::uint32_t, 256> colors{};
    colors.fill(0xffffffffu);
    return colors;
}();
#endif
static bool s_pspMeshBatchActive = false;
bool g_pspInMobModelRender = false;
static std::uint32_t s_pspMeshBatchBoundVbo = 0u;
static bool s_pspHasBaseModelView = false;
static float s_pspBaseModelView[16];
static bool s_pspMeshBatchTextureEnabled = false;
static bool s_pspMeshBatchColorEnabled = false;
static bool s_pspMeshBatchVertexEnabled = false;
static std::uint64_t s_pspTerrainSectionLists = 0;
static std::uint64_t s_pspTerrainDrawCalls = 0;
static std::uint64_t s_pspTerrainVertices = 0;
#endif

// Runtime GL entry-point loader. PSP uses SDL's loader; desktop uses GLFW.
static void *getProcEither(const char *arbName, const char *coreName)
{
#if PLATFORM_PSP
	void *f = SDL_GL_GetProcAddress(arbName);
	if (!f) f = SDL_GL_GetProcAddress(coreName);
	return f;
#else
	// glfwGetProcAddress returns a function pointer rather than the void*
	// SDL_GL_GetProcAddress used to; the reinterpret_cast is the usual
	// pointer-to-void* extension every desktop compiler accepts.
	void *f = reinterpret_cast<void *>(glfwGetProcAddress(arbName));
	if (!f) f = reinterpret_cast<void *>(glfwGetProcAddress(coreName));
	return f;
#endif
}

#if PLATFORM_PSP
using PfnGenBuffersARB = void (APIENTRY *)(GLsizei, GLuint *);
using PfnBindBufferARB = void (APIENTRY *)(GLenum, GLuint);
using PfnBufferDataARB = void (APIENTRY *)(GLenum, std::ptrdiff_t, const void *, GLenum);
using PfnDeleteBuffersARB = void (APIENTRY *)(GLsizei, const GLuint *);

#ifndef GL_ARRAY_BUFFER_ARB
#define GL_ARRAY_BUFFER_ARB 0x8892
#endif
#ifndef GL_STATIC_DRAW_ARB
#define GL_STATIC_DRAW_ARB 0x88E4
#endif

struct PspVboProcs
{
    bool initialized = false;
    bool available = false;
    PfnGenBuffersARB genBuffers = nullptr;
    PfnBindBufferARB bindBuffer = nullptr;
    PfnBufferDataARB bufferData = nullptr;
    PfnDeleteBuffersARB deleteBuffers = nullptr;
};

static PspVboProcs& pspVboProcs()
{
    static PspVboProcs procs;
    if (!procs.initialized)
    {
        procs.initialized = true;
        procs.genBuffers = reinterpret_cast<PfnGenBuffersARB>(getProcEither("glGenBuffersARB", "glGenBuffers"));
        procs.bindBuffer = reinterpret_cast<PfnBindBufferARB>(getProcEither("glBindBufferARB", "glBindBuffer"));
        procs.bufferData = reinterpret_cast<PfnBufferDataARB>(getProcEither("glBufferDataARB", "glBufferData"));
        procs.deleteBuffers = reinterpret_cast<PfnDeleteBuffersARB>(getProcEither("glDeleteBuffersARB", "glDeleteBuffers"));
        procs.available = procs.genBuffers && procs.bindBuffer && procs.bufferData && procs.deleteBuffers;
    }
    return procs;
}

void pspReleaseCapturedMeshVbo(RenderCapturedMesh& mesh)
{
    if (mesh.vboId == 0u) return;
    PspVboProcs& procs = pspVboProcs();
    if (procs.available)
    {
        GLuint id = static_cast<GLuint>(mesh.vboId);
        procs.deleteBuffers(1, &id);
    }
    mesh.vboId = 0u;
}

static std::vector<GLuint> s_pspFreeVboIds;
static constexpr std::size_t kPspMaxFreeVboIds = 32;

static void pspRecycleCapturedMeshVbo(RenderCapturedMesh& mesh)
{
    if (mesh.vboId == 0u) return;
    PspVboProcs& procs = pspVboProcs();
    if (!procs.available)
    {
        mesh.vboId = 0u;
        return;
    }
    if (s_pspFreeVboIds.size() < kPspMaxFreeVboIds)
    {
        s_pspFreeVboIds.push_back(static_cast<GLuint>(mesh.vboId));
        mesh.vboId = 0u;
        return;
    }
    pspReleaseCapturedMeshVbo(mesh);
}

void pspUploadCapturedMeshVbo(RenderCapturedMesh& mesh)
{
    PspVboProcs& procs = pspVboProcs();
    if (!procs.available || mesh.empty())
    {
        pspRecycleCapturedMeshVbo(mesh);
        return;
    }
    if (mesh.raw.empty())
        return;

    GLuint id = static_cast<GLuint>(mesh.vboId);
    if (id == 0)
    {
        if (!s_pspFreeVboIds.empty())
        {
            id = s_pspFreeVboIds.back();
            s_pspFreeVboIds.pop_back();
        }
        else
        {
            procs.genBuffers(1, &id);
            if (id == 0) return;
        }
    }
    procs.bindBuffer(GL_ARRAY_BUFFER_ARB, id);
    while (glGetError() != GL_NO_ERROR) {}
    procs.bufferData(GL_ARRAY_BUFFER_ARB, static_cast<std::ptrdiff_t>(mesh.byteSize()), mesh.raw.data(), GL_STATIC_DRAW_ARB);
    if (glGetError() != GL_NO_ERROR)
    {
        procs.bindBuffer(GL_ARRAY_BUFFER_ARB, 0);
        procs.deleteBuffers(1, &id);
        mesh.vboId = 0u;
        return;
    }
    procs.bindBuffer(GL_ARRAY_BUFFER_ARB, 0);
    mesh.vboId = static_cast<std::uint32_t>(id);
    decltype(mesh.raw)().swap(mesh.raw);
}
#endif


static bool glExtensionSupportedShim(const char *name)
{
#if PLATFORM_PSP
	return SDL_GL_ExtensionSupported(name) == SDL_TRUE;
#else
	return glfwExtensionSupported(name) == GLFW_TRUE;
#endif
}

static void activeTextureCompat(GLenum texture)
{
	using Function = void (APIENTRYP)(GLenum);
	static Function function = reinterpret_cast<Function>(getProcEither("glActiveTextureARB", "glActiveTexture"));
	if (function) function(texture);
}

static void clientActiveTextureCompat(GLenum texture)
{
	using Function = void (APIENTRYP)(GLenum);
	static Function function = reinterpret_cast<Function>(getProcEither("glClientActiveTextureARB", "glClientActiveTexture"));
	if (function) function(texture);
}

static void multiTexCoord2fCompat(GLenum texture, GLfloat u, GLfloat v)
{
	using Function = void (APIENTRYP)(GLenum, GLfloat, GLfloat);
	static Function function = reinterpret_cast<Function>(getProcEither("glMultiTexCoord2fARB", "glMultiTexCoord2f"));
	if (function) function(texture, u, v);
}

void glGenQueriesARB(GLsizei count, GLuint *queries)
{
	using Function = void (APIENTRYP)(GLsizei, GLuint *);
	static Function function = reinterpret_cast<Function>(getProcEither("glGenQueriesARB", "glGenQueries"));
	if (function) function(count, queries);
	else for (GLsizei i = 0; i < count; ++i) queries[i] = 0;
}

void glBeginQueryARB(GLenum target, GLuint query)
{
	using Function = void (APIENTRYP)(GLenum, GLuint);
	static Function function = reinterpret_cast<Function>(getProcEither("glBeginQueryARB", "glBeginQuery"));
	if (function) function(target, query);
}

void glEndQueryARB(GLenum target)
{
	using Function = void (APIENTRYP)(GLenum);
	static Function function = reinterpret_cast<Function>(getProcEither("glEndQueryARB", "glEndQuery"));
	if (function) function(target);
}

void glGetQueryObjectuivARB(GLuint query, GLenum parameter, GLuint *value)
{
	using Function = void (APIENTRYP)(GLuint, GLenum, GLuint *);
	static Function function = reinterpret_cast<Function>(getProcEither("glGetQueryObjectuivARB", "glGetQueryObjectuiv"));
	if (function) function(query, parameter, value);
	// Fail-OPEN: sin soporte de query -> disponible y "paso 1 sample" (visible),
	// nunca 0 (que marcaria todo como ocluido y borraria el mundo).
	else *value = 1u;
}


void renderEnable(RenderCapability capability)
{
#if PLATFORM_PSP
    // Fixed-function lighting caps are not accepted by pspGL's GL ES 1.1 path
    // (glEnable/glDisable return GL_INVALID_VALUE for ColorMaterial and friends).
    // The PSP renderer uses vertex lighting / direct GU, so these are no-ops.
    if (capability == RenderCapability::ColorMaterial ||
        capability == RenderCapability::Lighting ||
        capability == RenderCapability::Light0 ||
        capability == RenderCapability::Light1 ||
        capability == RenderCapability::Normalize ||
        capability == RenderCapability::RescaleNormal)
        return;
#endif
    switch (capability)
    {
        case RenderCapability::Texture2D: glEnable(GL_TEXTURE_2D); break;
#if !PLATFORM_PSP
        case RenderCapability::ColorMaterial: glEnable(GL_COLOR_MATERIAL); break;
#else
        case RenderCapability::ColorMaterial: break;
#endif
        case RenderCapability::CullFace: glEnable(GL_CULL_FACE); break;
        case RenderCapability::AlphaTest: glEnable(GL_ALPHA_TEST); break;
        case RenderCapability::Blend: glEnable(GL_BLEND); break;
        case RenderCapability::DepthTest: glEnable(GL_DEPTH_TEST); break;
        case RenderCapability::Fog: glEnable(GL_FOG); break;
        case RenderCapability::Lighting: glEnable(GL_LIGHTING); break;
        case RenderCapability::Normalize: glEnable(GL_NORMALIZE); break;
#if !PLATFORM_PSP
        case RenderCapability::RescaleNormal: glEnable(GL_RESCALE_NORMAL); break;
#else
        case RenderCapability::RescaleNormal: glEnable(GL_NORMALIZE); break;
#endif
        case RenderCapability::Light0: glEnable(GL_LIGHT0); break;
        #if !PLATFORM_PSP
        case RenderCapability::Light1: glEnable(GL_LIGHT1); break;
#else
        case RenderCapability::Light1: break;
#endif
#if !PLATFORM_PSP
        case RenderCapability::PolygonOffsetFill: glEnable(GL_POLYGON_OFFSET_FILL); break;
#else
        case RenderCapability::PolygonOffsetFill: break;
#endif
    }

    // { GLenum _e = glGetError(); if (_e) MC_LOG_WARN("gl.err", "0x%x renderEnable(cap=%d)\n", (unsigned)_e, (int)capability); }
}

void renderDisable(RenderCapability capability)
{
#if PLATFORM_PSP
    // Fixed-function lighting caps are not accepted by pspGL's GL ES 1.1 path
    // (glEnable/glDisable return GL_INVALID_VALUE for ColorMaterial and friends).
    // The PSP renderer uses vertex lighting / direct GU, so these are no-ops.
    if (capability == RenderCapability::ColorMaterial ||
        capability == RenderCapability::Lighting ||
        capability == RenderCapability::Light0 ||
        capability == RenderCapability::Light1 ||
        capability == RenderCapability::Normalize ||
        capability == RenderCapability::RescaleNormal)
        return;
#endif
    switch (capability)
    {
        case RenderCapability::Texture2D: glDisable(GL_TEXTURE_2D); break;
#if !PLATFORM_PSP
        case RenderCapability::ColorMaterial: glDisable(GL_COLOR_MATERIAL); break;
#else
        case RenderCapability::ColorMaterial: break;
#endif
        case RenderCapability::CullFace: glDisable(GL_CULL_FACE); break;
        case RenderCapability::AlphaTest: glDisable(GL_ALPHA_TEST); break;
        case RenderCapability::Blend: glDisable(GL_BLEND); break;
        case RenderCapability::DepthTest: glDisable(GL_DEPTH_TEST); break;
        case RenderCapability::Fog: glDisable(GL_FOG); break;
        case RenderCapability::Lighting: glDisable(GL_LIGHTING); break;
        case RenderCapability::Normalize: glDisable(GL_NORMALIZE); break;
#if !PLATFORM_PSP
        case RenderCapability::RescaleNormal: glDisable(GL_RESCALE_NORMAL); break;
#else
        case RenderCapability::RescaleNormal: glDisable(GL_NORMALIZE); break;
#endif
        case RenderCapability::Light0: glDisable(GL_LIGHT0); break;
        case RenderCapability::Light1:
#if PLATFORM_PSP
    break;
#else
    glDisable(GL_LIGHT1);
#endif
    break;
#if !PLATFORM_PSP
        case RenderCapability::PolygonOffsetFill: glDisable(GL_POLYGON_OFFSET_FILL); break;
#else
        case RenderCapability::PolygonOffsetFill: break;
#endif
    }

    // { GLenum _e = glGetError(); if (_e) MC_LOG_WARN("gl.err", "0x%x renderDisable(cap=%d)\n", (unsigned)_e, (int)capability); }
}

void renderBlendFunc(RenderBlendFactor source, RenderBlendFactor destination)
{
    auto glFactor = [](RenderBlendFactor factor) -> GLenum
    {
        switch (factor)
        {
            case RenderBlendFactor::Zero: return GL_ZERO;
            case RenderBlendFactor::One: return GL_ONE;
            case RenderBlendFactor::SrcColor: return GL_SRC_COLOR;
            case RenderBlendFactor::OneMinusSrcColor: return GL_ONE_MINUS_SRC_COLOR;
            case RenderBlendFactor::SrcAlpha: return GL_SRC_ALPHA;
            case RenderBlendFactor::OneMinusSrcAlpha: return GL_ONE_MINUS_SRC_ALPHA;
            case RenderBlendFactor::DstAlpha: return GL_DST_ALPHA;
            case RenderBlendFactor::OneMinusDstAlpha: return GL_ONE_MINUS_DST_ALPHA;
            case RenderBlendFactor::DstColor: return GL_DST_COLOR;
            case RenderBlendFactor::OneMinusDstColor: return GL_ONE_MINUS_DST_COLOR;
        }
        return GL_ONE;
    };
    glBlendFunc(glFactor(source), glFactor(destination));
    mcGlErrProbe("renderBlendFunc");
}

void renderDepthMask(bool enabled)
{
    glDepthMask(enabled ? GL_TRUE : GL_FALSE);
    mcGlErrProbe("renderDepthMask");
}

void renderDepthFunc(RenderCompare function)
{
    auto glCompare = [](RenderCompare compare) -> GLenum
    {
        switch (compare)
        {
            case RenderCompare::Never: return GL_NEVER;
            case RenderCompare::Less: return GL_LESS;
            case RenderCompare::Equal: return GL_EQUAL;
            case RenderCompare::LessEqual: return GL_LEQUAL;
            case RenderCompare::Greater: return GL_GREATER;
            case RenderCompare::NotEqual: return GL_NOTEQUAL;
            case RenderCompare::GreaterEqual: return GL_GEQUAL;
            case RenderCompare::Always: return GL_ALWAYS;
        }
        return GL_ALWAYS;
    };
    glDepthFunc(glCompare(function));
}

void renderAlphaFunc(RenderCompare function, float reference)
{
    auto glCompare = [](RenderCompare compare) -> GLenum
    {
        switch (compare)
        {
            case RenderCompare::Never: return GL_NEVER;
            case RenderCompare::Less: return GL_LESS;
            case RenderCompare::Equal: return GL_EQUAL;
            case RenderCompare::LessEqual: return GL_LEQUAL;
            case RenderCompare::Greater: return GL_GREATER;
            case RenderCompare::NotEqual: return GL_NOTEQUAL;
            case RenderCompare::GreaterEqual: return GL_GEQUAL;
            case RenderCompare::Always: return GL_ALWAYS;
        }
        return GL_ALWAYS;
    };
    glAlphaFunc(glCompare(function), reference);
}

void renderCullFace(RenderFace face)
{
    switch (face)
    {
        case RenderFace::Front: glCullFace(GL_FRONT); break;
        case RenderFace::Back: glCullFace(GL_BACK); break;
        case RenderFace::FrontAndBack: glCullFace(GL_FRONT_AND_BACK); break;
    }
}

void renderColorMask(bool red, bool green, bool blue, bool alpha)
{
    glColorMask(red ? GL_TRUE : GL_FALSE, green ? GL_TRUE : GL_FALSE, blue ? GL_TRUE : GL_FALSE, alpha ? GL_TRUE : GL_FALSE);
}

#if PLATFORM_PSP && MC_LOG_LEVEL >= 1
void renderDebugQueryBoundTexture2D(int* outBound2d, unsigned int* outActiveUnit)
{
    GLint bound2d = 0;
    GLint activeUnit = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound2d);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeUnit);
    if (outBound2d != nullptr)
        *outBound2d = static_cast<int>(bound2d);
    if (outActiveUnit != nullptr)
        *outActiveUnit = static_cast<unsigned int>(activeUnit);
}
#endif

void renderBindTexture(int texture)
{
#if PLATFORM_PSP
    if (s_pspCurrentRecordingList > 0)
    {
        PspDisplayCmd cmd;
        cmd.type = PspDisplayCmdType::BindTexture;
        cmd.data.integer = texture;
        s_pspLists[s_pspCurrentRecordingList].commands.push_back(cmd);
        return;
    }
#endif
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
#if PLATFORM_PSP && MC_LOG_LEVEL >= 1
    {
        static unsigned int s_bindVerifyLogs = 0;
        if (s_bindVerifyLogs < 20u && texture > 0)
        {
            int actual = 0;
            unsigned int active = 0u;
            renderDebugQueryBoundTexture2D(&actual, &active);
            if (actual != texture)
            {
                ++s_bindVerifyLogs;
                MC_LOG_WARN("psp.bind_mismatch",
                    "req=%d actual=%d active=0x%x rec=%d",
                    texture, actual, active,
                    s_pspCurrentRecordingList);
            }
        }
    }
#endif
    mcGlErrProbe("renderBindTexture");
}

void renderSetActiveTextureUnit(int textureUnit)
{
    activeTextureCompat(static_cast<GLenum>(textureUnit));
}

void renderSetClientActiveTextureUnit(int textureUnit)
{
    clientActiveTextureCompat(static_cast<GLenum>(textureUnit));
}

void renderSetMultiTextureCoord(int textureUnit, float u, float v)
{
    multiTexCoord2fCompat(static_cast<GLenum>(textureUnit), u, v);
}

void renderSetLightmapColors(const std::uint32_t* colors, int count)
{
#if PLATFORM_PSP && defined(PSP_VERTEX_LIGHTING) && PSP_VERTEX_LIGHTING
    if (colors == nullptr || count <= 0)
        return;
    const int copyCount = count < static_cast<int>(s_pspVertexLightmap.size())
        ? count : static_cast<int>(s_pspVertexLightmap.size());
    std::memcpy(s_pspVertexLightmap.data(), colors,
                static_cast<std::size_t>(copyCount) * sizeof(std::uint32_t));
#else
    (void)colors;
    (void)count;
#endif
}

void renderColor4f(float r, float g, float b, float a)
{
#if PLATFORM_PSP
    if (s_pspCurrentRecordingList > 0)
    {
        PspDisplayCmd cmd;
        cmd.type = PspDisplayCmdType::Color4f;
        cmd.data.color.r = r;
        cmd.data.color.g = g;
        cmd.data.color.b = b;
        cmd.data.color.a = a;
        s_pspLists[s_pspCurrentRecordingList].commands.push_back(cmd);
        return;
    }
#endif
    glColor4f(r, g, b, a);
}

void renderColor3f(float r, float g, float b)
{
#if PLATFORM_PSP
    if (s_pspCurrentRecordingList > 0)
    {
        renderColor4f(r, g, b, 1.0f);
        return;
    }
#endif
    glColor3f(r, g, b);
}

void renderNormal3f(float x, float y, float z)
{
    glNormal3f(x, y, z);
}

void renderGenerateTextures(int count, int *textures)
{
    if (count <= 0 || textures == nullptr)
        return;
    glGenTextures(static_cast<GLsizei>(count), reinterpret_cast<GLuint *>(textures));
}

void renderDeleteTextures(int count, const int *textures)
{
    if (count <= 0 || textures == nullptr)
        return;
    glDeleteTextures(static_cast<GLsizei>(count), reinterpret_cast<const GLuint *>(textures));
}

#if PLATFORM_PSP
#include <unordered_map>
#include <vector>

namespace
{
struct PspUploadedTexSize
{
    int actualW = 0;
    int actualH = 0;
    int origW = 0;
    int origH = 0;
};

std::unordered_map<GLuint, PspUploadedTexSize> s_pspTexSizes;

GLuint currentBoundTexture2D()
{
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    return bound > 0 ? static_cast<GLuint>(bound) : 0u;
}

void recordPspTexSize(int level, int actualW, int actualH, int origW, int origH)
{
    if (level == 0)
    {
        const GLuint texId = currentBoundTexture2D();
        if (texId != 0u)
            s_pspTexSizes[texId] = PspUploadedTexSize{actualW, actualH, origW, origH};
    }
}
} // namespace
#endif

#if PLATFORM_PSP
static std::uint16_t packPspRgba4444(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    return static_cast<std::uint16_t>(
        ((static_cast<std::uint16_t>(r) & 0xF0u) << 8) |
        ((static_cast<std::uint16_t>(g) & 0xF0u) << 4) |
        ((static_cast<std::uint16_t>(b) & 0xF0u)) |
        ((static_cast<std::uint16_t>(a) & 0xF0u) >> 4));
}

static void convertRgba8ToRgba4444(const unsigned char *src, int width, int height, std::vector<std::uint16_t> &dst)
{
    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    dst.resize(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        const std::size_t s = i * 4u;
        dst[i] = packPspRgba4444(src[s + 0], src[s + 1], src[s + 2], src[s + 3]);
    }
}
#endif

void renderTextureSubImageRgba(int level, int x, int y, int width, int height, const void *pixels)
{
#if PLATFORM_PSP
    if (pixels == nullptr || width <= 0 || height <= 0)
        return;

    const unsigned char *src = static_cast<const unsigned char *>(pixels);
    if (level == 0)
    {
        const GLuint texId = currentBoundTexture2D();
        auto it = s_pspTexSizes.find(texId);
        if (it != s_pspTexSizes.end() &&
            it->second.origW > 0 && it->second.origH > 0 &&
            (it->second.actualW != it->second.origW || it->second.actualH != it->second.origH))
        {
            const int sx = (x * it->second.actualW) / it->second.origW;
            const int sy = (y * it->second.actualH) / it->second.origH;
            int sw = ((x + width) * it->second.actualW) / it->second.origW - sx;
            int sh = ((y + height) * it->second.actualH) / it->second.origH - sy;
            if (sw < 1) sw = 1;
            if (sh < 1) sh = 1;
            if (sx + sw > it->second.actualW) sw = it->second.actualW - sx;
            if (sy + sh > it->second.actualH) sh = it->second.actualH - sy;
            if (sw <= 0 || sh <= 0)
                return;

            std::vector<std::uint16_t> scaled(static_cast<std::size_t>(sw) * static_cast<std::size_t>(sh));
            for (int dy = 0; dy < sh; ++dy)
            {
                int srcRow = (dy * height) / sh;
                if (srcRow >= height) srcRow = height - 1;
                for (int dx = 0; dx < sw; ++dx)
                {
                    int srcCol = (dx * width) / sw;
                    if (srcCol >= width) srcCol = width - 1;
                    const std::size_t sIdx = (static_cast<std::size_t>(srcRow) * static_cast<std::size_t>(width) +
                                              static_cast<std::size_t>(srcCol)) * 4u;
                    const std::size_t dIdx = static_cast<std::size_t>(dy) * static_cast<std::size_t>(sw) +
                                             static_cast<std::size_t>(dx);
                    scaled[dIdx] = packPspRgba4444(src[sIdx + 0], src[sIdx + 1], src[sIdx + 2], src[sIdx + 3]);
                }
            }

            glTexSubImage2D(GL_TEXTURE_2D, level, sx, sy, sw, sh,
                            GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, scaled.data());
            return;
        }
    }
    std::vector<std::uint16_t> packed;
    convertRgba8ToRgba4444(src, width, height, packed);
    glTexSubImage2D(GL_TEXTURE_2D, level, x, y, width, height,
                    GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, packed.data());
    mcGlErrProbe("renderTextureSubImageRgba");
#else
    glTexSubImage2D(GL_TEXTURE_2D, level, x, y, width, height,
                    GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    mcGlErrProbe("renderTextureSubImageRgba");
#endif
}

// Specifies one mip level of the bound texture from tightly packed RGBA8.
//
// The desktop internal format stays GL_RGBA -- the third glTexImage2D argument
// is what decides the uploaded cost, and a desktop driver stores that as 32 bits
// per texel. The console backends pick their own storage (PS2: CT16, or PSMT8
// plus a CT16 CLUT when PS2_ENABLE_PSMT8 is on), which is why they take the
// pixels rather than a format enum.
void renderTextureImageRgba(int level, int width, int height, const void *pixels)
{
#if PLATFORM_PSP
    // PSP hardware strictly requires textures to be powers of two and at most 512x512.
    auto isPot = [](int x) { return x > 0 && (x & (x - 1)) == 0; };
    auto clampPot = [](int x) {
        int p = 1;
        while (p < x && p < 512) p <<= 1;
        if (p > 512) p = 512;
        return p;
    };

    if (width > 512 || height > 512 || !isPot(width) || !isPot(height))
    {
        const int targetWidth = clampPot(width);
        const int targetHeight = clampPot(height);
        std::vector<std::uint16_t> resampled(static_cast<std::size_t>(targetWidth) * static_cast<std::size_t>(targetHeight));
        const unsigned char *src = static_cast<const unsigned char *>(pixels);

        for (int y = 0; y < targetHeight; ++y)
        {
            const int sy = (y * height) / targetHeight;
            for (int x = 0; x < targetWidth; ++x)
            {
                const int sx = (x * width) / targetWidth;
                const std::size_t srcIdx = (static_cast<std::size_t>(sy) * width + sx) * 4u;
                const std::size_t dstIdx = static_cast<std::size_t>(y) * targetWidth + x;
                resampled[dstIdx] = packPspRgba4444(src[srcIdx + 0], src[srcIdx + 1], src[srcIdx + 2], src[srcIdx + 3]);
            }
        }
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, targetWidth, targetHeight, 0,
                     GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, resampled.data());
        recordPspTexSize(level, targetWidth, targetHeight, width, height);
        return;
    }
    if (pixels != nullptr && width > 0 && height > 0)
    {
        std::vector<std::uint16_t> packed;
        convertRgba8ToRgba4444(static_cast<const unsigned char *>(pixels), width, height, packed);
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, width, height, 0,
                     GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, packed.data());
    }
    else
    {
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, width, height, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    }
    recordPspTexSize(level, width, height, width, height);
#else
    glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, width, height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, pixels);
#endif
}

// Only the desktop backend maps these one-to-one onto texture state. The Wii
// takes all three in wii_native_texture_begin_upload, before any level exists,
// so there is nothing left to program by the time this is called; the PS2
// resolves wrap per primitive from the UV bounds instead of per texture. See
// ps2_texture_set_parameters for why that is the better answer there.
void renderTextureParameters(bool blur, bool mipmaps, bool clamp)
{
#if PLATFORM_PSP
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, blur ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, blur ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
#else
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    blur ? GL_LINEAR : (mipmaps ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, blur ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
#endif
}

void renderApplyTextureQuality(bool blur, int mipmapLevel, bool mipmapLinear, int anisotropy)
{
    GLenum minFilter = blur ? GL_LINEAR : GL_NEAREST;
    if (mipmapLevel > 0)
    {
        if (blur)
            minFilter = GL_LINEAR_MIPMAP_LINEAR;
        else
            minFilter = mipmapLinear ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, blur ? GL_LINEAR : GL_NEAREST);
    // Only the selected chain is uploaded. Clamp sampling to that chain so a
    // texture does not become incomplete by implicitly requiring lower levels.
    if (desktopHasOpenGL12())
    {
        #ifndef PLATFORM_PSP
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, mipmapLevel > 0 ? mipmapLevel : 0);
        #endif
    }

    if (glExtensionSupportedShim("GL_EXT_texture_filter_anisotropic"))
    {
        GLfloat maximum = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maximum);
        const GLfloat requested = static_cast<GLfloat>(anisotropy < 1 ? 1 : anisotropy);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT,
                        requested < maximum ? requested : maximum);
    }
}

int renderGetMaxAnisotropy()
{
    if (!glExtensionSupportedShim("GL_EXT_texture_filter_anisotropic"))
        return 1;
    GLfloat maximum = 1.0f;
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maximum);
    return maximum > 1.0f ? static_cast<int>(maximum) : 1;
}

int renderGetMaxSamples()
{
    // The default framebuffer's actual sample count, read back through the
    // GL 1.3 multisample queries — GLFW degrades the requested GLFW_SAMPLES
    // hint itself when the format is unavailable (see GLContext.cpp), so
    // this reports what was really created.
    int buffers = 0;
    int samples = 0;
    glGetIntegerv(GL_SAMPLE_BUFFERS, &buffers);
    glGetIntegerv(GL_SAMPLES, &samples);
    return buffers > 0 && samples > 0 ? samples : 0;
}

bool renderTextureBeginUpload(int, int, int, int, bool, bool, bool, bool) { return true; }
bool renderTextureIsValid(int texture) { return texture > 0; }
void renderResetResources()
{
#if PLATFORM_PSP
    s_pspCurrentRecordingList = 0;
    s_pspTerrainStagingSlots.clear();
    s_pspTerrainStagingListIds[0] = 0;
    s_pspTerrainStagingListIds[1] = 0;
    for (auto& dl : s_pspLists)
    {
        dl.clear();
    }
    s_pspLists.clear();

    if (!s_pspFreeVboIds.empty())
    {
        PspVboProcs& procs = pspVboProcs();
        if (procs.available)
        {
            procs.deleteBuffers(static_cast<GLsizei>(s_pspFreeVboIds.size()), s_pspFreeVboIds.data());
        }
        s_pspFreeVboIds.clear();
    }
#endif
}


void renderFogf(RenderFogParameter parameter, float value)
{
#if PLATFORM_PSP
    if (parameter == RenderFogParameter::Density)
        return;
    if (parameter == RenderFogParameter::DistanceMode)
        return;
    if (parameter == RenderFogParameter::Start)
    {
        glFogf(GL_FOG_START, value);
        return;
    }
    if (parameter == RenderFogParameter::End)
    {
        glFogf(GL_FOG_END, value);
        return;
    }
    if (parameter == RenderFogParameter::Mode)
    {
        glFogf(GL_FOG_MODE, value);
        return;
    }
    glFogf(GL_FOG_COLOR, value);
#else
    GLenum glParameter = GL_FOG_DENSITY;
    switch (parameter)
    {
        case RenderFogParameter::Density: glParameter = GL_FOG_DENSITY; break;
        case RenderFogParameter::Start: glParameter = GL_FOG_START; break;
        case RenderFogParameter::End: glParameter = GL_FOG_END; break;
        case RenderFogParameter::Mode: glParameter = GL_FOG_MODE; break;
        case RenderFogParameter::Color: glParameter = GL_FOG_COLOR; break;
        case RenderFogParameter::DistanceMode:
#ifdef GL_FOG_DISTANCE_MODE_NV
            glParameter = GL_FOG_DISTANCE_MODE_NV;
#else
            return;
#endif
            break;
    }
    glFogf(glParameter, value);
#endif
}

void renderFogi(RenderFogParameter parameter, RenderFogMode value)
{
#if PLATFORM_PSP
    if (parameter == RenderFogParameter::DistanceMode)
        return;
    if (value == RenderFogMode::Exp || value == RenderFogMode::Exp2)
        return;
    if (value == RenderFogMode::EyeRadial)
        return;
    glFogi(GL_FOG_MODE, GL_LINEAR);
#else
    if (parameter == RenderFogParameter::DistanceMode &&
        !renderSupportsFeature(RenderFeature::FancyFogDistance))
        return;
    const GLenum glParameter = parameter == RenderFogParameter::DistanceMode ? GL_FOG_DISTANCE_MODE_NV : GL_FOG_MODE;
    GLint glMode = GL_LINEAR;
    switch (value)
    {
        case RenderFogMode::Exp: glMode = GL_EXP; break;
        case RenderFogMode::Exp2: glMode = GL_EXP2; break;
        case RenderFogMode::Linear: glMode = GL_LINEAR; break;
        case RenderFogMode::EyeRadial: glMode = GL_EYE_RADIAL_NV; break;
    }
    glFogi(glParameter, glMode);
#endif
}

void renderFogColor(const float* values)
{
    glFogfv(GL_FOG_COLOR, values);
}

void renderLightfv(int lightIndex, RenderLightParameter parameter, const float* values)
{
#if PLATFORM_PSP
    if (lightIndex != 0)
        return;
#endif
    GLenum glParameter = GL_POSITION;
    switch (parameter)
    {
        case RenderLightParameter::Ambient: glParameter = GL_AMBIENT; break;
        case RenderLightParameter::Diffuse: glParameter = GL_DIFFUSE; break;
        case RenderLightParameter::Specular: glParameter = GL_SPECULAR; break;
        case RenderLightParameter::Position: glParameter = GL_POSITION; break;
    }
    glLightfv(GL_LIGHT0 + lightIndex, glParameter, values);
}

void renderLightModelAmbient(const float* values)
{
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, values);
}

void renderColorMaterial(RenderFace face, RenderColorMaterialMode mode)
{
#ifndef PLATFORM_PSP
    GLenum glFace = face == RenderFace::Front ? GL_FRONT : face == RenderFace::Back ? GL_BACK : GL_FRONT_AND_BACK;
    GLenum glMode = mode == RenderColorMaterialMode::Ambient ? GL_AMBIENT : GL_AMBIENT_AND_DIFFUSE;
    glColorMaterial(glFace, glMode);
#else
    // pspGL (OpenGL ES 1.1) omits glColorMaterial(), so fixed-function lighting
    // falls back to OpenGL's dark default material ambient (0.2, 0.2, 0.2).
    // Drive neutral white ambient/diffuse material directly so lit previews and
    // items aren't darkened.
    (void)face;
    const GLfloat white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const GLfloat lift[4]  = {0.2f, 0.2f, 0.2f, 1.0f};
    if (mode == RenderColorMaterialMode::Ambient)
        glMaterialfv(GL_MATERIAL_FACE, GL_AMBIENT, white);
    else
        glMaterialfv(GL_MATERIAL_FACE, GL_AMBIENT_AND_DIFFUSE, white);
    glMaterialfv(GL_MATERIAL_FACE, GL_EMISSION, lift);
#endif
}

void renderShadeModel(RenderShadeModel model)
{
    glShadeModel(model == RenderShadeModel::Smooth ? GL_SMOOTH : GL_FLAT);
}

void renderClear(unsigned int mask)
{
    glClear(static_cast<GLbitfield>(mask));
    mcGlErrProbe("renderClear");
}

void renderFinishGpu()
{
    glFinish();
}

// The GL backend has no separate submit step: SDL_GL_SwapWindow is the frame
// boundary and the driver already pipelines behind it.
void renderSubmitFrame()
{
}

void renderClearColor(float r, float g, float b, float a)
{
    glClearColor(r, g, b, a);
}

void renderClearDepth(double depth)
{
    glClearDepth(depth);
}

void renderPolygonOffset(float factor, float units)
{
    glPolygonOffset(factor, units);
}

void renderLineWidth(float width)
{
    glLineWidth(width);
}

void renderViewport(int x, int y, int width, int height)
{
    glViewport(x, y, width, height);
}

void renderGetViewport(int* values)
{
    if (values != nullptr)
        glGetIntegerv(GL_VIEWPORT, values);
}

void renderGetMatrix(RenderMatrixQuery query, float* values)
{
    GLenum glQuery = query == RenderMatrixQuery::Projection ? GL_PROJECTION_MATRIX : query == RenderMatrixQuery::Texture ? GL_TEXTURE_MATRIX : GL_MODELVIEW_MATRIX;
    glGetFloatv(glQuery, values);
}

const unsigned char* renderGetString(RenderStringQuery query)
{
    GLenum glQuery = query == RenderStringQuery::Vendor ? GL_VENDOR : query == RenderStringQuery::Renderer ? GL_RENDERER : query == RenderStringQuery::Version ? GL_VERSION : GL_EXTENSIONS;
    return glGetString(glQuery);
}

bool renderSupportsFeature(RenderFeature feature)
{
    switch (feature)
    {
        case RenderFeature::FancyFogDistance:
            return glExtensionSupportedShim("GL_NV_fog_distance");
        case RenderFeature::OcclusionQuery:
            return glExtensionSupportedShim("GL_ARB_occlusion_query");
        case RenderFeature::Mipmaps:
            return desktopHasOpenGL12();
        case RenderFeature::AnisotropicFiltering:
            return glExtensionSupportedShim("GL_EXT_texture_filter_anisotropic");
        case RenderFeature::MultisampleAntialiasing:
            return renderGetMaxSamples() > 0;
    }
    return false;
}

unsigned int renderGetError()
{
    return glGetError();
}

void renderFogHint(RenderHintMode mode)
{
#ifndef PLATFORM_PSP
    glHint(GL_FOG_HINT, mode == RenderHintMode::Nicest ? GL_NICEST : GL_FASTEST);
#else
    (void)mode;
#endif
}


void renderMatrixMode(RenderMatrixMode mode)
{
    switch (mode)
    {
        case RenderMatrixMode::ModelView: glMatrixMode(GL_MODELVIEW); break;
        case RenderMatrixMode::Projection: glMatrixMode(GL_PROJECTION); break;
        case RenderMatrixMode::Texture: glMatrixMode(GL_TEXTURE); break;
    }
}

void renderLoadIdentity()
{
    glLoadIdentity();
}

void renderPushMatrix()
{
#if PLATFORM_PSP
    if (s_pspCurrentRecordingList > 0)
    {
        PspDisplayCmd cmd;
        cmd.type = PspDisplayCmdType::PushMatrix;
        s_pspLists[s_pspCurrentRecordingList].commands.push_back(cmd);
        return;
    }
#endif
    glPushMatrix();
}

void renderPopMatrix()
{
#if PLATFORM_PSP
    if (s_pspCurrentRecordingList > 0)
    {
        PspDisplayCmd cmd;
        cmd.type = PspDisplayCmdType::PopMatrix;
        s_pspLists[s_pspCurrentRecordingList].commands.push_back(cmd);
        return;
    }
#endif
    glPopMatrix();
}

void renderTranslate(float x, float y, float z)
{
#if PLATFORM_PSP
    if (s_pspCurrentRecordingList > 0)
    {
        PspDisplayCmd cmd;
        cmd.type = PspDisplayCmdType::Translate;
        cmd.data.translate.x = x;
        cmd.data.translate.y = y;
        cmd.data.translate.z = z;
        s_pspLists[s_pspCurrentRecordingList].commands.push_back(cmd);
        return;
    }
#endif
    glTranslatef(x, y, z);
}

void renderRotate(float angle, float x, float y, float z)
{
#if PLATFORM_PSP
    if (s_pspCurrentRecordingList > 0)
    {
        PspDisplayCmd cmd;
        cmd.type = PspDisplayCmdType::Rotate;
        cmd.data.rotate.angle = angle;
        cmd.data.rotate.x = x;
        cmd.data.rotate.y = y;
        cmd.data.rotate.z = z;
        s_pspLists[s_pspCurrentRecordingList].commands.push_back(cmd);
        return;
    }
#endif
    glRotatef(angle, x, y, z);
}

void renderScale(float x, float y, float z)
{
#if PLATFORM_PSP
    if (s_pspCurrentRecordingList > 0)
    {
        PspDisplayCmd cmd;
        cmd.type = PspDisplayCmdType::Scale;
        cmd.data.scale.x = x;
        cmd.data.scale.y = y;
        cmd.data.scale.z = z;
        s_pspLists[s_pspCurrentRecordingList].commands.push_back(cmd);
        return;
    }
#endif
    glScalef(x, y, z);
}

void renderScaleDouble(double x, double y, double z)
{
    glScaled(x, y, z);
}

void renderFrustum(double left, double right, double bottom, double top, double nearValue, double farValue)
{
    glFrustum(left, right, bottom, top, nearValue, farValue);
}

void renderOrtho(double left, double right, double bottom, double top, double nearValue, double farValue)
{
    glOrtho(left, right, bottom, top, nearValue, farValue);
}

void renderGenerateOcclusionQueries(int count, int* queries)
{
    glGenQueriesARB(static_cast<GLsizei>(count), reinterpret_cast<GLuint*>(queries));
}

void renderBeginOcclusionQuery(int query)
{
    if (!renderSupportsFeature(RenderFeature::OcclusionQuery))
        return;
    glBeginQueryARB(GL_SAMPLES_PASSED_ARB, static_cast<GLuint>(query));
}

void renderEndOcclusionQuery()
{
    if (!renderSupportsFeature(RenderFeature::OcclusionQuery))
        return;
    glEndQueryARB(GL_SAMPLES_PASSED_ARB);
}

bool renderOcclusionQueryResultAvailable(int query)
{
    GLuint value = 0;
    glGetQueryObjectuivARB(static_cast<GLuint>(query), GL_QUERY_RESULT_AVAILABLE_ARB, &value);
    return value != 0;
}

unsigned int renderOcclusionQueryResult(int query)
{
    GLuint value = 0;
    glGetQueryObjectuivARB(static_cast<GLuint>(query), GL_QUERY_RESULT_ARB, &value);
    return static_cast<unsigned int>(value);
}

bool renderReadPixelsRgb(int x, int y, int width, int height, void* pixels)
{
    if (pixels == nullptr || width <= 0 || height <= 0) return false;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(x, y, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels);
    return true;
}

void renderSetLegacyPresentationGamma(bool)
{
    // Desktop uses the real GLSL framebuffer gamma pass.
}

bool renderCopyFramebufferToBoundTexture(int x, int y, int width, int height)
{
    if (width <= 0 || height <= 0) return false;
#ifndef PLATFORM_PSP
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, x, y, width, height);
    return glGetError() == GL_NO_ERROR;
#else
    (void)x; (void)y;
    return true;
#endif
}



static bool renderCaptureInterleavedImpl(const RenderInterleavedMesh& mesh, RenderCapturedMesh& out,
                                         bool append, bool compactTerrain)
{
    if (mesh.data == nullptr || mesh.stride <= 0 || mesh.count <= 0)
        return false;
#if PLATFORM_PSP
    pspReleaseCapturedMeshVbo(out);
#endif
    if (!append)
        out.clear();

    // PSP terrain replay consumes only position, texture coordinates, and
    // color. Pack position as 16-bit fixed-point (1/256 block precision, 8 bytes
    // padded for 4-byte float UV alignment) and drop unused normal/brightness lanes.
    const bool canCompactTerrain = compactTerrain && mesh.stride == 32 && !mesh.positionShort &&
        (!mesh.hasTexture || (mesh.texCoordOffset >= 0 && mesh.texCoordOffset + 8 <= mesh.stride)) &&
        (!mesh.hasColor || (mesh.colorOffset >= 0 && mesh.colorOffset + 4 <= mesh.stride));
#if PLATFORM_PSP
    const bool expandQuadsToTriangles = canCompactTerrain &&
        mesh.primitive == RenderPrimitive::Quads && (mesh.count % 4) == 0;
#else
    const bool expandQuadsToTriangles = false;
#endif
    const RenderPrimitive outPrimitive = expandQuadsToTriangles
        ? RenderPrimitive::Triangles : mesh.primitive;
    const int outVertexCount = expandQuadsToTriangles ? (mesh.count / 4) * 6 : mesh.count;

    const bool capturedPositionShort = canCompactTerrain ? false : mesh.positionShort;
    const int capturedTexCoordOffset = canCompactTerrain ? 0 : mesh.texCoordOffset;
    const int capturedColorOffset = canCompactTerrain
        ? (mesh.hasTexture ? 8 : 0) : mesh.colorOffset;
    const int capturedPosOffset = canCompactTerrain
        ? (mesh.hasTexture ? 8 : 0) + (mesh.hasColor ? 4 : 0) : mesh.posOffset;
    const int capturedStride = canCompactTerrain
        ? capturedPosOffset + 12 : mesh.stride;
    const bool capturedHasNormals = canCompactTerrain ? false : mesh.hasNormals;
    const int capturedNormalOffset = canCompactTerrain ? 0 : mesh.normalOffset;
    const bool capturedHasBrightness = canCompactTerrain ? false : mesh.hasBrightness;
    const int capturedBrightnessOffset = canCompactTerrain ? 0 : mesh.brightnessOffset;
#if PLATFORM_PSP && defined(PSP_VERTEX_LIGHTING) && PSP_VERTEX_LIGHTING
    const bool applyPspVertexLightmap = canCompactTerrain && mesh.hasColor && mesh.hasBrightness &&
        mesh.brightnessOffset >= 0 && mesh.brightnessOffset + 4 <= mesh.stride;
#endif

    if (!out.empty() && (out.stride != capturedStride || out.primitive != outPrimitive ||
        out.positionShort != capturedPositionShort ||
        out.posOffset != capturedPosOffset ||
        out.hasTexture != mesh.hasTexture ||
        (mesh.hasTexture && out.texCoordOffset != capturedTexCoordOffset) ||
        out.hasColor != mesh.hasColor ||
        (mesh.hasColor && out.colorOffset != capturedColorOffset) ||
        out.hasNormals != capturedHasNormals ||
        (capturedHasNormals && out.normalOffset != capturedNormalOffset) ||
        out.hasBrightness != capturedHasBrightness ||
        (capturedHasBrightness && out.brightnessOffset != capturedBrightnessOffset)))
        return false;
    if (out.empty()) {
        out.stride = capturedStride; out.primitive = outPrimitive; out.positionShort = capturedPositionShort;
        out.posOffset = capturedPosOffset;
        out.hasTexture = mesh.hasTexture; out.texCoordOffset = capturedTexCoordOffset;
        out.hasColor = mesh.hasColor; out.colorOffset = capturedColorOffset;
        out.hasNormals = capturedHasNormals; out.normalOffset = capturedNormalOffset;
        out.hasBrightness = capturedHasBrightness; out.brightnessOffset = capturedBrightnessOffset;
    }
    const unsigned char* src = static_cast<const unsigned char*>(mesh.data) + (size_t)mesh.first * mesh.stride;
    const size_t oldBytes = out.raw.size() * sizeof(std::int32_t);
    const size_t bytes = (size_t)outVertexCount * capturedStride;
    out.raw.resize((oldBytes + bytes + 3u) / 4u);
    unsigned char* dst = reinterpret_cast<unsigned char*>(out.raw.data()) + oldBytes;
    if (canCompactTerrain)
    {
        auto writePackedVertex = [&](const unsigned char* sourceVertex, unsigned char* destinationVertex)
        {
            int offset = 0;
            if (mesh.hasTexture)
            {
                std::memcpy(destinationVertex + offset, sourceVertex + mesh.texCoordOffset, 8);
                offset += 8;
            }
            if (mesh.hasColor)
            {
                std::memcpy(destinationVertex + offset, sourceVertex + mesh.colorOffset, 4);
#if PLATFORM_PSP && defined(PSP_VERTEX_LIGHTING) && PSP_VERTEX_LIGHTING
                if (applyPspVertexLightmap)
                {
                    std::uint32_t packedBrightness = 0;
                    std::memcpy(&packedBrightness, sourceVertex + mesh.brightnessOffset,
                                sizeof(packedBrightness));
                    PspVertexLighting::apply(destinationVertex + offset, packedBrightness,
                                             s_pspVertexLightmap.data());
                }
#endif
                offset += 4;
            }
            std::memcpy(destinationVertex + offset, sourceVertex + mesh.posOffset, 12);
        };

        if (expandQuadsToTriangles)
        {
            const int quadCount = mesh.count / 4;
            if (mesh.hasTexture && mesh.hasColor && mesh.texCoordOffset == 12 && mesh.colorOffset == 20 && mesh.posOffset == 0 && capturedStride == 24
#if PLATFORM_PSP && defined(PSP_VERTEX_LIGHTING) && PSP_VERTEX_LIGHTING
                && (!applyPspVertexLightmap || mesh.brightnessOffset == 28)
#endif
                )
            {
                const std::uint32_t* s32 = reinterpret_cast<const std::uint32_t*>(src);
                std::uint32_t* d32 = reinterpret_cast<std::uint32_t*>(dst);
#if PLATFORM_PSP && defined(PSP_VERTEX_LIGHTING) && PSP_VERTEX_LIGHTING
                const bool hasFastBrightness = applyPspVertexLightmap && mesh.brightnessOffset == 28;
                const std::uint32_t* lightmap = s_pspVertexLightmap.data();
                auto copyVert = [hasFastBrightness, lightmap](const std::uint32_t* sv, std::uint32_t* dv)
                {
                    std::uint32_t color = sv[5];
                    if (hasFastBrightness)
                    {
                        PspVertexLighting::apply(
                            reinterpret_cast<std::uint8_t*>(&color), sv[7], lightmap);
                    }
                    dv[0] = sv[3]; // u
                    dv[1] = sv[4]; // v
                    dv[2] = color; // color
                    dv[3] = sv[0]; // x
                    dv[4] = sv[1]; // y
                    dv[5] = sv[2]; // z
                };
#else
                auto copyVert = [](const std::uint32_t* sv, std::uint32_t* dv)
                {
                    dv[0] = sv[3]; // u
                    dv[1] = sv[4]; // v
                    dv[2] = sv[5]; // color
                    dv[3] = sv[0]; // x
                    dv[4] = sv[1]; // y
                    dv[5] = sv[2]; // z
                };
#endif
                for (int q = 0; q < quadCount; ++q)
                {
                    const std::uint32_t* v0 = s32 + (size_t)(q * 4) * 8;
                    const std::uint32_t* v1 = v0 + 8;
                    const std::uint32_t* v2 = v0 + 16;
                    const std::uint32_t* v3 = v0 + 24;
                    std::uint32_t* outV = d32 + (size_t)(q * 6) * 6;
                    copyVert(v0, outV + 0);
                    copyVert(v1, outV + 6);
                    copyVert(v2, outV + 12);
                    copyVert(v0, outV + 18);
                    copyVert(v2, outV + 24);
                    copyVert(v3, outV + 30);
                }
            }
            else
            {
                static constexpr int kQuadToTriIdx[6] = { 0, 1, 2, 0, 2, 3 };
                for (int q = 0; q < quadCount; ++q)
                {
                    const unsigned char* quadSrc = src + (size_t)(q * 4) * mesh.stride;
                    unsigned char* quadDst = dst + (size_t)(q * 6) * capturedStride;
                    for (int t = 0; t < 6; ++t)
                    {
                        writePackedVertex(
                            quadSrc + (size_t)kQuadToTriIdx[t] * mesh.stride,
                            quadDst + (size_t)t * capturedStride);
                    }
                }
            }
        }
        else
        {
            for (int vertex = 0; vertex < mesh.count; ++vertex)
            {
                writePackedVertex(
                    src + (size_t)vertex * mesh.stride,
                    dst + (size_t)vertex * capturedStride);
            }
        }
    }
    else
    {
        std::memcpy(dst, src, bytes);
    }
    out.vertexCount += outVertexCount;
#if PLATFORM_PSP
    if (canCompactTerrain && out.vertexCount > 0)
        pspUploadCapturedMeshVbo(out);
#endif
    return true;
}
bool renderCaptureInterleaved(const RenderInterleavedMesh& mesh, RenderCapturedMesh& out, bool append)
{
    return renderCaptureInterleavedImpl(mesh, out, append, false);
}

bool renderDrawInterleaved(const RenderInterleavedMesh& mesh)
{
    #if PLATFORM_PSP
        if ((mesh.data == nullptr && mesh.vboId == 0) || mesh.stride <= 0 || mesh.count <= 0)
            return false;
    #else
        if (mesh.data == nullptr || mesh.stride <= 0 || mesh.count <= 0)
            return false;
    #endif

#if PLATFORM_PSP
    if (s_pspCurrentRecordingList > 0)
    {
        if (static_cast<std::size_t>(s_pspCurrentRecordingList) >= s_pspLists.size())
            s_pspLists.resize(s_pspCurrentRecordingList + 1);

        RenderCapturedMesh captured;
        const bool compactTerrain =
            s_pspLists[s_pspCurrentRecordingList].compactTerrainMeshes;
        if (mesh.data == nullptr)
            return false;
        if (!renderCaptureInterleavedImpl(mesh, captured, false, compactTerrain))
            return false;

        std::uint32_t meshIdx = static_cast<std::uint32_t>(s_pspLists[s_pspCurrentRecordingList].meshes.size());
        s_pspLists[s_pspCurrentRecordingList].meshes.push_back(std::move(captured));

        PspDisplayCmd cmd;
        cmd.type = PspDisplayCmdType::DrawCaptured;
        cmd.data.meshIndex = meshIdx;
        s_pspLists[s_pspCurrentRecordingList].commands.push_back(cmd);
        return true;
    }

    if (s_pspMeshBatchActive)
    {
        PspVboProcs& procs = pspVboProcs();
        const bool canUseVbo = (mesh.vboId != 0u && procs.bindBuffer != nullptr);
        if (!canUseVbo && mesh.data == nullptr)
            return false;

        const std::uint32_t targetVbo = canUseVbo ? mesh.vboId : 0u;
        if (s_pspMeshBatchBoundVbo != targetVbo)
        {
            if (procs.bindBuffer != nullptr)
                procs.bindBuffer(GL_ARRAY_BUFFER_ARB, static_cast<GLuint>(targetVbo));
            s_pspMeshBatchBoundVbo = targetVbo;
        }
        auto pointerForOffset = [&](int offset) -> const void*
        {
            if (canUseVbo)
                return reinterpret_cast<const void*>(static_cast<std::uintptr_t>(offset));
            return reinterpret_cast<const unsigned char*>(mesh.data) + offset;
        };

        if (mesh.hasTexture)
        {
            glTexCoordPointer(2, GL_FLOAT, mesh.stride, pointerForOffset(mesh.texCoordOffset));
            if (!s_pspMeshBatchTextureEnabled)
            {
                glEnableClientState(GL_TEXTURE_COORD_ARRAY);
                s_pspMeshBatchTextureEnabled = true;
            }
        }
        else if (s_pspMeshBatchTextureEnabled)
        {
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
            s_pspMeshBatchTextureEnabled = false;
        }

        // Terrain replay runs with fixed-function lighting disabled.
        if (mesh.hasColor)
        {
            glColorPointer(4, GL_UNSIGNED_BYTE, mesh.stride, pointerForOffset(mesh.colorOffset));
            if (!s_pspMeshBatchColorEnabled)
            {
                glEnableClientState(GL_COLOR_ARRAY);
                s_pspMeshBatchColorEnabled = true;
            }
        }
        else if (s_pspMeshBatchColorEnabled)
        {
            glDisableClientState(GL_COLOR_ARRAY);
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            s_pspMeshBatchColorEnabled = false;
        }

        glVertexPointer(3, mesh.positionShort ? GL_SHORT : GL_FLOAT, mesh.stride, pointerForOffset(mesh.posOffset));
        if (!s_pspMeshBatchVertexEnabled)
        {
            glEnableClientState(GL_VERTEX_ARRAY);
            s_pspMeshBatchVertexEnabled = true;
        }
        glDrawArrays(static_cast<GLenum>(renderPrimitiveValue(mesh.primitive)), mesh.first, mesh.count);
        return true;
    }
    if (mesh.data == nullptr)
        return false;
#endif

    auto pointerForOffset = [&](int offset) -> const void*
    {
        return reinterpret_cast<const unsigned char*>(mesh.data) + offset;
    };

#if PLATFORM_PSP
    if (s_pspMeshBatchActive)
    {
        // renderCallDisplayLists() already activated GL_TEXTURE0_ARB once for the batch.
        if (mesh.hasTexture)
        {
            glTexCoordPointer(2, GL_FLOAT, mesh.stride, pointerForOffset(mesh.texCoordOffset));
            if (!s_pspMeshBatchTextureEnabled)
            {
                glEnableClientState(GL_TEXTURE_COORD_ARRAY);
                s_pspMeshBatchTextureEnabled = true;
            }
        }
        else if (s_pspMeshBatchTextureEnabled)
        {
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
            s_pspMeshBatchTextureEnabled = false;
        }

        if (mesh.hasColor)
     {
         glColorPointer(4, GL_UNSIGNED_BYTE, mesh.stride, pointerForOffset(mesh.colorOffset));
         if (!s_pspMeshBatchColorEnabled)
         {
             glEnableClientState(GL_COLOR_ARRAY);
             s_pspMeshBatchColorEnabled = true;
         }
     }
     else if (s_pspMeshBatchColorEnabled)
     {
         glDisableClientState(GL_COLOR_ARRAY);
         glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
         s_pspMeshBatchColorEnabled = false;
     }

        if (mesh.hasNormals)
        {
            glNormalPointer(GL_BYTE, mesh.stride, pointerForOffset(mesh.normalOffset));
            glEnableClientState(GL_NORMAL_ARRAY);
        }

        glVertexPointer(3, mesh.positionShort ? GL_SHORT : GL_FLOAT, mesh.stride, pointerForOffset(mesh.posOffset));
        if (!s_pspMeshBatchVertexEnabled)
        {
            glEnableClientState(GL_VERTEX_ARRAY);
            s_pspMeshBatchVertexEnabled = true;
        }
        glDrawArrays(static_cast<GLenum>(renderPrimitiveValue(mesh.primitive)), mesh.first, mesh.count);

        if (mesh.hasNormals)
            glDisableClientState(GL_NORMAL_ARRAY);
        return true;
    }
#endif
    clientActiveTextureCompat(GL_TEXTURE0_ARB);
    if (mesh.hasTexture)
    {
        glTexCoordPointer(2, GL_FLOAT, mesh.stride, pointerForOffset(mesh.texCoordOffset));
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    }
#if !PLATFORM_PSP
    if (mesh.hasBrightness)
    {
        clientActiveTextureCompat(GL_TEXTURE1_ARB);
        glTexCoordPointer(2, GL_SHORT, mesh.stride, pointerForOffset(mesh.brightnessOffset));
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        clientActiveTextureCompat(GL_TEXTURE0_ARB);
    }
#endif
    if (mesh.hasColor)
    {
        glColorPointer(4, GL_UNSIGNED_BYTE, mesh.stride, pointerForOffset(mesh.colorOffset));
        glEnableClientState(GL_COLOR_ARRAY);
    }
    else
    {
        glDisableClientState(GL_COLOR_ARRAY);
    }
    if (mesh.hasNormals)
    {
        glNormalPointer(GL_BYTE, mesh.stride, pointerForOffset(mesh.normalOffset));
        glEnableClientState(GL_NORMAL_ARRAY);
    }

    glVertexPointer(3, mesh.positionShort ? GL_SHORT : GL_FLOAT, mesh.stride, pointerForOffset(mesh.posOffset));
    glEnableClientState(GL_VERTEX_ARRAY);
#if PLATFORM_PSP && MC_LOG_LEVEL >= 1
    const std::uint64_t pspDraw0 = PlatformCompat::getMonotonicMicros();
#endif
    glDrawArrays(static_cast<GLenum>(renderPrimitiveValue(mesh.primitive)), mesh.first, mesh.count);
#if PLATFORM_PSP && MC_LOG_LEVEL >= 1
    const std::uint64_t pspDrawUs = PlatformCompat::getMonotonicMicros() - pspDraw0;
    if (g_pspInMobModelRender && pspDrawUs >= 50ULL)
    {
        static unsigned int s_drawProfLogs = 0;
        if (++s_drawProfLogs <= 15u)
        {
            MC_LOG_INFO("psp.draw_prof", "us=%llu cnt=%d stride=%d prim=%d tex=%d col=%d nrm=%d short=%d",
                static_cast<unsigned long long>(pspDrawUs),
                mesh.count, mesh.stride, static_cast<int>(mesh.primitive),
                mesh.hasTexture ? 1 : 0, mesh.hasColor ? 1 : 0,
                mesh.hasNormals ? 1 : 0, mesh.positionShort ? 1 : 0);
        }
    }
#endif
    glDisableClientState(GL_VERTEX_ARRAY);

    if (mesh.hasTexture)
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
#if !PLATFORM_PSP
    if (mesh.hasBrightness)
    {
        clientActiveTextureCompat(GL_TEXTURE1_ARB);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        clientActiveTextureCompat(GL_TEXTURE0_ARB);
    }
#endif
    if (mesh.hasColor)
    {
        glDisableClientState(GL_COLOR_ARRAY);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    }
    if (mesh.hasNormals)
        glDisableClientState(GL_NORMAL_ARRAY);

    return true;
}

bool renderDrawCaptured(const RenderCapturedMesh& mesh)
{
    if (mesh.empty()) return false;
#if PLATFORM_PSP
    if (s_pspMeshBatchActive)
    {
        ++s_pspTerrainDrawCalls;
        s_pspTerrainVertices += mesh.vertexCount;
    }
#endif
    RenderInterleavedMesh view;
    view.data = mesh.raw.data(); view.stride = mesh.stride; view.count = mesh.vertexCount;
    view.primitive = mesh.primitive; view.positionShort = mesh.positionShort; view.posOffset = mesh.posOffset;
#if PLATFORM_PSP
    view.vboId = mesh.vboId;
#endif
    view.hasTexture = mesh.hasTexture; view.texCoordOffset = mesh.texCoordOffset;
    view.hasColor = mesh.hasColor; view.colorOffset = mesh.colorOffset;
    view.hasNormals = mesh.hasNormals; view.normalOffset = mesh.normalOffset;
    view.hasBrightness = mesh.hasBrightness; view.brightnessOffset = mesh.brightnessOffset;
    return renderDrawInterleaved(view);
}

int renderGenerateDisplayLists(int count)
{
#if PLATFORM_PSP
    if (count <= 0) return 0;
    if (s_pspLists.empty())
    {
        s_pspLists.resize(1); // 0 is invalid / null
    }
    // Try to find a contiguous block of 'count' inactive slots in s_pspLists
    int run = 0;
    int runStart = 0;
    for (std::size_t i = 1; i < s_pspLists.size(); ++i)
    {
        if (!s_pspLists[i].inUse && !s_pspLists[i].reservedForStaging)
        {
            if (run == 0) runStart = static_cast<int>(i);
            run++;
            if (run == count)
            {
                for (int j = 0; j < count; ++j)
                {
                    s_pspLists[runStart + j].clear();
                    s_pspLists[runStart + j].inUse = true;
                }
                return runStart;
            }
        }
        else
        {
            run = 0;
        }
    }
    int base = static_cast<int>(s_pspLists.size());
    s_pspLists.resize(base + count);
    for (int j = 0; j < count; ++j)
    {
        s_pspLists[base + j].clear();
        s_pspLists[base + j].inUse = true;
    }
    return base;
#else
    return static_cast<int>(glGenLists(static_cast<GLsizei>(count)));
#endif
}

void renderDeleteDisplayLists(int first, int count)
{
#if PLATFORM_PSP
    if (first <= 0 || count <= 0) return;
    int end = first + count;
    if (static_cast<std::size_t>(end) > s_pspLists.size())
        end = static_cast<int>(s_pspLists.size());
    for (int i = first; i < end; ++i)
    {
        if (!s_pspLists[i].reservedForStaging)
            s_pspLists[i].clear();
    }
#else
    glDeleteLists(static_cast<GLuint>(first), static_cast<GLsizei>(count));
#endif
}

 #if PLATFORM_PSP
static void renderBeginPspDisplayList(int list, bool compactTerrainMeshes)
{
    if (list <= 0) return;
    if (static_cast<std::size_t>(list) >= s_pspLists.size())
    {
        s_pspLists.resize(list + 1);
    }
    s_pspLists[list].resetForRecord();
    s_pspLists[list].inUse = true;
    s_pspLists[list].compactTerrainMeshes = compactTerrainMeshes;
    s_pspCurrentRecordingList = list;
}
#endif

void renderBeginDisplayList(int list)
{
#if PLATFORM_PSP
    renderBeginPspDisplayList(list, false);
#else
    glNewList(static_cast<GLuint>(list), GL_COMPILE);
#endif
}

#if PLATFORM_PSP
void renderBeginTerrainDisplayList(int list)
{
    renderBeginPspDisplayList(list, true);
}

void renderResumeTerrainDisplayList(int list)
{
    if (list <= 0 || static_cast<std::size_t>(list) >= s_pspLists.size()) return;
    s_pspCurrentRecordingList = list;
}

static int ensurePspTerrainStagingListId(int pass)
{
    const int idx = (pass != 0) ? 1 : 0;
    if (s_pspTerrainStagingListIds[idx] <= 0)
    {
        if (s_pspLists.empty())
            s_pspLists.resize(1); // 0 is invalid / null
        s_pspTerrainStagingListIds[idx] = static_cast<int>(s_pspLists.size());
        s_pspLists.emplace_back();
        s_pspLists.back().reservedForStaging = true;
    }
    return s_pspTerrainStagingListIds[idx];
}

static int acquirePspTerrainStagingListId(int pass, int dstList)
{
    if (dstList <= 0)
        return ensurePspTerrainStagingListId(pass);
    for (auto &slot : s_pspTerrainStagingSlots)
    {
        if (slot.dstList == dstList)
            return slot.listId;
    }
    for (auto &slot : s_pspTerrainStagingSlots)
    {
        if (slot.dstList == 0)
        {
            slot.dstList = dstList;
            return slot.listId;
        }
    }
    if (s_pspLists.empty())
        s_pspLists.resize(1); // 0 is invalid / null
    const int id = static_cast<int>(s_pspLists.size());
    s_pspLists.emplace_back();
    s_pspLists.back().reservedForStaging = true;
    s_pspTerrainStagingSlots.push_back({ dstList, id });
    return id;
}

void renderBeginTerrainStagingList(int pass, int dstList)
{
    const int id = acquirePspTerrainStagingListId(pass, dstList);
    renderBeginPspDisplayList(id, true);
}

void renderResumeTerrainStagingList(int pass, int dstList)
{
    const int id = acquirePspTerrainStagingListId(pass, dstList);
    s_pspCurrentRecordingList = id;
}

void renderCommitTerrainStagingList(int pass, int dstList)
{
    if (dstList <= 0) return;
    if (static_cast<std::size_t>(dstList) >= s_pspLists.size())
        s_pspLists.resize(dstList + 1);
    int id = 0;
    for (auto &slot : s_pspTerrainStagingSlots)
    {
        if (slot.dstList == dstList)
        {
            id = slot.listId;
            slot.dstList = 0;
            break;
        }
    }
    if (id <= 0)
        id = ensurePspTerrainStagingListId(pass);
#if MC_LOG_LEVEL >= 1
    if (s_pspLists[dstList].inUse && !s_pspLists[dstList].compactTerrainMeshes && !s_pspLists[dstList].meshes.empty())
    {
        static unsigned int s_dlOverwriteLogs = 0;
        if (++s_dlOverwriteLogs <= 8u)
        {
            MC_LOG_WARN("psp.dl_overwrite", "pass=%d dst=%d meshes=%zu",
                pass, dstList, s_pspLists[dstList].meshes.size());
        }
    }
#endif
    std::swap(s_pspLists[dstList], s_pspLists[id]);
    s_pspLists[dstList].reservedForStaging = false;
    s_pspLists[id].resetForRecord();
    s_pspLists[id].reservedForStaging = true;
}
#endif

void renderEndDisplayList()
{
#if PLATFORM_PSP
    s_pspCurrentRecordingList = 0;
#else
    glEndList();
#endif
}

#if PLATFORM_PSP
void renderSetSwapInterval(int interval)
{
    SDL_GL_SetSwapInterval(interval);
}
#endif

#if PLATFORM_PSP
void renderSetTerrainSectionTransform(float tx, float ty, float tz, float scale)
{
    if (s_pspCurrentRecordingList > 0)
    {
        PspDisplayCmd cmd;
        cmd.type = PspDisplayCmdType::LoadTerrainTransform;
        cmd.data.terrainTransform = { tx, ty, tz, scale };
        s_pspLists[s_pspCurrentRecordingList].commands.push_back(cmd);
        return;
    }
    glTranslatef(tx, ty, tz);
    glScalef(scale, scale, scale);
}
#endif

#if PLATFORM_PSP
    static GLuint s_pspMeshBatchBoundTexture = 0;
#endif

void renderCallDisplayList(int list)
{
#if PLATFORM_PSP
    if (list <= 0 || static_cast<std::size_t>(list) >= s_pspLists.size())
        return;

    if (s_pspCurrentRecordingList > 0)
    {
        PspDisplayCmd cmd;
        cmd.type = PspDisplayCmdType::CallList;
        cmd.data.integer = list;
        s_pspLists[s_pspCurrentRecordingList].commands.push_back(cmd);
        return;
    }

    const PspDisplayList& dl = s_pspLists[list];
    if (!dl.inUse)
        return;

    for (const PspDisplayCmd& cmd : dl.commands)
    {
        switch (cmd.type)
        {
            case PspDisplayCmdType::LoadTerrainTransform:
            {
                const float tx = cmd.data.terrainTransform.tx;
                const float ty = cmd.data.terrainTransform.ty;
                const float tz = cmd.data.terrainTransform.tz;
                const float s  = cmd.data.terrainTransform.scale;
                if (s_pspHasBaseModelView)
                {
                    float m[16];
                    if (s == 1.0f)
                    {
                        std::memcpy(m, s_pspBaseModelView, 12 * sizeof(float));
                    }
                    else
                    {
                        for (int c = 0; c < 3; ++c)
                        {
                            const int base = c * 4;
                            m[base + 0] = s_pspBaseModelView[base + 0] * s;
                            m[base + 1] = s_pspBaseModelView[base + 1] * s;
                            m[base + 2] = s_pspBaseModelView[base + 2] * s;
                            m[base + 3] = s_pspBaseModelView[base + 3] * s;
                        }
                    }
                    // Column 3: base * [tx, ty, tz, 1]^T
                    for (int r = 0; r < 4; ++r)
                    {
                        m[12 + r] = s_pspBaseModelView[0 + r] * tx
                                  + s_pspBaseModelView[4 + r] * ty
                                  + s_pspBaseModelView[8 + r] * tz
                                  + s_pspBaseModelView[12 + r];
                    }
                    glLoadMatrixf(m);
                }
                else
                {
                    glTranslatef(tx, ty, tz);
                    glScalef(s, s, s);
                }
                break;
            }
            case PspDisplayCmdType::DrawCaptured:
                if (cmd.data.meshIndex < dl.meshes.size())
                    renderDrawCaptured(dl.meshes[cmd.data.meshIndex]);
                break;
            case PspDisplayCmdType::PushMatrix:
                glPushMatrix();
                break;
            case PspDisplayCmdType::PopMatrix:
                glPopMatrix();
                break;
            case PspDisplayCmdType::Translate:
                glTranslatef(cmd.data.translate.x, cmd.data.translate.y, cmd.data.translate.z);
                break;
            case PspDisplayCmdType::Scale:
                glScalef(cmd.data.scale.x, cmd.data.scale.y, cmd.data.scale.z);
                break;
            case PspDisplayCmdType::Rotate:
                glRotatef(cmd.data.rotate.angle, cmd.data.rotate.x, cmd.data.rotate.y, cmd.data.rotate.z);
                break;
            case PspDisplayCmdType::Color4f:
                glColor4f(cmd.data.color.r, cmd.data.color.g, cmd.data.color.b, cmd.data.color.a);
                break;
            case PspDisplayCmdType::BindTexture:
            {
                const GLuint texId = static_cast<GLuint>(cmd.data.integer);
                if (!s_pspMeshBatchActive || s_pspMeshBatchBoundTexture != texId)
                {
                    glBindTexture(GL_TEXTURE_2D, texId);
                    s_pspMeshBatchBoundTexture = texId;
                }
                break;
            }
            case PspDisplayCmdType::CallList:
                renderCallDisplayList(cmd.data.integer);
                break;
        }
    }
#else
    glCallList(static_cast<GLuint>(list));
#endif
}

void renderCallDisplayLists(int count, const int* lists)
{
#if PLATFORM_PSP
    if (lists == nullptr || count <= 0) return;
    s_pspTerrainSectionLists += static_cast<std::uint64_t>(count);
    clientActiveTextureCompat(GL_TEXTURE0_ARB);
    s_pspMeshBatchBoundTexture = 0;
    s_pspMeshBatchBoundVbo = 0u;
    glGetFloatv(GL_MODELVIEW_MATRIX, s_pspBaseModelView);
    s_pspHasBaseModelView = true;
    s_pspMeshBatchActive = true;
    for (int i = 0; i < count; ++i)
    {
        renderCallDisplayList(lists[i]);
    }
    s_pspMeshBatchActive = false;
    if (s_pspMeshBatchBoundVbo != 0u)
    {
        PspVboProcs& procs = pspVboProcs();
        if (procs.bindBuffer != nullptr)
            procs.bindBuffer(GL_ARRAY_BUFFER_ARB, 0u);
        s_pspMeshBatchBoundVbo = 0u;
    }
    glLoadMatrixf(s_pspBaseModelView);
    s_pspHasBaseModelView = false;
    if (s_pspMeshBatchVertexEnabled)
    {
        glDisableClientState(GL_VERTEX_ARRAY);
        s_pspMeshBatchVertexEnabled = false;
    }
    if (s_pspMeshBatchTextureEnabled)
    {
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        s_pspMeshBatchTextureEnabled = false;
    }
    if (s_pspMeshBatchColorEnabled)
    {
        glDisableClientState(GL_COLOR_ARRAY);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        s_pspMeshBatchColorEnabled = false;
    }
    if (s_pspMeshBatchBoundVbo != 0u)
    {
        PspVboProcs& procs = pspVboProcs();
        if (procs.bindBuffer != nullptr)
            procs.bindBuffer(GL_ARRAY_BUFFER_ARB, 0);
        s_pspMeshBatchBoundVbo = 0u;
    }
#else
    glCallLists(static_cast<GLsizei>(count), GL_INT, lists);
#endif
}

#if PLATFORM_PSP
PspTerrainReplayStats renderGetPspTerrainReplayStats(bool reset)
{
    const PspTerrainReplayStats stats = {
        s_pspTerrainSectionLists,
        s_pspTerrainDrawCalls,
        s_pspTerrainVertices
    };
    if (reset)
    {
        s_pspTerrainSectionLists = 0;
        s_pspTerrainDrawCalls = 0;
        s_pspTerrainVertices = 0;
    }
    return stats;
}
#endif

