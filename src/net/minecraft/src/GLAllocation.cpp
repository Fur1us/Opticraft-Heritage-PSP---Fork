#include "GLAllocation.h"
#include "ModelRenderer.h"

#include <algorithm>
#include <stdexcept>
#include "platform/RenderAPI.h"

#if PLATFORM_PC || PLATFORM_3DS || PLATFORM_PSP
std::vector<int_t> GLAllocation::displayLists;
#endif
std::vector<int_t> GLAllocation::textureNames;

#if PLATFORM_PC || PLATFORM_3DS || PLATFORM_PSP
int_t GLAllocation::generateDisplayLists(int_t count)
{
    if (count <= 0)
        throw std::invalid_argument("Display-list count must be positive");

    const int_t first = renderGenerateDisplayLists(count);
    if (first == 0)
        throw std::runtime_error("Renderer could not allocate display-list handles");
    displayLists.push_back(first);
    displayLists.push_back(count);
    return first;
}

void GLAllocation::deleteDisplayLists(int_t first)
{
    // displayLists is a flat [base, count, base, count, ...] table, and counts
    // share slots with list names. Match pair bases only; a count is never a
    // list name.
    const int_t index = findDisplayListPair(displayLists, first);
    if (index < 0)
        return;
    renderDeleteDisplayLists(displayLists[index], displayLists[index + 1]);
    displayLists.erase(displayLists.begin() + index, displayLists.begin() + index + 2);
}
#endif

void GLAllocation::generateTextureNames(std::vector<int_t> &names)
{
    std::vector<int> rawNames(names.size());
    renderGenerateTextures(static_cast<int>(rawNames.size()), rawNames.data());
    for (size_t i = 0; i < names.size(); ++i)
    {
        names[i] = rawNames[i];
        textureNames.push_back(rawNames[i]);
    }
}

void GLAllocation::deleteTexturesAndDisplayLists()
{
    ModelRenderer::invalidateAllCompiledGeometry();
    renderResetResources();
#if PLATFORM_PC || PLATFORM_3DS || PLATFORM_PSP
    for (int_t i = 0; i < static_cast<int_t>(displayLists.size()); i += 2)
        renderDeleteDisplayLists(displayLists[i], displayLists[i + 1]);
    displayLists.clear();
#endif

    if (!textureNames.empty())
    {
        std::vector<int> rawNames(textureNames.begin(), textureNames.end());
        renderDeleteTextures(static_cast<int>(rawNames.size()), rawNames.data());
    }
    textureNames.clear();
}
