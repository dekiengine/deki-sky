#pragma once

// How the sky is laid out round the sun, for the dome's corners and the
// sky's tables. Two numbers name a direction:
//
//   across  the way round from the sun, -1 to 1: 0 towards it, -1 and 1 the
//           far side; closer together near the sun, where its glow changes
//           fastest.
//   up      0 straight down, 0.5 the horizon, 1 straight up; closer together
//           near the horizon, where the sky changes fastest.
//
// The sky is the same on both sides of the sun, so a table only needs
// across from 0 to 1 (as Hillaire's sky-view table does).

#include "SunPath.h"

#include <deki/Vector.h>

#include <cmath>

namespace DekiSky
{

/// The angle round from the sun at `across`, -pi to pi.
inline float AroundOf(float across)
{
    return kPi * across * std::fabs(across);
}

/// The `across` of an angle round from the sun, -pi to pi.
inline float AcrossOf(float around)
{
    const float s = around / kPi;
    return std::copysign(std::sqrt(std::fabs(s)), s);
}

/// The elevation at `up`, -pi/2 to pi/2.
inline float ElevationOf(float up)
{
    const float t = 2.0f * up - 1.0f;
    return 0.5f * kPi * t * std::fabs(t);
}

/// The `up` of an elevation.
inline float UpOf(float elevation)
{
    const float s = elevation / (0.5f * kPi);
    return 0.5f + 0.5f * std::copysign(std::sqrt(std::fmin(std::fabs(s), 1.0f)), s);
}

/// Which way the sun is along the ground, `towardSun`, and to its right,
/// `side`: the frame the grid turns with. Straight up or down, any way.
inline void SunFrame(const Deki::Vector3& sun, Deki::Vector3& towardSun, Deki::Vector3& side)
{
    const float level = std::sqrt(sun.x * sun.x + sun.z * sun.z);
    towardSun = level > 1e-6f ? Deki::Vector3(sun.x / level, 0.0f, sun.z / level) : Deki::Vector3(0.0f, 0.0f, -1.0f);
    side = Deki::Vector3(-towardSun.z, 0.0f, towardSun.x);
}

/// The direction at (across, up) in the frame of SunFrame.
inline Deki::Vector3 GridDirection(float across, float up, const Deki::Vector3& towardSun, const Deki::Vector3& side)
{
    const float around = AroundOf(across);
    const float elevation = ElevationOf(up);
    const float level = std::cos(elevation);
    return towardSun * (level * std::cos(around)) + side * (level * std::sin(around)) +
           Deki::Vector3(0.0f, std::sin(elevation), 0.0f);
}

/// Where `direction` is in the grid of the frame of SunFrame.
inline void GridPlace(const Deki::Vector3& direction, const Deki::Vector3& towardSun, const Deki::Vector3& side,
                      float& across, float& up)
{
    across = AcrossOf(std::atan2(direction.Dot(side), direction.Dot(towardSun)));
    up = UpOf(std::asin(std::fmin(std::fmax(direction.y, -1.0f), 1.0f)));
}

}  // namespace DekiSky
