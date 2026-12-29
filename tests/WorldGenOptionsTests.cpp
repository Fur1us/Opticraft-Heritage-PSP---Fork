#include "net/minecraft/src/WorldGenOptions.h"

#include <iostream>
#include <vector>

namespace
{
bool check(bool condition, const char *message)
{
	if (!condition)
		std::cerr << "FAIL: " << message << '\n';
	return condition;
}
}

int main()
{
	bool passed = true;
	const WorldGenOptions defaults;
	passed &= check(isValidFlatWorldLayers(defaults.flatLayers), "default flat layers are valid");
	passed &= check(!isValidFlatWorldLayers({}), "empty layer list is rejected");
	passed &= check(isValidFlatWorldLayers({{7, 1}, {3, 127}}), "height 128 is accepted");
	passed &= check(!isValidFlatWorldLayers({{7, 1}, {3, 128}}), "total height above 128 is rejected");
	passed &= check(!isValidFlatWorldLayers({{7, 0}}), "zero-thickness layer is rejected");
	passed &= check(!isValidFlatWorldLayers({{256, 1}}), "block ids outside byte range are rejected");

	std::vector<FlatWorldLayer> maximumLayers(8, {3, 1});
	passed &= check(isValidFlatWorldLayers(maximumLayers), "eight editable layers are accepted");
	maximumLayers.push_back({3, 1});
	passed &= check(!isValidFlatWorldLayers(maximumLayers), "more than eight layers are rejected");

	return passed ? 0 : 1;
}
