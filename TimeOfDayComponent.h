#pragma once

#include "Daylight.h"
#include "DekiSkyAPI.h"
#include "SunPath.h"

#include <deki/Component.h>
#include <deki/Vector.h>
#include <deki/reflection/ObjectRef.h>
#include <deki/reflection/Property.h>

#include <cstdint>

namespace DekiRendering
{
class Light;
}

namespace DekiSky
{

DEKI_CATEGORY("3D")
DEKI_DISPLAY_NAME("Time of Day")
DEKI_DESCRIPTION("Moves the sun and the moon through the day and lights the scene by them: the sun's Light, its "
                 "colour and strength, and the ambient light of the sky. A Sky draws the sky to match.")
class DEKI_SKY_API TimeOfDayComponent : public Deki::Component
{
public:
    DEKI_TOOLTIP("The time, in hours: 0 midnight, 12 noon. When the sun rises and sets depends on the day of the "
                 "year and the latitude.")
    DEKI_SLIDER(0, 24)
    DEKI_EXPORT
    float hour = 10.0f;

    DEKI_TOOLTIP("How many real minutes a whole day takes while the game runs. 0 stops the clock. In the editor "
                 "the time stays as you set it.")
    DEKI_RANGE(0, 100000)
    DEKI_EXPORT
    float dayLength = 24.0f;

    DEKI_TOOLTIP("The day of the year, 1 to 365. North of the equator the days are longest in late June (172) and "
                 "shortest in late December (355).")
    DEKI_RANGE(1, 365)
    DEKI_EXPORT
    int32_t dayOfYear = 172;

    DEKI_TOOLTIP("How far north of the equator the scene is, in degrees; south is below 0. Away from the equator "
                 "the sun stays lower and the seasons are stronger.")
    DEKI_RANGE(-89, 89)
    DEKI_EXPORT
    float latitude = 40.0f;

    DEKI_TOOLTIP("Which way north is, in degrees round the vertical axis: 0 is -Z, 90 is +X. The sun rises in the "
                 "east, 90 degrees to the right of north.")
    DEKI_RANGE(-180, 180)
    DEKI_EXPORT
    float north = 0.0f;

    DEKI_GROUP("Lights")
    DEKI_TOOLTIP("The directional Light that is the sun by day and the moon by night. Empty takes the scene's first "
                 "directional Light.")
    DEKI_EXPORT
    Deki::ObjectRef<DekiRendering::Light> sunLight;

    DEKI_GROUP("Lights")
    DEKI_TOOLTIP("The ambient Light that is the light of the sky. Empty takes the scene's first ambient Light.")
    DEKI_EXPORT
    Deki::ObjectRef<DekiRendering::Light> ambientLight;

    DEKI_GROUP("Lights")
    DEKI_TOOLTIP("How strong the sun's light is with the sun high. Lower down it is weaker and warmer, as the air "
                 "takes more of it.")
    DEKI_RANGE(0, 4)
    DEKI_EXPORT
    float sunStrength = 1.0f;

    DEKI_GROUP("Lights")
    DEKI_TOOLTIP("How strong the sky's light is with the sun high.")
    DEKI_RANGE(0, 4)
    DEKI_EXPORT
    float ambientStrength = 0.5f;

    DEKI_GROUP("Lights")
    DEKI_TOOLTIP("How far the eye adjusts in the dark: the night is drawn up to this many times brighter than its "
                 "light alone. 1 shows the night as dark as it is. The Sky follows it too.")
    DEKI_RANGE(1, 1000)
    DEKI_EXPORT
    float nightBrightness = 60.0f;

    /// Towards the sun and towards the moon, unit vectors in the world. The
    /// moon is full, opposite the sun.
    Deki::Vector3 SunDirection() const;
    Deki::Vector3 MoonDirection() const;
    /// How far the stars have turned (SunPath.h's StarTurn).
    float StarAngle() const;
    DaylightSettings Settings() const;

    /// Moves the clock on while the game runs.
    void Update() override;

    /// Sets the scene's sun and ambient Lights for the time, when it or a
    /// setting changed since the last call. The game calls it each frame;
    /// in the editor, the Time of Day's editor does.
    void LightScene();

    bool NeedsRuntimeUpdate() const override { return true; }
    void RuntimeUpdate(float deltaTime) override;

private:
    /// What the lights were last set for, so they are set again only when
    /// it changes.
    struct Inputs
    {
        float hour, latitude, north, sunStrength, ambientStrength, nightBrightness;
        int32_t dayOfYear;
        const void* sun;
        const void* ambient;
        bool operator==(const Inputs& o) const;
    };
    Inputs m_Applied{};
    bool m_HasApplied = false;
};

}  // namespace DekiSky
