#pragma once

#include <vector>

#include "java/Type.h"
#include "platform/PlatformTuning.h"

struct FlatWorldLayer
{
	int_t blockId;
	int_t thickness;
};

struct WorldGenOptions
{
	bool basicBiomeGeneration = PLATFORM_FAST_BIOME_SOURCE != 0 && !PLATFORM_PSP;
	bool generateRavines = PLATFORM_SKIP_RAVINE_GENERATION == 0;
	bool generateLakes = PLATFORM_POPULATE_LAKES > 0;
	bool smallerBiomeRegions = false;
	std::vector<FlatWorldLayer> flatLayers{{7, 1}, {3, 2}, {2, 1}};
};

inline bool isValidFlatWorldLayers(const std::vector<FlatWorldLayer> &layers)
{
	if (layers.empty() || layers.size() > 8)
		return false;

	int_t totalHeight = 0;
	for (const FlatWorldLayer &layer : layers)
	{
		if (layer.blockId < 0 || layer.blockId > 255 || layer.thickness < 1 || layer.thickness > 128)
			return false;
		totalHeight += layer.thickness;
		if (totalHeight > 128)
			return false;
	}
	return true;
}
