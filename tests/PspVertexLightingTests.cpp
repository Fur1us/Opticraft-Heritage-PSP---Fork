#include "psp/render/PspVertexLighting.h"

#include <cassert>
#include <cstdint>

int main()
{
    std::uint32_t lightmap[256];
    for (std::uint32_t& color : lightmap)
        color = 0xffffffffu;

    std::uint8_t color[] = {200, 150, 100, 255};
    PspVertexLighting::apply(color, (15u << 20) | (15u << 4), lightmap);
    assert(color[0] == 200 && color[1] == 150 && color[2] == 100 && color[3] == 255);

    lightmap[0] = 0xff000000u;
    std::uint8_t dark[] = {200, 150, 100, 77};
    PspVertexLighting::apply(dark, 0, lightmap);
    assert(dark[0] == 0 && dark[1] == 0 && dark[2] == 0 && dark[3] == 77);

    lightmap[3u * 16u + 5u] = 0xff804020u;
    std::uint8_t shaded[] = {200, 150, 100, 77};
    PspVertexLighting::apply(shaded, (3u << 20) | (5u << 4), lightmap);
    assert(shaded[0] == 100);
    assert(shaded[1] == 48);
    assert(shaded[2] == 13);
    assert(shaded[3] == 77);
}
