#include "LegacyWorldGenOptions.h"

#include "LegacyGuiButton.h"
#include "LegacyMainMenuLayout.h"
#include "net/minecraft/src/Block.h"
#include "net/minecraft/src/BlockGrass.h"
#include "net/minecraft/src/FontRenderer.h"
#include "net/minecraft/src/GuiButton.h"
#include "net/minecraft/src/GuiCreateWorld.h"
#include "net/minecraft/src/WorldGenOptions.h"
#include "net/minecraft/src/Minecraft.h"

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace
{
constexpr int_t MAX_FLAT_LAYERS = 8;
constexpr int_t FLAT_LAYER_BUTTON_BASE = 100;
constexpr int_t BUTTON_ADD_LAYER = 120;
constexpr int_t BUTTON_REMOVE_LAYER = 121;
constexpr int_t BUTTON_CHANGE_LAYER_BLOCK = 122;
constexpr int_t BUTTON_CHANGE_LAYER_HEIGHT = 123;
constexpr int_t BUTTON_PREVIOUS_LAYERS = 124;
constexpr int_t BUTTON_NEXT_LAYERS = 125;
constexpr int_t BUTTON_MOVE_LAYER_UP = 126;
constexpr int_t BUTTON_MOVE_LAYER_DOWN = 127;
constexpr int_t BUTTON_RAVINES = 130;
constexpr int_t BUTTON_LAKES = 131;
constexpr int_t BUTTON_BIOMES = 132;
constexpr int_t BUTTON_BACK = 200;

void drawPanelTitle(FontRenderer *font, const std::string &text, int_t centerX, int_t y)
{
	if (font == nullptr)
		return;
	const int_t x = centerX - font->getStringWidth(text) / 2;
	font->drawString(text, x + 1, y + 1, 0xd0d0d0);
	font->drawString(text, x, y, 0x303030);
}

struct FlatBlockChoice
{
	int_t id;
	const char *name;
};

std::vector<FlatBlockChoice> flatBlockChoices()
{
	std::vector<FlatBlockChoice> choices;
	const FlatBlockChoice candidates[] = {
		{Block::bedrock->blockID, "Bedrock"},
		{Block::stone->blockID, "Stone"},
		{Block::dirt->blockID, "Dirt"},
		{Block::grass->blockID, "Grass"},
		{Block::sand->blockID, "Sand"},
		{Block::gravel->blockID, "Gravel"},
		{Block::cobblestone->blockID, "Cobblestone"},
		{Block::brick->blockID, "Bricks"},
		{Block::glass->blockID, "Glass"},
		{Block::obsidian->blockID, "Obsidian"},
		{Block::blockSnow->blockID, "Snow"},
		{Block::ice->blockID, "Ice"},
		{Block::waterStill->blockID, "Water"},
		{Block::lavaStill->blockID, "Lava"}
	};
	for (const FlatBlockChoice &choice : candidates)
	{
		if (choice.id >= 0 && choice.id <= 255)
			choices.push_back(choice);
	}
	return choices;
}

int_t totalLayerHeight(const std::vector<FlatWorldLayer> &layers)
{
	int_t total = 0;
	for (const FlatWorldLayer &layer : layers)
		total += layer.thickness;
	return total;
}

std::string blockName(int_t blockId)
{
	for (const FlatBlockChoice &choice : flatBlockChoices())
	{
		if (choice.id == blockId)
			return choice.name;
	}
	return "Block " + std::to_string(blockId);
}

class FlatLayerEditButton : public LegacyGuiButton
{
public:
	enum class EditKind
	{
		Block,
		Height
	};

	FlatLayerEditButton(int_t id, int_t x, int_t y, int_t width, int_t height,
		const std::string &text, WorldGenOptions *options, int_t *selectedLayer,
		EditKind kind, std::function<void()> changed)
		: LegacyGuiButton(id, x, y, width, height, text),
		  options(options), selectedLayer(selectedLayer), kind(kind), changed(std::move(changed))
	{
	}

	bool adjustKeyboard(Minecraft *, int_t direction) override
	{
		if (options == nullptr || selectedLayer == nullptr || *selectedLayer < 0 ||
			*selectedLayer >= static_cast<int_t>(options->flatLayers.size()))
			return false;

		FlatWorldLayer &layer = options->flatLayers[static_cast<std::size_t>(*selectedLayer)];
		if (kind == EditKind::Block)
		{
			const std::vector<FlatBlockChoice> choices = flatBlockChoices();
			if (choices.empty())
				return false;
			auto current = std::find_if(choices.begin(), choices.end(),
				[&layer](const FlatBlockChoice &choice) { return choice.id == layer.blockId; });
			int_t index = current == choices.end() ? 0 : static_cast<int_t>(current - choices.begin());
			index = (index + (direction < 0 ? static_cast<int_t>(choices.size()) - 1 : 1)) %
				static_cast<int_t>(choices.size());
			layer.blockId = choices[static_cast<std::size_t>(index)].id;
		}
		else
		{
			const int_t delta = direction < 0 ? -1 : 1;
			if (layer.thickness + delta < 1 ||
				totalLayerHeight(options->flatLayers) + delta > 128)
				return false;
			layer.thickness += delta;
		}
		if (changed)
			changed();
		return true;
	}

private:
	WorldGenOptions *options;
	int_t *selectedLayer;
	EditKind kind;
	std::function<void()> changed;
};
}

LegacyWorldGenOptionsScreen::LegacyWorldGenOptionsScreen(GuiCreateWorld *parent,
	WorldGenOptions *options, bool isFlatWorld)
	: LegacyOptionsScreen(parent, nullptr),
	  worldGenOptions(options != nullptr ? options : &fallbackOptions),
	  flatWorld(isFlatWorld), selectedLayer(0), visibleLayerCount(0), layerPage(0)
{
}

void LegacyWorldGenOptionsScreen::initGui()
{
	if (flatWorld && !isValidFlatWorldLayers(worldGenOptions->flatLayers))
		worldGenOptions->flatLayers = WorldGenOptions{}.flatLayers;

	visibleLayerCount = flatWorld
		? std::min<int_t>(MAX_FLAT_LAYERS,
			std::max<int_t>(1, legacyOptionsMaxRows(width, height,
				LegacyOptionsLayoutPreset::Compact) - 10))
		: 0;
	const int_t rowCount = flatWorld ? visibleLayerCount + 10 : 5;
	configureLegacyLayout(rowCount, true, LegacyOptionsLayoutPreset::Compact);

	const int_t contentInset = legacyLayout.contentX - legacyLayout.panelX;
	legacyLayout.panelWidth = std::min<int_t>(std::max<int_t>(1, width - 16), 240);
	legacyLayout.panelX = (width - legacyLayout.panelWidth) / 2;
	legacyLayout.contentX = legacyLayout.panelX + contentInset;
	legacyLayout.contentWidth = std::max<int_t>(1, legacyLayout.panelWidth - contentInset * 2);

	const auto rowY = [this](int_t index) { return legacyLayout.rowY(index + 1); };
	const int_t x = legacyLayout.contentX;
	const int_t width = legacyLayout.contentWidth;
	const int_t height = legacyLayout.rowHeight;

	if (flatWorld)
	{
		for (int_t index = 0; index < visibleLayerCount; ++index)
		{
			controlList.push_back(new LegacyGuiButton(FLAT_LAYER_BUTTON_BASE + index, x,
				rowY(index), width, height, ""));
		}
		controlList.push_back(new LegacyGuiButton(BUTTON_PREVIOUS_LAYERS, x,
			rowY(visibleLayerCount), width, height, ""));
		controlList.push_back(new LegacyGuiButton(BUTTON_NEXT_LAYERS, x,
			rowY(visibleLayerCount + 1), width, height, ""));
		controlList.push_back(new LegacyGuiButton(BUTTON_ADD_LAYER, x, rowY(visibleLayerCount + 2),
			width, height, "Add layer"));
		controlList.push_back(new LegacyGuiButton(BUTTON_REMOVE_LAYER, x, rowY(visibleLayerCount + 3),
			width, height, "Remove selected layer"));
		controlList.push_back(new FlatLayerEditButton(BUTTON_CHANGE_LAYER_BLOCK, x,
			rowY(visibleLayerCount + 4), width, height, "Change block", worldGenOptions,
			&selectedLayer, FlatLayerEditButton::EditKind::Block,
			[this]() { refreshFlatLayerButtons(); }));
		controlList.push_back(new FlatLayerEditButton(BUTTON_CHANGE_LAYER_HEIGHT, x,
			rowY(visibleLayerCount + 5), width, height, "Layer height", worldGenOptions,
			&selectedLayer, FlatLayerEditButton::EditKind::Height,
			[this]() { refreshFlatLayerButtons(); }));
		controlList.push_back(new LegacyGuiButton(BUTTON_MOVE_LAYER_UP, x,
			rowY(visibleLayerCount + 6), width, height, "Move layer up"));
		controlList.push_back(new LegacyGuiButton(BUTTON_MOVE_LAYER_DOWN, x,
			rowY(visibleLayerCount + 7), width, height, "Move layer down"));
		controlList.push_back(new LegacyGuiButton(BUTTON_BACK, x, rowY(visibleLayerCount + 8),
			width, height, "Back"));
		refreshFlatLayerButtons();
	}
	else
	{
		controlList.push_back(new LegacyGuiButton(BUTTON_RAVINES, x, rowY(0),
			width, height, ""));
		controlList.push_back(new LegacyGuiButton(BUTTON_LAKES, x, rowY(1),
			width, height, ""));
		controlList.push_back(new LegacyGuiButton(BUTTON_BIOMES, x, rowY(2),
			width, height, ""));
		controlList.push_back(new LegacyGuiButton(BUTTON_BACK, x, rowY(3),
			width, height, "Back"));
		controlList[0]->displayString = std::string("Ravines: ") +
			(worldGenOptions->generateRavines ? "ON" : "OFF");
		controlList[1]->displayString = std::string("Lakes: ") +
			(worldGenOptions->generateLakes ? "ON" : "OFF");
		controlList[2]->displayString = std::string("Biome regions: ") +
			(worldGenOptions->smallerBiomeRegions ? "Smaller" : "Normal");
	}
	syncLegacySelection();
}

void LegacyWorldGenOptionsScreen::refreshFlatLayerButtons()
{
	if (!flatWorld || worldGenOptions == nullptr)
		return;

	const int_t pageStart = layerPage * visibleLayerCount;
	for (int_t slot = 0; slot < visibleLayerCount; ++slot)
	{
		const int_t index = pageStart + slot;
		GuiButton *button = controlList[static_cast<std::size_t>(slot)];
		if (index < static_cast<int_t>(worldGenOptions->flatLayers.size()))
		{
			const FlatWorldLayer &layer = worldGenOptions->flatLayers[static_cast<std::size_t>(index)];
			button->enabled = true;
			button->enabled2 = true;
			button->displayString = std::string(index == selectedLayer ? "> " : "  ") +
				"Layer " + std::to_string(index + 1) + ": " + blockName(layer.blockId) +
				" x " + std::to_string(layer.thickness);
		}
		else
		{
			button->enabled = false;
			button->enabled2 = false;
			button->displayString.clear();
		}
	}

	const std::size_t previousIndex = static_cast<std::size_t>(visibleLayerCount);
	const std::size_t nextIndex = previousIndex + 1;
	controlList[previousIndex]->enabled = layerPage > 0;
	controlList[previousIndex]->displayString = "Previous layers";
	controlList[nextIndex]->enabled =
		(pageStart + visibleLayerCount) < static_cast<int_t>(worldGenOptions->flatLayers.size());
	controlList[nextIndex]->displayString = "Next layers";
	const std::size_t addIndex = previousIndex + 2;
	const std::size_t removeIndex = previousIndex + 3;
	const std::size_t blockIndex = previousIndex + 4;
	const std::size_t heightIndex = previousIndex + 5;
	const std::size_t moveUpIndex = previousIndex + 6;
	const std::size_t moveDownIndex = previousIndex + 7;
	GuiButton *addButton = controlList[addIndex];
	addButton->enabled = worldGenOptions->flatLayers.size() < MAX_FLAT_LAYERS &&
		totalLayerHeight(worldGenOptions->flatLayers) < 128;
	GuiButton *removeButton = controlList[removeIndex];
	removeButton->enabled = worldGenOptions->flatLayers.size() > 1;
	controlList[blockIndex]->displayString = "Block: " +
		blockName(worldGenOptions->flatLayers[static_cast<std::size_t>(selectedLayer)].blockId);
	controlList[heightIndex]->displayString = "Layer height: " +
		std::to_string(worldGenOptions->flatLayers[static_cast<std::size_t>(selectedLayer)].thickness);
	controlList[moveUpIndex]->enabled = selectedLayer + 1 <
		static_cast<int_t>(worldGenOptions->flatLayers.size());
	controlList[moveDownIndex]->enabled = selectedLayer > 0;
}

void LegacyWorldGenOptionsScreen::actionPerformed(GuiButton *button)
{
	if (button == nullptr || worldGenOptions == nullptr)
		return;

	if (!flatWorld)
	{
		switch (button->id)
		{
		case BUTTON_RAVINES:
			worldGenOptions->generateRavines = !worldGenOptions->generateRavines;
			button->displayString = std::string("Ravines: ") +
				(worldGenOptions->generateRavines ? "ON" : "OFF");
			return;
		case BUTTON_LAKES:
			worldGenOptions->generateLakes = !worldGenOptions->generateLakes;
			button->displayString = std::string("Lakes: ") +
				(worldGenOptions->generateLakes ? "ON" : "OFF");
			return;
		case BUTTON_BIOMES:
			worldGenOptions->smallerBiomeRegions = !worldGenOptions->smallerBiomeRegions;
			button->displayString = std::string("Biome regions: ") +
				(worldGenOptions->smallerBiomeRegions ? "Smaller" : "Normal");
			return;
		case BUTTON_BACK:
			returnToParent();
			return;
		default:
			return;
		}
	}

	if (button->id >= FLAT_LAYER_BUTTON_BASE &&
		button->id < FLAT_LAYER_BUTTON_BASE + visibleLayerCount)
	{
		const int_t index = layerPage * visibleLayerCount + button->id - FLAT_LAYER_BUTTON_BASE;
		if (index < static_cast<int_t>(worldGenOptions->flatLayers.size()))
		{
			selectedLayer = index;
			refreshFlatLayerButtons();
		}
		return;
	}

	switch (button->id)
	{
	case BUTTON_PREVIOUS_LAYERS:
		if (layerPage > 0)
			--layerPage;
		selectedLayer = std::min<int_t>(layerPage * visibleLayerCount,
			static_cast<int_t>(worldGenOptions->flatLayers.size()) - 1);
		refreshFlatLayerButtons();
		return;
	case BUTTON_NEXT_LAYERS:
		if ((layerPage + 1) * visibleLayerCount <
			static_cast<int_t>(worldGenOptions->flatLayers.size()))
			++layerPage;
		selectedLayer = std::min<int_t>(layerPage * visibleLayerCount,
			static_cast<int_t>(worldGenOptions->flatLayers.size()) - 1);
		refreshFlatLayerButtons();
		return;
	case BUTTON_ADD_LAYER:
		if (worldGenOptions->flatLayers.size() < MAX_FLAT_LAYERS &&
			totalLayerHeight(worldGenOptions->flatLayers) < 128)
		{
			worldGenOptions->flatLayers.push_back({Block::dirt->blockID, 1});
			selectedLayer = static_cast<int_t>(worldGenOptions->flatLayers.size()) - 1;
			layerPage = selectedLayer / visibleLayerCount;
			refreshFlatLayerButtons();
		}
		return;
	case BUTTON_REMOVE_LAYER:
		if (worldGenOptions->flatLayers.size() > 1 &&
			selectedLayer < static_cast<int_t>(worldGenOptions->flatLayers.size()))
		{
			worldGenOptions->flatLayers.erase(
				worldGenOptions->flatLayers.begin() + selectedLayer);
			selectedLayer = std::min<int_t>(selectedLayer,
				static_cast<int_t>(worldGenOptions->flatLayers.size()) - 1);
			layerPage = selectedLayer / visibleLayerCount;
			refreshFlatLayerButtons();
		}
		return;
	case BUTTON_MOVE_LAYER_UP:
		if (selectedLayer + 1 < static_cast<int_t>(worldGenOptions->flatLayers.size()))
		{
			std::swap(worldGenOptions->flatLayers[static_cast<std::size_t>(selectedLayer)],
				worldGenOptions->flatLayers[static_cast<std::size_t>(selectedLayer + 1)]);
			++selectedLayer;
			layerPage = selectedLayer / visibleLayerCount;
			refreshFlatLayerButtons();
		}
		return;
	case BUTTON_MOVE_LAYER_DOWN:
		if (selectedLayer > 0)
		{
			std::swap(worldGenOptions->flatLayers[static_cast<std::size_t>(selectedLayer)],
				worldGenOptions->flatLayers[static_cast<std::size_t>(selectedLayer - 1)]);
			--selectedLayer;
			layerPage = selectedLayer / visibleLayerCount;
			refreshFlatLayerButtons();
		}
		return;
	case BUTTON_CHANGE_LAYER_BLOCK:
	case BUTTON_CHANGE_LAYER_HEIGHT:
		button->adjustKeyboard(mc, 1);
		return;
	case BUTTON_BACK:
		returnToParent();
		return;
	default:
		return;
	}
}

void LegacyWorldGenOptionsScreen::drawScreen(int_t mouseX, int_t mouseY, float_t partialTick)
{
	drawLegacyBackground(partialTick);
	drawPanelTitle(fontRenderer, flatWorld ? "Superflat layers" : "Default world options",
		width / 2, legacyLayout.panelY + 4);
	updateLegacyPointerHover(mouseX, mouseY);
	GuiScreen::drawScreen(mouseX, mouseY, partialTick);
}
