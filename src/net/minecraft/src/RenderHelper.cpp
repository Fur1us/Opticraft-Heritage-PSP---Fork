#include "RenderHelper.h"
#include "Vec3D.h"
#include "platform/PlatformTuning.h"
#include "platform/RenderAPI.h"
#include "platform/RenderLightingProfile.h"

#include <cmath>

std::vector<float> RenderHelper::field_1695_a(16);

RenderHelper::RenderHelper() {
}

void RenderHelper::disableStandardItemLighting() {
    renderDisable(RenderCapability::Lighting);
    renderDisable(RenderCapability::Light0);
    renderDisable(RenderCapability::Light1);
    renderDisable(RenderCapability::ColorMaterial);
#if PLATFORM_PSP
    renderDisable(RenderCapability::Normalize);
#endif
}

void RenderHelper::enableStandardItemLighting() {
    renderEnable(RenderCapability::Lighting);
    renderEnable(RenderCapability::Light0);
    renderEnable(RenderCapability::Light1);
    renderEnable(RenderCapability::ColorMaterial);
#if PLATFORM_PSP
    renderEnable(RenderCapability::Normalize);
#endif
    renderColorMaterial(RenderFace::FrontAndBack, RenderColorMaterialMode::AmbientAndDiffuse);
    const RenderLightingProfile lightingProfile = renderGetStandardItemLightingProfile();
    const float f = lightingProfile.ambient;
    const float f1 = lightingProfile.diffuse;
    float f2 = 0.0f;
    static const float lightX = 0.2f;
    static const float lightY = 1.0f;
    static const float lightZ = -0.7f;
    static const float inverseLightLength = 1.0f / std::sqrt(lightX * lightX + lightY * lightY + lightZ * lightZ);
    static const float light0Pos[4] = {
        lightX * inverseLightLength, lightY * inverseLightLength, lightZ * inverseLightLength, 0.0f
    };
    static const float light1Pos[4] = {
        -lightX * inverseLightLength, lightY * inverseLightLength, -lightZ * inverseLightLength, 0.0f
    };
    static const float zeroAmbient[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    const float diffuseColor[4] = { f1, f1, f1, 1.0f };
    const float specularColor[4] = { f2, f2, f2, 1.0f };
    const float lightModelAmbient[4] = { f, f, f, 1.0f };

    renderLightfv(0, RenderLightParameter::Position, light0Pos);
    renderLightfv(0, RenderLightParameter::Diffuse, diffuseColor);
    renderLightfv(0, RenderLightParameter::Ambient, zeroAmbient);
    renderLightfv(0, RenderLightParameter::Specular, specularColor);

    renderLightfv(1, RenderLightParameter::Position, light1Pos);
    renderLightfv(1, RenderLightParameter::Diffuse, diffuseColor);
    renderLightfv(1, RenderLightParameter::Ambient, zeroAmbient);
    renderLightfv(1, RenderLightParameter::Specular, specularColor);

    renderShadeModel(RenderShadeModel::Flat);
    renderLightModelAmbient(lightModelAmbient);
}

void RenderHelper::enableGUIStandardItemLighting() {
    renderPushMatrix();
    renderRotate(-30.0f, 0.0f, 1.0f, 0.0f);
    renderRotate(165.0f, 1.0f, 0.0f, 0.0f);
    enableStandardItemLighting();
    renderPopMatrix();
}

std::vector<float> RenderHelper::createFloatBufferFromDoubles(double d, double d1, double d2, double d3) {
    return createFloatBuffer((float)d, (float)d1, (float)d2, (float)d3);
}

std::vector<float> RenderHelper::createFloatBuffer(float f, float f1, float f2, float f3) {
    std::vector<float> buffer(4);
    buffer[0] = f;
    buffer[1] = f1;
    buffer[2] = f2;
    buffer[3] = f3;
    return buffer;
}
