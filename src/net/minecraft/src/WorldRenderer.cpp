#include "WorldRenderer.h"
#include "NewFeatures.h"
#include "XRayMode.h"
#include "java/Arithmetic.h"

#include "platform/RenderAPI.h"
#include "platform/RenderTerrainAPI.h"
#include "World.h"
#include "Config.h"
#include "ConnectedTextures.h"
#include "ICamera.h"
#include "Entity.h"
#include "MathHelper.h"
#include "Block.h"
#include "RenderBlocks.h"
#include "RenderItem.h"
#include "Tessellator.h"
#include "Chunk.h"
#include "ChunkCache.h"
#include "ExtendedBlockStorage.h"
#include "TileEntity.h"
#include "TileEntityRenderer.h"
#include "AxisAlignedBB.h"

#include <algorithm>
#include <cstdint>
#include <utility>

// Not PS2-only: PLATFORM_RENDERER_AABB_MARGIN is used unconditionally further
// down, and this header is the platform-neutral place it comes from (it only
// pulls in ps2/render/Ps2Tuning.h when PLATFORM_PS2 is set). It reached the PC build
// transitively via ChunkProvider.h, which is luck rather than design.
#include "platform/PlatformTuning.h"
#if PLATFORM_PS2
#include "ps2/diagnostics/Ps2OptimizationValidation.h"
#endif
#if PLATFORM_3DS
#include "Material.h"
#include <cmath>
#endif
#include "platform/PlatformCompat.h"
#include "platform/ExtendedProfiler.h"
#if PLATFORM_PSP
#include "platform/Profiler.h"
#include "java/System.h"
#endif
#if PLATFORM_PC_LEGACY
#include "pc/render/PcLegacyStaticTileEntityMesh.h"
#endif
#ifdef PS2_PLATFORM
#include "platform/RenderTerrainStaging.h"
#endif



int_t WorldRenderer::chunksUpdated = 0;


namespace
{
	static float rendererAabbMargin()
	{
#if defined(PS2_PLATFORM) || defined(WII_PLATFORM)
		// Consoles use a tuned conservative margin because their terrain clip paths
		// and fixed renderer grids differ from desktop Advanced OpenGL.
		return PLATFORM_RENDERER_AABB_MARGIN;
#else
		// OptiFine C6 uses the exact 16x16x16 section box for both frustum and
		// occlusion tests. A zero margin also makes Fancy Occlusion's "fully in
		// frustum" classification useful instead of inflating every section.
		return 0.0f;
#endif
	}
}

void WorldRenderer::eraseAllTileEntityRefs(std::vector<TileEntity *> *list, TileEntity *te)
{
	if (list == nullptr || te == nullptr)
		return;
	list->erase(std::remove(list->begin(), list->end(), te), list->end());
}

void WorldRenderer::pushUniqueTileEntityRef(std::vector<TileEntity *> *list, TileEntity *te)
{
	if (list == nullptr || te == nullptr)
		return;
	if (std::find(list->begin(), list->end(), te) == list->end())
		list->push_back(te);
}

WorldRenderer::WorldRenderer(World *world, std::vector<TileEntity *> *tileEntitiesIn, int_t posX, int_t posY, int_t posZ, int_t size, int_t glListId)
{
	worldObj      = world;
	tileEntities  = tileEntitiesIn;
	sizeWidth = sizeHeight = sizeDepth = size;
#if PLATFORM_PC || PLATFORM_3DS || PLATFORM_PSP
	glRenderList = glListId;
#else
	(void)glListId;
#endif
#ifdef WII_PLATFORM
	renderTerrainChunkHandlesCreate(terrainChunkHandles);
#endif
#ifdef WII_PLATFORM
	for (int_t p = 0; p < 2; ++p)
	{
		wiiBuildVertexCount[p] = 0;
		wiiBuildHasTexture[p] = false;
		wiiBuildHasColor[p] = false;
		wiiBuildDrew[p] = false;
		wiiPassNeedsAlphaTest[p] = true;
		wiiBuildNeedsAlphaTest[p] = false;
	}
	wiiBuildActive = false;
	wiiBuildSourceAvailability = 0u;
	wiiBuildSourceAvailabilityValid = false;
	wiiBuildPass = 0;
	wiiBuildCursor = 0;
	wiiBuildHasPass1 = false;
	wiiBuildChunkLit = false;
	wiiBuildDirtyDuringBuild = false;
	wiiStepDidWork = false;
#endif
	needsUpdate    = false;
	isChunkLit     = false;
#if PLATFORM_PC
	isWaitingOnOcclusionQuery = false;
#endif
	isVisible      = true;
	isInFrustum    = false;
#if PLATFORM_PC || PLATFORM_PS2 || PLATFORM_PSP
	isFullyInFrustum = false;
#endif
#if PLATFORM_PC_LEGACY
	pcLegacyBuildActive = false;
	pcLegacyBuildSourceAvailability = 0u;
	pcLegacyBuildSourceAvailabilityValid = false;
	pcLegacyBuildPass = 0;
	pcLegacyBuildCursor = 0;
	pcLegacyBuildHasPass1 = false;
	pcLegacyBuildChunkLit = false;
	pcLegacyStepDidWork = false;
	pcLegacyBuildDirtyDuringBuild = false;
	for (int_t face = 0; face < 6; ++face)
		pcLegacyPublishedVisibility[face] = 0x3f;
	pcLegacyCpuVisible = true;
#endif
#if PLATFORM_PC || PLATFORM_3DS
	isVisibleFromPosition = false;
	visibleFromX = 0.0;
	visibleFromY = 0.0;
	visibleFromZ = 0.0;
	needsOcclusionBoxUpdate = false;
	glOcclusionQuery = 0;
#endif
	chunkIndex     = 0;
	isInitialized  = false;
	_skipRenderPass[0] = false;
	_skipRenderPass[1] = false;
	rendererBoundingBox = nullptr;

	this->posX = -999;
	needsUpdate = false;
	setPosition(posX, posY, posZ);
	needsUpdate = false;
	queuedForUpdate = false;

#ifdef PS2_PLATFORM
	for (int_t p = 0; p < 2; ++p)
	{
		ps2VertexCount[p] = 0;
		ps2DrawMode[p] = 7;
		ps2HasTexture[p] = false;
		ps2HasColor[p] = false;
		ps2HasNormals[p] = false;
		ps2BuildVertexCount[p] = 0;
		ps2BuildDrawMode[p] = 7;
		ps2BuildHasTexture[p] = false;
		ps2BuildHasColor[p] = false;
		ps2BuildHasNormals[p] = false;
		ps2BuildDrew[p] = false;
	}
	ps2BuildActive = false;
	ps2BuildStagingSlot = RENDER_TERRAIN_STAGING_INVALID_SLOT;
	ps2BuildSourceAvailability = 0u;
	ps2BuildSourceAvailabilityValid = false;
	ps2MissingNeighbourMask = 0u;
	ps2BuildPass = 0;
	ps2BuildCursor = 0;
	ps2BuildGreedyFace = 0;
	ps2BuildGreedySlice = 0;
	ps2BuildHasPass1 = false;
	ps2BuildDirtyDuringBuild = false;
	ps2BuildOpaqueBits.fill(0);
	ps2BuildOpaqueCount = 0;
	for (int_t face = 0; face < 6; ++face)
		ps2PublishedVisibility[face] = 0x3f;
	ps2CpuVisible = true;
	ps2StepDidWork = false;
	renderTerrainCacheReset(ps2TerrainCache);
#endif
}

WorldRenderer::~WorldRenderer()
{
	cleanup();
#ifdef PS2_PLATFORM
	renderTerrainCacheDestroy(ps2TerrainCache);
#endif
}

void WorldRenderer::removeTileEntityRenderersFromGlobalList()
{
#if PLATFORM_PC_LEGACY
	pcLegacyStaticTileEntityClearOwner(this);
	pcLegacyStaticTileEntityRenderers.clear();
#endif
	// RenderGlobal::tileEntities is a non-owning render list.  A WorldRenderer is
	// the owner of the references it contributed to that list.  When the renderer
	// is recycled, disabled or destroyed, those references must be removed before
	// the world/chunk code can invalidate and delete the TileEntity objects.
	for (TileEntity *te : tileEntityRenderers)
		eraseAllTileEntityRefs(tileEntities, te);
	tileEntityRenderers.clear();
#ifdef PS2_PLATFORM
	ps2BuildTileEntityRenderers.clear();
#endif
#ifdef WII_PLATFORM
	wiiBuildTileEntityRenderers.clear();
#endif
}

void WorldRenderer::cleanup()
{
#ifdef WII_PLATFORM
	// Native GX handles are renderer-owned. Any compatibility list block was
	// allocated lazily by this renderer and is released below after contents are
	// detached from the active world position.
#else
	// Display lists and occlusion queries come from ranges owned by
	// RenderGlobal. Deleting individual entries frees names that are reused by
	// new WorldRenderers and may then collide with model or sky display lists.
#endif
	setDontDraw();

	// rendererBoundingBox is created with AxisAlignedBB::getBoundingBox(), which
	// returns a heap allocation. Repositioning a renderer used to overwrite this
	// pointer and leak one AABB every time chunks were recycled around the player.
	delete rendererBoundingBox;
	rendererBoundingBox = nullptr;

	worldObj = nullptr;
	queuedForUpdate = false;

#ifdef PS2_PLATFORM
	// Abandon any build in progress first: the staging pair is pool storage, so
	// it must go back rather than be freed with the renderer.
	ps2ResetBuildState();
	for (int_t p = 0; p < 2; ++p)
	{
		std::vector<int_t>().swap(ps2RawBuffer[p]);
		ps2VertexCount[p] = 0;
	}
	renderTerrainCacheRelease(ps2TerrainCache);
#endif

#ifdef WII_PLATFORM
	renderTerrainChunkHandlesDestroy(terrainChunkHandles);
#endif

#if PLATFORM_PC || PLATFORM_3DS || PLATFORM_PSP
	glRenderList = 0;
#endif
#if PLATFORM_PC
	glOcclusionQuery = 0;
#endif
}

void WorldRenderer::setPosition(int_t x, int_t y, int_t z)
{
	if (x == posX && y == posY && z == posZ)
		return;
#if PLATFORM_PSP
	pspLastBuildWindowId = 0;
#endif

	setDontDraw();
	posX = x;
	posY = y;
	posZ = z;
	posXPlus = x + sizeWidth  / 2;
	posYPlus = y + sizeHeight / 2;
	posZPlus = z + sizeDepth  / 2;
	posXClip = x & 0x3ff;
	posYClip = y;
	posZClip = z & 0x3ff;
	posXMinus = x - posXClip;
	posYMinus = y - posYClip;
	posZMinus = z - posZClip;

	// Desktop C6 tests the exact section bounds so Fancy Occlusion can classify
	// fully-contained chunks accurately. Console backends keep their tuned
	// conservative margin because their fixed grids and clip paths are different.
	const float f = rendererAabbMargin();
	if (rendererBoundingBox == nullptr)
	{
		rendererBoundingBox = AxisAlignedBB::getBoundingBox(
			(float)x - f, (float)y - f, (float)z - f,
			(float)(x + sizeWidth) + f, (float)(y + sizeHeight) + f, (float)(z + sizeDepth) + f);
	}
	else
	{
		rendererBoundingBox->setBounds(
			(float)x - f, (float)y - f, (float)z - f,
			(float)(x + sizeWidth) + f, (float)(y + sizeHeight) + f, (float)(z + sizeDepth) + f);
	}

	// OptiFine C6 defers rebuilding the occlusion AABB list until this section
	// actually rebuilds. Repositioning a renderer grid can touch hundreds of
	// sections at once; compiling a list for every moved section here creates a
	// large synchronous spike before any useful terrain work begins.
#if PLATFORM_PC || PLATFORM_3DS
	needsOcclusionBoxUpdate = true;
	isVisibleFromPosition = false;
#endif

	markDirty();
}

#if PLATFORM_PC || PLATFORM_3DS
void WorldRenderer::updateOcclusionBox()
{
	if (!needsOcclusionBoxUpdate)
		return;

	const float f = rendererAabbMargin();
	renderBeginDisplayList(glRenderList + 2);
	RenderItem::renderAABB(AxisAlignedBB::getBoundingBoxFromPool(
		(float)posXClip - f, (float)posYClip - f, (float)posZClip - f,
		(float)(posXClip + sizeWidth) + f, (float)(posYClip + sizeHeight) + f, (float)(posZClip + sizeDepth) + f));
	renderEndDisplayList();
	needsOcclusionBoxUpdate = false;
}
#endif

void WorldRenderer::updateInFrustrum(ICamera *icamera)
{
#if PLATFORM_PS2
	// PS2 needs the three-state result for its per-section clip fast path.
	const int cls = icamera->classifyBoundingBox(rendererBoundingBox);
	isInFrustum = (cls != 0);
	isFullyInFrustum = (cls == 2);
#elif PLATFORM_WII || PLATFORM_3DS || PLATFORM_PSP
	// GX has no occlusion queries, so the stronger fully-inside classification
	// is dead work here. A plain frustum test is the complete Wii contract.
	// The 3DS joins it: Fancy Occlusion's query pair is desktop GL, and
	// isFullyInFrustum is only declared for the two backends that read it.
	isInFrustum = icamera->isBoundingBoxInFrustum(rendererBoundingBox);
#else
	if (Config::isOcclusionFancy())
	{
		const int cls = icamera->classifyBoundingBox(rendererBoundingBox);
		isInFrustum = (cls != 0);
		isFullyInFrustum = (cls == 2);
	}
	else
	{
		isInFrustum = icamera->isBoundingBoxInFrustum(rendererBoundingBox);
		isFullyInFrustum = false;
	}
#endif
}




#if !defined(PS2_PLATFORM) && !defined(WII_PLATFORM) && !PLATFORM_PC_LEGACY
#if (PLATFORM_3DS || PLATFORM_PSP) && (PLATFORM_SKIP_ENCLOSED_OPAQUE_CUBES || PLATFORM_FAST_SIMPLE_CUBE_RENDER)
namespace
{
	// 3DS and PSP take the consoles' simple-cube fast path on the shared one-shot
	// mesher: the eligibility predicate is the same one the console render-info
	// tables compute (opaque + unit-bounds + pass 0 + default face culling,
	// solid normal-render block), cached per block id. The face mask then marks
	// which of the six neighbours is opaque through the ChunkCache fast reads.
	bool simpleOpaqueCubeBuilt = false;
	bool simpleOpaqueCube[Block::BLOCK_REGISTRY_SIZE];

	bool isUnitBounds(const Block *block)
	{
		constexpr float epsilon = 0.0000001f;
		return std::fabs(block->minX) <= epsilon && std::fabs(block->minY) <= epsilon &&
			std::fabs(block->minZ) <= epsilon && std::fabs(block->maxX - 1.0f) <= epsilon &&
			std::fabs(block->maxY - 1.0f) <= epsilon && std::fabs(block->maxZ - 1.0f) <= epsilon;
	}

	bool isSimpleOpaqueCube(int_t blockId)
	{
		if (!simpleOpaqueCubeBuilt)
		{
			simpleOpaqueCubeBuilt = true;
			for (int_t id = 0; id < Block::BLOCK_REGISTRY_SIZE; ++id)
			{
				Block *block = Block::blocksList[id];
				simpleOpaqueCube[id] = block != nullptr &&
					Block::opaqueCubeLookup[id] && Block::usesDefaultFaceCullingLookup[id] &&
					block->blockMaterial != nullptr && block->blockMaterial->getIsSolid() &&
					block->renderAsNormalBlock() && block->getRenderType() == 0 &&
					block->getRenderBlockPass() == 0 && isUnitBounds(block);
			}
		}
		return simpleOpaqueCube[blockId & (Block::BLOCK_REGISTRY_SIZE - 1)];
	}

	std::uint8_t exposedCubeFaceMask(ChunkCache &cache,
		const ExtendedBlockStorage *sectionStorage,
		int_t sectionX, int_t sectionY, int_t sectionZ,
		int_t x, int_t y, int_t z
#if PLATFORM_PSP
		, int_t storageIndex
#endif
	)
	{
#if PLATFORM_PSP
		if (sectionStorage != nullptr)
		{
			const int_t localX = x - sectionX;
			const int_t localY = y - sectionY;
			const int_t localZ = z - sectionZ;
			auto isOpaqueStorageNeighbor = [&](int_t neighborIndex)
			{
				const int_t neighborId =
					sectionStorage->getExtBlockIDAtStorageIndex(neighborIndex);
				return neighborId > 0 && neighborId < Block::BLOCK_REGISTRY_SIZE &&
					Block::opaqueCubeLookup[neighborId];
			};

			std::uint8_t exposedMask = 0;
			if (localY == 0
				? cache.isBlockOpaqueCube(x, y - 1, z)
				: isOpaqueStorageNeighbor(storageIndex - 256))
				exposedMask |= 1u << 0;
			if (localY == 15
				? cache.isBlockOpaqueCube(x, y + 1, z)
				: isOpaqueStorageNeighbor(storageIndex + 256))
				exposedMask |= 1u << 1;
			if (localZ == 0
				? cache.isBlockOpaqueCube(x, y, z - 1)
				: isOpaqueStorageNeighbor(storageIndex - 16))
				exposedMask |= 1u << 2;
			if (localZ == 15
				? cache.isBlockOpaqueCube(x, y, z + 1)
				: isOpaqueStorageNeighbor(storageIndex + 16))
				exposedMask |= 1u << 3;
			if (localX == 0
				? cache.isBlockOpaqueCube(x - 1, y, z)
				: isOpaqueStorageNeighbor(storageIndex - 1))
				exposedMask |= 1u << 4;
			if (localX == 15
				? cache.isBlockOpaqueCube(x + 1, y, z)
				: isOpaqueStorageNeighbor(storageIndex + 1))
				exposedMask |= 1u << 5;
			return static_cast<std::uint8_t>((~exposedMask) & 0x3fu);
		}
#endif

		auto isOpaqueNeighbor = [&](int_t nx, int_t ny, int_t nz)
		{
			return cache.isBlockOpaqueCube(nx, ny, nz);
		};

		std::uint8_t opaqueMask = 0;
		if (isOpaqueNeighbor(x, y - 1, z)) opaqueMask |= 1u << 0;
		if (isOpaqueNeighbor(x, y + 1, z)) opaqueMask |= 1u << 1;
		if (isOpaqueNeighbor(x, y, z - 1)) opaqueMask |= 1u << 2;
		if (isOpaqueNeighbor(x, y, z + 1)) opaqueMask |= 1u << 3;
		if (isOpaqueNeighbor(x - 1, y, z)) opaqueMask |= 1u << 4;
		if (isOpaqueNeighbor(x + 1, y, z)) opaqueMask |= 1u << 5;
		return static_cast<std::uint8_t>((~opaqueMask) & 0x3fu);
	}
}
#endif

void WorldRenderer::updateRenderer()
{
#if PLATFORM_PSP && MC_LOG_LEVEL >= 2
        static int_t s_dbgBuilds = 0;
        static int_t s_dbgVisits = 0, s_dbgAir = 0;
        static int_t s_dbgMaskCalls = 0, s_dbgMaskSample = 0;
        static int_t s_dbgSimpleCount = 0, s_dbgSimpleSample = 0;
        static int_t s_dbgNonSimpleCount = 0, s_dbgNonSimpleSample = 0;
        static long_t s_dbgMaskNs = 0, s_dbgSimpleNs = 0, s_dbgNonSimpleNs = 0;
        static long_t s_dbgLastLogMs = 0;
#endif
	if (!needsUpdate)
		return;
#if PLATFORM_PSP
	pspLastStepDidWork = false;
#if MC_LOG_LEVEL >= 1
	const long_t pspBuildStartNs = System::nanoTime();
#endif
	const auto recordPspBuild = [&](bool deferred)
	{
#if MC_LOG_LEVEL >= 1
		const long_t elapsedNs = System::nanoTime() - pspBuildStartNs;
		const std::uint64_t windowId = platformPspMeshProfileWindowId();
		const bool completed = pspLastStepDidWork;
		const bool repeated = completed && pspLastBuildWindowId == windowId;
		if (completed)
		{
			pspLastBuildWindowId = windowId;
			pspDeferCooldownFrames = 0;
		}
		else if (deferred && !urgentRebuild && pspDeferCooldownFrames < 30)
		{
			pspDeferCooldownFrames = 30;
		}
		platformProfilePspMeshBuild(elapsedNs, completed, deferred, repeated);
#if PLATFORM_PSP && MC_LOG_LEVEL >= 2
                {
                        ++s_dbgBuilds;
                        const long_t _dbgNow = System::currentTimeMillis();
                        if (s_dbgLastLogMs == 0) s_dbgLastLogMs = _dbgNow;
                        if (_dbgNow - s_dbgLastLogMs >= 10000L) {
                                MC_LOG_INFO("psp.mesh_dbg",
                                        "builds=%d visits=%d air=%d mask=%d(%.1fus) simple=%d(%.1fus) nonsimple=%d(%.1fus)\n",
                                        s_dbgBuilds, s_dbgVisits, s_dbgAir,
                                        s_dbgMaskCalls,
                                        s_dbgMaskSample ? (double)s_dbgMaskNs/1e3/s_dbgMaskSample : 0.0,
                                        s_dbgSimpleCount,
                                        s_dbgSimpleSample ? (double)s_dbgSimpleNs/1e3/s_dbgSimpleSample : 0.0,
                                        s_dbgNonSimpleCount,
                                        s_dbgNonSimpleSample ? (double)s_dbgNonSimpleNs/1e3/s_dbgNonSimpleSample : 0.0);
                                s_dbgBuilds = 0; s_dbgVisits = 0; s_dbgAir = 0;
                                s_dbgMaskCalls = 0; s_dbgMaskSample = 0; s_dbgMaskNs = 0;
                                s_dbgSimpleCount = 0; s_dbgSimpleSample = 0; s_dbgSimpleNs = 0;
                                s_dbgNonSimpleCount = 0; s_dbgNonSimpleSample = 0; s_dbgNonSimpleNs = 0;
                                s_dbgLastLogMs = _dbgNow;
                        }
                }
#endif
#else
		if (pspLastStepDidWork)
		{
			pspDeferCooldownFrames = 0;
		}
		else if (deferred && !urgentRebuild && pspDeferCooldownFrames < 30)
		{
			pspDeferCooldownFrames = 30;
		}
#endif
	};
#elif PLATFORM_3DS
	// See terrainStepDidWork: one call meshes one whole section, and the
	// RenderGlobal budget wants to know whether this call produced a rebuild.
	terrainStepDidWork = false;
#endif

#if PLATFORM_PC
	updateOcclusionBox();
	isVisibleFromPosition = false;
#endif


	// Vanilla ChunkCache synchronously requested every source chunk. This port's
	// shared ChunkCache deliberately treats missing chunks as air for pathfinding,
	// so the desktop renderer must restore that loading contract explicitly. A
	// provider that cannot supply the chunk yet (for example multiplayer) leaves
	// this renderer dirty and it will retry after the real column is published.
	{
		const int_t ccx0 = JavaArithmetic::intShr(posX - 1, 4);
		const int_t ccx1 = JavaArithmetic::intShr(posX + sizeWidth + 1, 4);
		const int_t ccz0 = JavaArithmetic::intShr(posZ - 1, 4);
		const int_t ccz1 = JavaArithmetic::intShr(posZ + sizeDepth + 1, 4);
		for (int_t ccx = ccx0; ccx <= ccx1; ++ccx)
		{
			for (int_t ccz = ccz0; ccz <= ccz1; ++ccz)
			{
				if (!worldObj->chunkExists(ccx, ccz))
				{
#if PLATFORM_PSP
					if (ccx == JavaArithmetic::intShr(posX, 4) && ccz == JavaArithmetic::intShr(posZ, 4))
					{
						recordPspBuild(true);
						return;
					}
					continue;
#else
					worldObj->getChunkFromChunkCoords(ccx, ccz);
					if (!worldObj->chunkExists(ccx, ccz))
					{
						return;
					}
#endif
				}
            }
        }
    }

        chunksUpdated++;

	int_t x0 = posX,             y0 = posY,              z0 = posZ;
	int_t x1 = posX + sizeWidth, y1 = posY + sizeHeight, z1 = posZ + sizeDepth;


	
	std::vector<TessellatorTextureMesh> stagedExtraTextureMeshes[2];
#if PLATFORM_PSP
	struct PspSectionStageBuffer
	{
		RenderCapturedMesh mainMesh[2];
		std::vector<TessellatorTextureMesh> extraMeshes[2];
		void clearPass(int p)
		{
			mainMesh[p] = RenderCapturedMesh();
			extraMeshes[p].clear();
		}
		void clearAll()
		{
			clearPass(0);
			clearPass(1);
		}
	};
	static std::vector<std::pair<const WorldRenderer *, PspSectionStageBuffer>> s_pspStageBuffers;
	auto findOrCreatePspStage = [](const WorldRenderer *wr) -> PspSectionStageBuffer &
	{
		for (auto &entry : s_pspStageBuffers)
		{
			if (entry.first == wr)
				return entry.second;
		}
		s_pspStageBuffers.emplace_back(wr, PspSectionStageBuffer());
		return s_pspStageBuffers.back().second;
	};
	PspSectionStageBuffer &pspStage = findOrCreatePspStage(this);
#endif
	#if PLATFORM_PSP
	// Keep the previously published passes visible until each replacement pass commits.
	#else
	for (int_t k1 = 0; k1 < 2; k1++)
		_skipRenderPass[k1] = true;
	#endif

	Chunk::isLit = false;

	// tileEntityRenderers still holds the old list here (reassigned at the end
	// of this function), so it doubles as the "old" side of the diff below —
	// no need to copy it into a set.
	std::vector<TileEntity *> pspBuildTileEntities;

#if PLATFORM_PSP
	// Empty vertical sections are common in the PSP's eight-section render
	// window. Their block storage already tracks occupancy, so avoid scanning
	// all 4096 cells just to discover there is no geometry to build.
	Chunk *sectionChunk = worldObj->getChunkFromChunkCoords(
		JavaArithmetic::intShr(posX, 4), JavaArithmetic::intShr(posZ, 4));
	const ExtendedBlockStorage *sectionStorage = sectionChunk != nullptr
		? sectionChunk->getBlockStorage(JavaArithmetic::intShr(posY, 4))
		: nullptr;
	if (sectionChunk != nullptr && (sectionStorage == nullptr || sectionStorage->getIsEmpty()))
	{
		for (TileEntity *te : tileEntityRenderers)
			eraseAllTileEntityRefs(tileEntities, te);
		tileEntityRenderers.clear();
		const bool pspDirtyDuringBuild = pspBuildDirtyDuringBuild;
		pspResetBuildState();
		_skipRenderPass[0] = true;
		_skipRenderPass[1] = true;
		isChunkLit = Chunk::isLit;
		isInitialized = true;
		pspLastStepDidWork = true;
		needsUpdate = pspDirtyDuringBuild;
		recordPspBuild(false);
		return;
	}
#endif

	int_t margin = 1;
	ChunkCache chunkcache(worldObj, x0 - margin, y0 - margin, z0 - margin,
	                                x1 + margin, y1 + margin, z1 + margin);

	RenderBlocks renderblocks(&chunkcache);

	Tessellator *tessellator = &Tessellator::instance;
#if PLATFORM_PSP
	const bool useDirectSectionBlockReads = sectionStorage != nullptr &&
		sizeWidth == 16 && sizeHeight == 16 && sizeDepth == 16 &&
		posX % 16 == 0 && posY % 16 == 0 && posZ % 16 == 0;
#if PLATFORM_PSP
        if (useDirectSectionBlockReads) {
	const bool pspStartingBuild = !pspBuildActive;
	if (pspStartingBuild) {
		pspBuildActive = true;
		pspBuildPass = 0;
		pspBuildY = y0;
		pspBuildZ = z0;
		pspBuildHasOtherPass = false;
		pspBuildDrewAnything[0] = false;
		pspBuildDrewAnything[1] = false;
		pspBuildListOpened[0] = false;
		pspBuildListOpened[1] = false;
		pspStage.clearAll();
		pspBuildTileEntities.clear();
	}
	if (pspStartingBuild) {
                // Build 4096-bit opaque bitset for the section (same idea as PS2's
                // ps2BuildOpaqueBits). Enclosed interior cubes skip the full
                // exposedCubeFaceMask + render path via a 6-bit test (~300 ns)
                // instead of paying 6 storage lookups + mask call (~10 us).
                for (int i = 0; i < 64; ++i) pspBuildOpaqueBits[i] = 0ULL;
                for (int idx = 0; idx < 4096; ++idx) {
                        const int_t bid = sectionStorage->getExtBlockIDAtStorageIndex(idx);
                        if (bid > 0 && bid < Block::BLOCK_REGISTRY_SIZE && Block::opaqueCubeLookup[bid]) {
                                pspBuildOpaqueBits[idx >> 6] |= (1ULL << (idx & 63));
                        }
                }
        }
	}
#endif
#endif

	#if PLATFORM_PSP && MC_LOG_LEVEL >= 1
        long_t pspSectionMeshNs = 0;
        long_t pspSectionUploadNs = 0;
        const long_t pspPassLoopStartNs = System::nanoTime();
        auto recordPspMeshSplit = [&](bool yielded) {
            const long_t pspLoopEndNs = System::nanoTime();
            const long_t pspTotalPassNs = pspLoopEndNs - pspPassLoopStartNs;
            if (pspTotalPassNs > pspSectionUploadNs)
                pspSectionMeshNs = pspTotalPassNs - pspSectionUploadNs;
            static long_t s_splitWinStartMs = 0;
            static long_t s_streamMeshNs = 0, s_streamUploadNs = 0;
            static long_t s_urgentMeshNs = 0, s_urgentUploadNs = 0;
            static int s_streamSlices = 0, s_urgentSlices = 0, s_yieldedSlices = 0;
            if (urgentRebuild) {
                s_urgentMeshNs += pspSectionMeshNs;
                s_urgentUploadNs += pspSectionUploadNs;
                ++s_urgentSlices;
            } else {
                s_streamMeshNs += pspSectionMeshNs;
                s_streamUploadNs += pspSectionUploadNs;
                ++s_streamSlices;
            }
            if (yielded)
                ++s_yieldedSlices;
            const long_t nowMs = System::currentTimeMillis();
            if (s_splitWinStartMs == 0)
                s_splitWinStartMs = nowMs;
            const long_t elapsedMs = nowMs - s_splitWinStartMs;
            if (elapsedMs >= 10000L) {
                MC_LOG_INFO("psp.mesh_split",
                    "elapsed_ms=%ld stream=%d(cpu=%ld,up=%ld) urgent=%d(cpu=%ld,up=%ld) yielded=%d\n",
                    static_cast<long>(elapsedMs),
                    s_streamSlices, static_cast<long>(s_streamMeshNs / 1000000L), static_cast<long>(s_streamUploadNs / 1000000L),
                    s_urgentSlices, static_cast<long>(s_urgentMeshNs / 1000000L), static_cast<long>(s_urgentUploadNs / 1000000L),
                    s_yieldedSlices);
                s_splitWinStartMs = nowMs;
                s_streamMeshNs = s_streamUploadNs = 0;
                s_urgentMeshNs = s_urgentUploadNs = 0;
                s_streamSlices = s_urgentSlices = s_yieldedSlices = 0;
            }
        };
        #endif
	const uint64_t pspSliceStartUs = PlatformCompat::getMonotonicMicros();
	const uint64_t pspSliceBudgetUs = urgentRebuild ? 14000ULL : 2000ULL;
	bool pspYieldedMidBuild = false;
	for (int_t pass = pspBuildPass; pass < 2; )
	{
		bool hasOtherPass = pspBuildHasOtherPass;
		bool drewAnything = pspBuildDrewAnything[pass];
		bool listOpen = false;

		const bool xrayActive = XRayMode::active();
		#if PLATFORM_PSP
		const ExtendedBlockStorage *pspDirectStorage = useDirectSectionBlockReads ? sectionStorage : nullptr;
		#endif
		for (int_t y = pspBuildY; y < y1; y++)
		{
#if PLATFORM_PSP
			const int_t sectionLayerIndex = (y - y0) << 8;
#endif
			for (int_t z = pspBuildZ; z < z1; z++)
			{
#if PLATFORM_PSP
			        const int_t sectionRowIndex = sectionLayerIndex | ((z - z0) << 4);
#endif
				for (int_t x = x0; x < x1; x++)
				{
#if PLATFORM_PSP
					const int_t storageIndex = sectionRowIndex + (x - x0);
					const int_t id = useDirectSectionBlockReads
						? sectionStorage->getExtBlockIDAtStorageIndex(storageIndex)
						: chunkcache.getBlockId(x, y, z);
#else
					int_t id = chunkcache.getBlockId(x, y, z);
#endif
					#if PLATFORM_PSP && MC_LOG_LEVEL >= 2
					s_dbgVisits++;
					#endif
					if (id <= 0) {
						#if PLATFORM_PSP && MC_LOG_LEVEL >= 2
						s_dbgAir++;
						#endif
						continue;
					}
					// X-Ray: skip every non-ore block, including tile entities.
					if (xrayActive && !XRayMode::isVisibleBlock(id))
						continue;

					// Collect tile-entity special renderers on pass 0
					if (pass == 0 && Block::isBlockContainer[id])
					{
						TileEntity *te = chunkcache.getBlockTileEntity(x, y, z);
						if (te != nullptr && TileEntityRenderer::instance.hasSpecialRenderer(te) &&
							std::find(pspBuildTileEntities.begin(), pspBuildTileEntities.end(), te) == pspBuildTileEntities.end())
							pspBuildTileEntities.push_back(te);
					}

#if PLATFORM_PSP && (PLATFORM_SKIP_ENCLOSED_OPAQUE_CUBES || PLATFORM_FAST_SIMPLE_CUBE_RENDER)
					// Fast-path enclosed opaque unit cubes before virtual getRenderBlockPass().
					const bool simpleCube = pass == 0 && isSimpleOpaqueCube(id);
					unsigned char exposedFaceMask = 0x3f;
					if (simpleCube)
					{
						#if 0 && PLATFORM_PSP && MC_LOG_LEVEL >= 2
						long_t _dbgMaskT0 = 0;
						if ((++s_dbgMaskCalls & 31) == 0) _dbgMaskT0 = System::nanoTime();
						#endif
						bool usedOpaqueBitMask = false;
						#if PLATFORM_PSP
						if (useDirectSectionBlockReads && storageIndex >= 0) {
							const int_t _lx = storageIndex & 0xF;
							const int_t _lz = (storageIndex >> 4) & 0xF;
							const int_t _ly = (storageIndex >> 8) & 0xF;
							if (_lx > 0 && _lx < 15 && _lz > 0 && _lz < 15 && _ly > 0 && _ly < 15) {
								const unsigned char occ =
								        static_cast<unsigned char>(((pspBuildOpaqueBits[(storageIndex - 256) >> 6] >> ((storageIndex - 256) & 63)) & 1ULL) << 0) |
								        static_cast<unsigned char>(((pspBuildOpaqueBits[(storageIndex + 256) >> 6] >> ((storageIndex + 256) & 63)) & 1ULL) << 1) |
								        static_cast<unsigned char>(((pspBuildOpaqueBits[(storageIndex - 16)  >> 6] >> ((storageIndex - 16)  & 63)) & 1ULL) << 2) |
								        static_cast<unsigned char>(((pspBuildOpaqueBits[(storageIndex + 16)  >> 6] >> ((storageIndex + 16)  & 63)) & 1ULL) << 3) |
								        static_cast<unsigned char>(((pspBuildOpaqueBits[(storageIndex - 1)   >> 6] >> ((storageIndex - 1)   & 63)) & 1ULL) << 4) |
								        static_cast<unsigned char>(((pspBuildOpaqueBits[(storageIndex + 1)   >> 6] >> ((storageIndex + 1)   & 63)) & 1ULL) << 5);
								exposedFaceMask = static_cast<unsigned char>((~occ) & 0x3fu);
								if (exposedFaceMask == 0)
									continue;
								usedOpaqueBitMask = true;
							}
						}
						#endif
						if (!usedOpaqueBitMask)
							exposedFaceMask = exposedCubeFaceMask(
								chunkcache,
								pspDirectStorage,
								x0, y0, z0,
								x, y, z,
								storageIndex
							);
						#if 0 && PLATFORM_PSP && MC_LOG_LEVEL >= 2
						if (_dbgMaskT0) { s_dbgMaskNs += System::nanoTime() - _dbgMaskT0; ++s_dbgMaskSample; }
						#endif
#if PLATFORM_SKIP_ENCLOSED_OPAQUE_CUBES
						if (exposedFaceMask == 0)
							continue;
#endif
					}

					Block *block = Block::blocksList[id];
					if (!simpleCube)
					{
						const int_t blockPass = block->getRenderBlockPass();
						if (blockPass != pass)
						{
							hasOtherPass = true;
							continue;
						}
					}
#else
					Block *block = Block::blocksList[id];
					int_t blockPass = block->getRenderBlockPass();

					if (blockPass != pass)
					{
						hasOtherPass = true;
						continue;
					}

#if (PLATFORM_3DS || PLATFORM_PSP) && (PLATFORM_SKIP_ENCLOSED_OPAQUE_CUBES || PLATFORM_FAST_SIMPLE_CUBE_RENDER)
					// The consoles' terrain fast path on the shared mesher:
					// pass-0 opaque unit cubes with all six neighbours opaque
					// emit nothing at all; the rest emit only exposed faces.
					const bool simpleCube = pass == 0 && isSimpleOpaqueCube(id);
					unsigned char exposedFaceMask = 0x3f;
					if (simpleCube)
					{
						exposedFaceMask = exposedCubeFaceMask(
							chunkcache,
							nullptr,
							x0, y0, z0,
							x, y, z
						);
#if PLATFORM_SKIP_ENCLOSED_OPAQUE_CUBES
						if (exposedFaceMask == 0)
							continue;
#endif
					}
#endif
#endif

					if (!listOpen)
					{
						listOpen = true;
#if !PLATFORM_PSP
					renderBeginDisplayList(glRenderList + pass);
					// The section list is self-contained on GL: it binds
					// the terrain atlas at record time, so the replay
					// samples it whatever the caller had bound. On the
					// 3DS the bind happens live at capture (the lightmap
					// update may have re-bound the only sampler in the
					// meantime -- see RenderAPI_CTR_3DS's unit notes), so
					// the recorded state carries the terrain too.
					renderBindTexture(ConnectedTextures::getTerrainTextureId());
					renderPushMatrix();
					renderTranslate((float)posXClip, (float)posYClip, (float)posZClip);
					// Slight scale to avoid z-fighting on chunk borders
					float f = 1.000001f;
					renderTranslate(-(float)sizeDepth / 2.0f, -(float)sizeHeight / 2.0f, -(float)sizeDepth / 2.0f);
					renderScale(f, f, f);
					renderTranslate( (float)sizeDepth / 2.0f,  (float)sizeHeight / 2.0f,  (float)sizeDepth / 2.0f);
#endif
						tessellator->startDrawingQuads();
						tessellator->setTranslationD(-(double)posX, -(double)posY, -(double)posZ);
					}

#if (PLATFORM_3DS || PLATFORM_PSP) && PLATFORM_FAST_SIMPLE_CUBE_RENDER
					if (simpleCube)
					{
					#if 0 && PLATFORM_PSP && MC_LOG_LEVEL >= 2
					if ((++s_dbgSimpleCount & 31) == 0) {
						const long_t _dbgT0 = System::nanoTime();
						drewAnything |= renderblocks.renderSimpleOpaqueCubeFast(block, x, y, z, exposedFaceMask);
						s_dbgSimpleNs += System::nanoTime() - _dbgT0;
						++s_dbgSimpleSample;
					} else
					#endif
						drewAnything |= renderblocks.renderSimpleOpaqueCubeFast(block, x, y, z, exposedFaceMask);
					}
					else
					{
					#if 0 && PLATFORM_PSP && MC_LOG_LEVEL >= 2
					if ((++s_dbgNonSimpleCount & 7) == 0) {
						const long_t _dbgT0 = System::nanoTime();
						drewAnything |= renderblocks.renderBlockByRenderType(block, x, y, z);
						s_dbgNonSimpleNs += System::nanoTime() - _dbgT0;
						++s_dbgNonSimpleSample;
					} else
					#endif
						drewAnything |= renderblocks.renderBlockByRenderType(block, x, y, z);
					}
#else
					drewAnything |= renderblocks.renderBlockByRenderType(block, x, y, z);
#endif
				}
#if PLATFORM_PSP
				if (!urgentRebuild && (z + 1 < z1) &&
				    (PlatformCompat::getMonotonicMicros() - pspSliceStartUs) >= pspSliceBudgetUs)
				{
					pspBuildY = y;
					pspBuildZ = z + 1;
					pspBuildPass = pass;
					pspBuildHasOtherPass = hasOtherPass;
					pspBuildDrewAnything[pass] = drewAnything;
					pspYieldedMidBuild = true;
					break;
				}
#endif
			}
#if PLATFORM_PSP
			if (pspYieldedMidBuild)
				break;
			pspBuildZ = z0;
			pspBuildY = y + 1;
			if (y + 1 < y1 && (PlatformCompat::getMonotonicMicros() - pspSliceStartUs) >= pspSliceBudgetUs)
			{
				pspBuildPass = pass;
				pspBuildHasOtherPass = hasOtherPass;
				pspBuildDrewAnything[pass] = drewAnything;
				pspYieldedMidBuild = true;
				break;
			}
#endif
		}

		if (listOpen)
		{
#if PLATFORM_PSP
			tessellator->captureTextureGroups(pspStage.extraMeshes[pass], true);
			(void)tessellator->capture(pspStage.mainMesh[pass], true);
			tessellator->setTranslationD(0.0, 0.0, 0.0);
#else
			tessellator->captureTextureGroups(stagedExtraTextureMeshes[pass]);
			tessellator->draw();
			for (const TessellatorTextureMesh &group : stagedExtraTextureMeshes[pass])
			{
				renderBindTexture(group.textureId);
				(void)renderDrawCaptured(group.mesh);
			}
			if (!stagedExtraTextureMeshes[pass].empty())
				renderBindTexture(ConnectedTextures::getTerrainTextureId());
			renderPopMatrix();
			renderEndDisplayList();
			tessellator->setTranslationD(0.0, 0.0, 0.0);
#endif
		}
		else
		{
			drewAnything = false;
		}

#if !PLATFORM_PSP
			if (drewAnything || !stagedExtraTextureMeshes[pass].empty())
		{
			_skipRenderPass[pass] = false;
		}
#endif

#if PLATFORM_PSP
		if (pspYieldedMidBuild)
                {
                        #if PLATFORM_PSP && MC_LOG_LEVEL >= 1
                        recordPspMeshSplit(true);
                        #endif
                        pspLastStepDidWork = true;
                        recordPspBuild(false);
                        return;
                }
		const bool hasMain = !pspStage.mainMesh[pass].empty();
		const bool hasExtra = !pspStage.extraMeshes[pass].empty();
		const bool passHasGeom = hasMain || hasExtra;
		if (passHasGeom)
		{
	#if PLATFORM_PSP && MC_LOG_LEVEL >= 1
			const long_t pspUploadStartNs = System::nanoTime();
			pspSectionMeshNs += pspUploadStartNs - pspPassLoopStartNs - pspSectionUploadNs;
	#endif
			renderBeginTerrainStagingList(pass, glRenderList + pass);
			renderBindTexture(ConnectedTextures::getTerrainTextureId());
			renderSetTerrainSectionTransform((float)posXClip, (float)posYClip, (float)posZClip, 1.0f);
			if (hasMain)
				(void)renderDrawCaptured(pspStage.mainMesh[pass]);
			for (const TessellatorTextureMesh &group : pspStage.extraMeshes[pass])
			{
				renderBindTexture(group.textureId);
				(void)renderDrawCaptured(group.mesh);
			}
			if (hasExtra)
				renderBindTexture(ConnectedTextures::getTerrainTextureId());
			renderEndDisplayList();
			renderCommitTerrainStagingList(pass, glRenderList + pass);
	#if PLATFORM_PSP && MC_LOG_LEVEL >= 1
			pspSectionUploadNs += System::nanoTime() - pspUploadStartNs;
	#endif
		}
		pspStage.clearPass(pass);
		pspBuildListOpened[pass] = false;
		_skipRenderPass[pass] = !passHasGeom;
		if (pass == 0 && !hasOtherPass)
			_skipRenderPass[1] = true;
		pspBuildY = y0;
		pspBuildZ = z0;
		pspBuildPass = pass + 1;
		pspBuildHasOtherPass = false;
#endif
		if (!hasOtherPass)
			break;

		pass++;
	}
	#if PLATFORM_PSP && MC_LOG_LEVEL >= 1
        recordPspMeshSplit(false);
        #endif


	// Propagate tile-entity changes to the global list (linear scans — see the
	// PS2 build path earlier in this file for why hash sets aren't worth it).
	// Added: in the rebuilt list but not the old one
	for (TileEntity *te : pspBuildTileEntities)
	{
		if (std::find(tileEntityRenderers.begin(), tileEntityRenderers.end(), te) == tileEntityRenderers.end())
			pushUniqueTileEntityRef(tileEntities, te);
	}
	// Removed: in the old list but not the rebuilt one
	for (TileEntity *te : tileEntityRenderers)
	{
		if (std::find(pspBuildTileEntities.begin(), pspBuildTileEntities.end(), te) == pspBuildTileEntities.end())
		{
			eraseAllTileEntityRefs(tileEntities, te);
		}
	}

#if PLATFORM_PSP
	const bool pspDirtyDuringBuild = pspBuildDirtyDuringBuild;
	pspLastStepDidWork = true;
	pspResetBuildState();
#endif
	isChunkLit  = Chunk::isLit;
	isInitialized = true;
	tileEntityRenderers = pspBuildTileEntities;
#if PLATFORM_PSP
	needsUpdate = pspDirtyDuringBuild;
#else
	needsUpdate = false;
#endif
#if PLATFORM_3DS
	terrainStepDidWork = true;
#endif
#if PLATFORM_PSP
	recordPspBuild(false);
#endif
}
#endif

#if PLATFORM_3DS
bool WorldRenderer::isTerrainBuildInProgress() const
{
	// The shared path meshes a whole section inside the single updateRenderer()
	// call the budget makes; there is never a partial build in flight between
	// frames, so the staging/deferred-build guards in RenderGlobal's scheduler
	// simply never fire here.
	return false;
}

bool WorldRenderer::lastTerrainBuildStepDidWork() const
{
	return terrainStepDidWork;
}
#endif

#if PLATFORM_PSP
static int_t s_pspMarkDirtyMinY = -1000000;

void WorldRenderer::markDirtyWithMinY(int_t editMinY)
{
	s_pspMarkDirtyMinY = editMinY;
	markDirty();
	s_pspMarkDirtyMinY = -1000000;
}
#endif

void WorldRenderer::markDirty()
{
#if PLATFORM_PSP
        const bool fromLighting = worldObj != nullptr && worldObj->isMarkingFromLighting();
        const bool immediateEdit = !fromLighting && worldObj != nullptr && worldObj->isMarkingFromImmediateEdit();
        if (!fromLighting)
                pspDeferCooldownFrames = 0;
        if (!hasPublishedTerrain() || immediateEdit)
        {
                pspLightingCoalesceFrames = 0;
        }
        else if (!needsUpdate && pspLightingCoalesceFrames <= 0)
        {
                pspLightingCoalesceFrames = 120;
        }
        if (pspBuildActive && immediateEdit)
        {
                if (pspBuildPass != 0 || s_pspMarkDirtyMinY < pspBuildY + 2)
                	pspBuildDirtyDuringBuild = true;
        }
#endif
#if PLATFORM_PC_LEGACY
#if PC_LEGACY_COALESCE_MESH_REBUILDS
	if (pcLegacyBuildActive)
	{
		const int_t chunkX = JavaArithmetic::intShr(posX, 4);
		const int_t chunkZ = JavaArithmetic::intShr(posZ, 4);
		if (worldObj != nullptr && worldObj->isChunkPopulationPendingForRendering(chunkX, chunkZ))
			pcLegacyBuildDirtyDuringBuild = true;
		else
			pcLegacyResetBuildState();
	}
#else
	pcLegacyResetBuildState();
#endif
#endif
#ifdef PS2_PLATFORM
#if PLATFORM_COALESCE_MESH_REBUILDS
	if (ps2BuildActive)
	{
		const int_t chunkX = JavaArithmetic::intShr(posX, 4);
		const int_t chunkZ = JavaArithmetic::intShr(posZ, 4);
		if (worldObj != nullptr && worldObj->isChunkPopulationPendingForRendering(chunkX, chunkZ))
		{
			ps2BuildDirtyDuringBuild = true;
#ifdef PS2_OPTIMIZATION_VALIDATION
			Ps2OptimizationValidation::meshDirtyCoalesced();
#endif
		}
		else
		{
#ifdef PS2_OPTIMIZATION_VALIDATION
			Ps2OptimizationValidation::meshDirtyRestarted();
#endif
#if MC_LOG_LEVEL > 2
			platformProfileMeshReset(PlatformMeshResetReason::DirtyRestart);
#endif
			ps2ResetBuildState();
		}
	}
#else
#ifdef PS2_OPTIMIZATION_VALIDATION
	if (ps2BuildActive)
		Ps2OptimizationValidation::meshDirtyRestarted();
#endif
#if MC_LOG_LEVEL > 2
	if (ps2BuildActive)
		platformProfileMeshReset(PlatformMeshResetReason::DirtyRestart);
#endif
	ps2ResetBuildState();
#endif
#endif
#ifdef WII_PLATFORM
#if PLATFORM_COALESCE_MESH_REBUILDS
	if (wiiBuildActive)
	{
		const int_t chunkX = JavaArithmetic::intShr(posX, 4);
		const int_t chunkZ = JavaArithmetic::intShr(posZ, 4);
		if (worldObj != nullptr && worldObj->isChunkPopulationPendingForRendering(chunkX, chunkZ))
			wiiBuildDirtyDuringBuild = true;
		else
		{
			wiiResetBuildState();
			renderTerrainChunkHandlesClearStaging(terrainChunkHandles);
		}
	}
#else
	wiiResetBuildState();
	renderTerrainChunkHandlesClearStaging(terrainChunkHandles);
#endif
#endif
#if PLATFORM_PSP
	platformProfilePspMeshDirty(needsUpdate);
#endif
	needsUpdate = true;
}

#if WII_PLATFORM || PS2_PLATFORM || PLATFORM_PC_LEGACY || PLATFORM_3DS || PLATFORM_PSP
void WorldRenderer::markDirtyFromLighting()
{
#if PLATFORM_COALESCE_MESH_REBUILDS
#if PLATFORM_PC_LEGACY
	if (pcLegacyBuildActive)
	{
		pcLegacyBuildDirtyDuringBuild = true;
		needsUpdate = true;
		return;
	}
#endif
#ifdef PS2_PLATFORM
	if (ps2BuildActive)
	{
		ps2BuildDirtyDuringBuild = true;
#ifdef PS2_OPTIMIZATION_VALIDATION
		Ps2OptimizationValidation::meshDirtyCoalesced();
#endif
		needsUpdate = true;
		return;
	}
#endif
#ifdef WII_PLATFORM
	if (wiiBuildActive)
	{
		wiiBuildDirtyDuringBuild = true;
		needsUpdate = true;
		return;
	}
#endif
#endif
	#if PLATFORM_PSP
	if (!hasPublishedTerrain())
		pspLightingCoalesceFrames = 0;
#if defined(PSP_VERTEX_LIGHTING) && PSP_VERTEX_LIGHTING
	// Keep the first rebuild deadline while propagation continues dirtying this mesh.
	else if (pspLightingCoalesceFrames >= 60 || !needsUpdate)
		pspLightingCoalesceFrames = PLATFORM_PSP_VERTEX_LIGHTING_SETTLE_FRAMES;
#else
	else if (pspLightingCoalesceFrames < 60 && !needsUpdate)
		pspLightingCoalesceFrames = 120;
#endif
#else
	if (pspLightingCoalesceFrames <= 0)
		pspLightingCoalesceFrames = 6;
#endif
    markDirty();
}
#endif
void WorldRenderer::setDontDraw()
{
	#if WII_PLATFORM || PS2_PLATFORM || PLATFORM_PC_LEGACY || PLATFORM_3DS || PLATFORM_PSP
	// Whatever edit marked this renderer urgent was at its old position.
	urgentRebuild = false;
#if PLATFORM_PSP
		pspLightingCoalesceFrames = 0;
		pspDeferCooldownFrames = 0;
	pspResetBuildState();
		#endif
#if PLATFORM_PC_LEGACY
	pcLegacyResetBuildState();
	for (int_t face = 0; face < 6; ++face)
		pcLegacyPublishedVisibility[face] = 0x3f;
	pcLegacyCpuVisible = true;
#endif
	removeTileEntityRenderersFromGlobalList();
#ifdef WII_PLATFORM
	// A renderer is about to be recycled for another world position. Keeping its
	// old, now invisible lists until the replacement can be built creates a
	// deadlock at the GX cap: no new list fits because stale lists own the cache,
	// yet no stale list is released because rebuilding is blocked. Release the
	// commands now while retaining the IDs for this renderer.
	releaseDisplayListsForCache();
	wiiResetBuildState();
	renderTerrainChunkHandlesClearStaging(terrainChunkHandles);
#else
	_skipRenderPass[0] = true;
	_skipRenderPass[1] = true;
#endif
#ifdef PS2_PLATFORM
	// clear(), NOT a swap-to-empty.
	//
	// This runs from setPosition(), i.e. every time the sliding renderer window
	// re-targets a section. On the 5x3x5 grid a horizontal chunk crossing can
	// recycle one 5x3 renderer plane at once.
	// Releasing the storage there and letting the rebuild grow it back by
	// doubling emitted a continuous stream of odd tens-of-KB malloc/free pairs,
	// which is the fragmentation this was supposed to avoid: measured
	// 2026-07-27, mallocFree sat at a steady ~4.5MB of free-but-unusable blocks
	// while the arena kept sbrk'ing (heap 0x01cd1000 -> 0x01f9b000) until
	// `free` hit 0 and the game hit Out of memory -- with mallocUsed itself only
	// up ~2MB over the same window. The memory was there; it was in the wrong
	// shaped holes.
	//
	// Normal capacities remain reusable because each slot keeps its vertical
	// band across repositions. Only an unusually large high-water allocation is
	// released here; that prevents one dense section from permanently inflating
	// the 75-renderer grid without returning to per-rebuild shrink/copy churn.
	// detachFromWorld() still releases every remaining allocation.
	// The staging pair is not cleared here: ps2ResetBuildState() below hands it
	// back to the pool, which empties it. Retention applies to the live buffers
	// this renderer owns, never to borrowed ones.
	for (int_t p = 0; p < 2; ++p)
	{
		const size_t retainedBytes = ps2RawBuffer[p].capacity() * sizeof(int_t);
		if (retainedBytes > PS2_MAX_RETAINED_RAW_MESH_BYTES)
			std::vector<int_t>().swap(ps2RawBuffer[p]);
		else
			ps2RawBuffer[p].clear();
	}

	if (renderTerrainCacheRamBytes(ps2TerrainCache) > PS2_MAX_RETAINED_PACKED_MESH_BYTES)
		renderTerrainCacheRelease(ps2TerrainCache);
	else
		renderTerrainCacheReset(ps2TerrainCache);
	ps2VertexCount[0] = 0;
	ps2VertexCount[1] = 0;
	ps2MissingNeighbourMask = 0u;
	for (int_t face = 0; face < 6; ++face)
		ps2PublishedVisibility[face] = 0x3f;
	ps2CpuVisible = true;
	// The face ranges describe a mesh that no longer exists. Leaving them valid
	// would let a repositioned renderer index into the next build's buffer with
	// the previous section's offsets.
#if MC_LOG_LEVEL > 2
	if (ps2BuildActive)
		platformProfileMeshReset(PlatformMeshResetReason::Recycle);
#endif
	ps2ResetBuildState();
#endif
	isInFrustum = false;
#if PLATFORM_PC || PLATFORM_PS2
	isFullyInFrustum = false;
#endif
#if PLATFORM_PC || PLATFORM_3DS
	isVisibleFromPosition = false;
#endif
	isInitialized = false;
#endif
}

void WorldRenderer::detachFromWorld()
{
	setDontDraw();
#ifdef PS2_PLATFORM
	// Leaving the world for good. setDontDraw() deliberately keeps the mesh
	// storage so a repositioned renderer can reuse it; here there is nothing
	// left to reuse it for, so hand it back. The staging pair was already
	// returned to the pool by setDontDraw()'s ps2ResetBuildState().
	std::vector<int_t>().swap(ps2RawBuffer[0]);
	std::vector<int_t>().swap(ps2RawBuffer[1]);
	renderTerrainCacheRelease(ps2TerrainCache);
#endif
	worldObj = nullptr;
}

#if PLATFORM_PC || PLATFORM_3DS
void WorldRenderer::callOcclusionQueryList()
{
	renderCallDisplayList(glRenderList + 2);
}
#endif

#if PLATFORM_PC || PLATFORM_PSP
int_t WorldRenderer::getGLCallListForPass(int_t pass)
{
	if (!isInFrustum)
		return -1;
	if (!_skipRenderPass[pass])
		return glRenderList + pass;
	return -1;
}
#endif


bool WorldRenderer::skipAllRenderPasses()
{
	if (!isInitialized)
		return false;
	return _skipRenderPass[0] && _skipRenderPass[1];
}

bool WorldRenderer::skipRenderPass(int_t pass)
{
	if (pass < 0 || pass > 1)
		return true;
	return _skipRenderPass[pass];
}

// Narrow first, subtract second. The result only ever ranks renderers (the
// EntitySorter comparator, the mesh-budget sort) or meets a 256.0f threshold,
// and it is already returned as a float, so the double subtraction bought
// nothing -- while costing three libgcc calls per axis on a CPU with no double
// FPU, several hundred times per frame from inside a sort comparator.

float WorldRenderer::distanceToEntitySquared(Entity *entity)
{
	if (entity == nullptr)
		return 0.0f;
	float dx = (float)entity->posX - (float)posXPlus;
	float dy = (float)entity->posY - (float)posYPlus;
	float dz = (float)entity->posZ - (float)posZPlus;
	return dx * dx + dy * dy + dz * dz;
}
