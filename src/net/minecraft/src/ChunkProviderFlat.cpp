#include "ChunkProviderFlat.h"

#include "BiomeGenBase.h"
#include "Block.h"
#include "BlockGrass.h"
#include "Chunk.h"
#include "MapGenVillage.h"
#include "World.h"
#include "WorldChunkManager.h"
#include "java/Arithmetic.h"

#include <algorithm>

ChunkProviderFlat::ChunkProviderFlat(World *world, long_t seed, bool structures,
	const std::vector<FlatWorldLayer> &flatLayers) :
	worldObj(world), random(seed), useStructures(structures),
	layers(isValidFlatWorldLayers(flatLayers) ? flatLayers : WorldGenOptions{}.flatLayers),
	villageGen(new MapGenVillage(1))
{
}

ChunkProviderFlat::~ChunkProviderFlat()
{
	delete villageGen;
}

void ChunkProviderFlat::generate(std::vector<byte_t> &blocks)
{
	const int_t height = (int_t)blocks.size() / 256;
	int_t layerY = 0;
	for (const FlatWorldLayer &layer : layers)
	{
		const int_t endY = std::min<int_t>(height, layerY + layer.thickness);
		for (int_t x = 0; x < 16; ++x)
		{
			for (int_t z = 0; z < 16; ++z)
			{
				for (int_t y = layerY; y < endY; ++y)
					blocks[static_cast<std::size_t>(x << 11 | z << 7 | y)] =
						static_cast<byte_t>(layer.blockId);
			}
		}
		layerY = endY;
		if (layerY >= height)
			break;
	}
}

Chunk *ChunkProviderFlat::prepareChunk(int_t x, int_t z)
{
	return provideChunk(x, z);
}

Chunk *ChunkProviderFlat::loadChunk(int_t x, int_t z)
{
	return provideChunk(x, z);
}

Chunk *ChunkProviderFlat::provideChunk(int_t x, int_t z)
{
	std::vector<byte_t> blocks(32768, 0);
	generate(blocks);
	return finishChunk(x, z, blocks);
}

void ChunkProviderFlat::generateAsyncChunkData(int_t, int_t, std::vector<byte_t> &data)
{
	data.assign(32768, 0);
	generate(data);
}

Chunk *ChunkProviderFlat::finishAsyncChunkData(int_t x, int_t z, std::vector<byte_t> &data)
{
	return finishChunk(x, z, data);
}

Chunk *ChunkProviderFlat::finishChunk(int_t x, int_t z, std::vector<byte_t> &blocks)
{
	if (useStructures)
		villageGen->generate(this, worldObj, x, z, blocks.data());

	Chunk *chunk = new Chunk(worldObj, blocks, x, z);
	std::vector<BiomeGenBase *> biomes;
	worldObj->getWorldChunkManager()->loadBlockGeneratorData(
		biomes, JavaArithmetic::intMul(x, 16), JavaArithmetic::intMul(z, 16), 16, 16);
	std::vector<byte_t> &biomeArray = chunk->getBiomeArray();
	for (std::size_t i = 0; i < biomeArray.size() && i < biomes.size(); ++i)
		biomeArray[i] = biomes[i] == nullptr ? 0 : (byte_t)biomes[i]->biomeID;

	chunk->generateSkylightMap();
	return chunk;
}

bool ChunkProviderFlat::chunkExists(int_t, int_t)
{
	return true;
}

void ChunkProviderFlat::populate(IChunkProvider *, int_t x, int_t z)
{
	random.setSeed(worldObj->getRandomSeed());
	const long_t oddX = JavaArithmetic::longAdd(JavaArithmetic::longMul(random.nextLong() / 2LL, 2LL), 1LL);
	const long_t oddZ = JavaArithmetic::longAdd(JavaArithmetic::longMul(random.nextLong() / 2LL, 2LL), 1LL);
	const long_t coordSeed = JavaArithmetic::longAdd(JavaArithmetic::longMul((long_t)x, oddX), JavaArithmetic::longMul((long_t)z, oddZ));
	random.setSeed(JavaArithmetic::longFromBits((ulong_t)coordSeed ^ (ulong_t)worldObj->getRandomSeed()));
	if (useStructures)
		villageGen->generateStructuresInChunk(worldObj, random, x, z);
}

bool ChunkProviderFlat::saveChunks(bool, IProgressUpdate *)
{
	return true;
}

bool ChunkProviderFlat::unload100OldestChunks()
{
	return false;
}

bool ChunkProviderFlat::canSave()
{
	return true;
}

jstring ChunkProviderFlat::makeString()
{
	return "FlatLevelSource";
}

std::vector<SpawnListEntry> *ChunkProviderFlat::getPossibleCreatures(const EnumCreatureType &type, int_t x, int_t, int_t z)
{
	BiomeGenBase *biome = worldObj->getBiomeGenForCoords(x, z);
	return biome == nullptr ? nullptr : biome->getSpawnableList(type);
}

ChunkPosition *ChunkProviderFlat::findClosestStructure(World *world, const jstring &name, int_t x, int_t y, int_t z)
{
	if (name == "Village" && useStructures && villageGen != nullptr)
		return villageGen->findNearestVillage(world, x, y, z, 8);
	return nullptr;
}
