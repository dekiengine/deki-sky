#pragma once

// Light through the Earth's air: the colour of the sky towards any direction
// and of the sun through it, from how air and haze scatter and absorb light.
// The model is Hillaire's ("A Scalable and Production Ready Sky and
// Atmosphere Rendering Technique", EGSR 2020): air (Rayleigh) and haze (Mie)
// scatter, haze and ozone absorb, and light scattered more than once comes
// from a small table instead of more marching.
//
// Lengths are in kilometres. Light is in units where the sun, outside the
// air, gives 1 on a surface facing it. Directions are unit vectors with Y up.

#include "DekiSkyAPI.h"

#include <deki/Vector.h>

#include <cstdint>

namespace DekiSky
{

/// The tables the Atmosphere reads, as plain numbers (rgb), so the Earth's
/// can be built into the package: the air never changes, so they are
/// worked out once, ahead of time (AtmosphereTables.inl, written by
/// BuildAtmosphereTables), and cost a game no time and no RAM.
struct AtmosphereTables
{
    /// What is left of light crossing the air to its top, by height (rows,
    /// the ground first) and angle (columns), as Bruneton lays it out.
    static constexpr int kTransmittanceWidth = 64;
    static constexpr int kTransmittanceHeight = 32;
    /// Light scattered more than once, by the sun's angle to up (columns, -1
    /// to 1) and height (rows, the ground first).
    static constexpr int kMultipleWidth = 32;
    static constexpr int kMultipleHeight = 32;
    /// Sky light on level ground by the sun's angle to up, kIrradianceLowest
    /// to 1.
    static constexpr int kIrradianceSize = 48;
    static constexpr float kIrradianceLowest = -0.35f;

    float transmittance[kTransmittanceHeight][kTransmittanceWidth][3];
    float multiple[kMultipleHeight][kMultipleWidth][3];
    float irradiance[kIrradianceSize][3];
};

/// The Earth's air, reading its tables. Cheap to copy: it holds only where
/// they are.
class DEKI_SKY_API Atmosphere
{
public:
    static constexpr float kGroundRadius = 6360.0f;
    static constexpr float kTopRadius = 6460.0f;
    /// Where the sky is seen from: above the ground, in kilometres.
    static constexpr float kViewHeight = 0.2f;
    /// How much of the ground's light it gives back.
    static constexpr float kGroundAlbedo = 0.3f;
    /// The haze's phase: how strongly it scatters forwards.
    static constexpr float kMieG = 0.8f;

    explicit Atmosphere(const AtmosphereTables& tables)
        : m_Tables(&tables)
    {
    }

    /// What is left of light leaving `height` (above the ground) along a
    /// direction whose cosine with up is `cosZenith`, by the time it leaves
    /// the air: 1 nothing lost, 0 where the ground is in the way.
    Deki::Vector3 Transmittance(float height, float cosZenith) const;

    /// Light scattered more than once reaching `height` with the sun at
    /// `cosSunZenith`, for each unit of scattering there.
    Deki::Vector3 MultipleScattering(float height, float cosSunZenith) const;

    /// The light reaching the eye at kViewHeight from `view`, lit by a light
    /// towards `light` that gives 1 outside the air. `steps` samples along
    /// the line of sight: 16 is close, 32 closer.
    Deki::Vector3 Radiance(const Deki::Vector3& view, const Deki::Vector3& light, int steps = 24) const;

    /// The sky's light, the sun's own beam left out, falling on level ground
    /// at kViewHeight with the sun at `cosSunZenith`.
    Deki::Vector3 SkyIrradiance(float cosSunZenith) const;

    const AtmosphereTables& Tables() const { return *m_Tables; }

    /// Where height `height` and angle `cosZenith` are in the transmittance
    /// table, 0 to 1 each (u across, v down the rows). The shader does the
    /// same, so keep the two alike.
    static void TransmittanceUv(float height, float cosZenith, float& u, float& v);
    /// The height and angle at table place (u, v), the inverse of the above.
    static void TransmittanceAt(float u, float v, float& height, float& cosZenith);

    /// Rayleigh's phase function: how much of the light scattered by air goes
    /// off at an angle whose cosine is `cosAngle`.
    static float RayleighPhase(float cosAngle);
    /// The Cornette-Shanks phase function of haze, with kMieG.
    static float MiePhase(float cosAngle);

private:
    const AtmosphereTables* m_Tables;
};

/// Works the Earth's tables out from the maths, into `out`: about half a
/// million samples. What AtmosphereTables.inl holds, and what its test
/// checks it against.
DEKI_SKY_API void BuildAtmosphereTables(AtmosphereTables& out);

/// The Earth's air, over the tables built into the package.
DEKI_SKY_API const Atmosphere& EarthAtmosphere();

}  // namespace DekiSky
