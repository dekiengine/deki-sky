#pragma once

#include "DekiSkyAPI.h"

#include <deki/Component.h>
#include <deki/reflection/Property.h>

namespace DekiSky
{

/// Shows its object's Mesh only in the dark: the Mesh fades in through the
/// dusk and out at dawn, by the scene's Time of Day. For a lamp's pool of
/// light on the ground, a window that is lit at night, fireflies.
///
/// It sets the alpha of the Mesh's tint, so the Mesh's colours stay its own.
/// A scene without a Time of Day shows it as by day.
DEKI_CATEGORY("3D")
DEKI_DISPLAY_NAME("Night Glow")
DEKI_DESCRIPTION("Shows the object's Mesh only in the dark: it fades in at dusk and out at dawn, by the scene's Time "
                 "of Day. For a lamp's pool of light, a window lit at night, fireflies.")
class DEKI_SKY_API NightGlowComponent : public Deki::Component
{
public:
    DEKI_TOOLTIP("How much of the Mesh shows at night, 0 to 1.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float atNight = 1.0f;

    DEKI_TOOLTIP("How much of the Mesh shows by day, 0 to 1. At 0 it is not drawn at all by day.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float byDay = 0.0f;

    /// How much of the Mesh shows now, 0 to 1.
    float Shown() const;

    bool NeedsRuntimeUpdate() const override { return true; }
    void RuntimeUpdate(float deltaTime) override;
};

}  // namespace DekiSky
