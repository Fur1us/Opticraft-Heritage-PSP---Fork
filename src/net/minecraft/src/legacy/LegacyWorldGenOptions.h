#pragma once

#include "LegacyOptionsScreen.h"
#include "net/minecraft/src/WorldGenOptions.h"

class GuiCreateWorld;

class LegacyWorldGenOptionsScreen : public LegacyOptionsScreen
{
public:
	LegacyWorldGenOptionsScreen(GuiCreateWorld *parent, WorldGenOptions *options, bool flatWorld);

	void initGui() override;
	void drawScreen(int_t mouseX, int_t mouseY, float_t partialTick) override;

protected:
	void actionPerformed(GuiButton *button) override;

private:
	void refreshFlatLayerButtons();

	WorldGenOptions *worldGenOptions;
	WorldGenOptions fallbackOptions;
	bool flatWorld;
	int_t selectedLayer;
	int_t visibleLayerCount;
	int_t layerPage;
};
