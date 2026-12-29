#pragma once

#include <cstdint>

namespace PspVertexLighting
{
    inline void apply(std::uint8_t* rgba, std::uint32_t packedBrightness,
                      const std::uint32_t* lightmapColors)
    {
        const std::uint32_t blockLight = (packedBrightness >> 4) & 0x0fu;
        const std::uint32_t skyLight = (packedBrightness >> 20) & 0x0fu;
        const std::uint32_t light = lightmapColors[skyLight * 16u + blockLight];
        rgba[0] = static_cast<std::uint8_t>((rgba[0] * ((light >> 16) & 0xffu) + 127u) / 255u);
        rgba[1] = static_cast<std::uint8_t>((rgba[1] * ((light >> 8) & 0xffu) + 127u) / 255u);
        rgba[2] = static_cast<std::uint8_t>((rgba[2] * (light & 0xffu) + 127u) / 255u);
    }
}
