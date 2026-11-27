#include "Daylight.h"

#include <algorithm>
#include <cmath>

namespace DekiSky
{
namespace
{
// Where the strengths are as set: the sun 60 degrees up.
constexpr float kHighSun = 0.8660254f;
// Moonlight looks blue to an eye adjusted to the dark; the same brightness.
const Deki::Vector3 kMoonTint(0.76f, 1.0f, 1.45f);

float Smooth(float from, float to, float x)
{
    const float t = std::min(std::max((x - from) / (to - from), 0.0f), 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// The sun's beam reaching the eye with the sun at `cosZenith`, its disk
/// sinking under the horizon over its own width.
Deki::Vector3 Beam(const Atmosphere& air, float cosZenith)
{
    return air.Transmittance(Atmosphere::kViewHeight, cosZenith) * Smooth(-0.01f, 0.01f, cosZenith);
}

/// How brightly level ground is lit with the sun at `cosZenith`: its beam
/// and the sky's light.
float GroundLight(const Atmosphere& air, float cosZenith)
{
    return Luminance(Beam(air, cosZenith) * std::max(cosZenith, 0.0f) + air.SkyIrradiance(cosZenith));
}

/// A light as the scene's Lights take it: they multiply colours already in
/// sRGB, so a light that would double a colour's linear value multiplies
/// its sRGB value by 2^(1/2.2).
Deki::Vector3 ForLights(const Deki::Vector3& linear)
{
    const auto one = [](float v) { return std::pow(std::max(v, 0.0f), 1.0f / 2.2f); };
    return Deki::Vector3(one(linear.x), one(linear.y), one(linear.z));
}

float Srgb(float linear)
{
    return linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
}

}  // namespace

Daylight DaylightAt(const Atmosphere& air, const Deki::Vector3& sun, const Deki::Vector3& moon,
                    const DaylightSettings& settings)
{
    const float beamHigh = Luminance(Beam(air, kHighSun));
    const float skyHigh = Luminance(air.SkyIrradiance(kHighSun));
    const float groundHigh = GroundLight(air, kHighSun);
    const float ground = GroundLight(air, sun.y) + kMoonShare * GroundLight(air, moon.y);

    Daylight out;
    // The eye makes up part of the light lost, not all of it, so a sunset
    // is still darker than noon.
    constexpr float kAdjusts = 0.4f;
    out.adaptation = std::min(std::max(std::pow(groundHigh / std::max(ground, 1e-9f), kAdjusts), 1.0f),
                              std::max(settings.nightBrightness, 1.0f));
    const float seen = out.adaptation;
    out.sun = ForLights(Beam(air, sun.y) * (seen / beamHigh)) * settings.sunStrength;
    out.moon = ForLights(Beam(air, moon.y) * kMoonTint * (kMoonShare * seen / beamHigh)) * settings.sunStrength;
    out.ambient = ForLights((air.SkyIrradiance(sun.y) + air.SkyIrradiance(moon.y) * kMoonShare) * (seen / skyHigh)) *
                  settings.ambientStrength;
    out.exposure = kSkyExposure * seen;
    out.night = 1.0f - Smooth(std::sin(-14.0f * 3.14159265f / 180.0f), std::sin(-4.0f * 3.14159265f / 180.0f), sun.y);
    return out;
}

Deki::Vector3 SkyRadiance(const Atmosphere& air, const Deki::Vector3& view, const Deki::Vector3& sun,
                          const Deki::Vector3& moon, int steps)
{
    Deki::Vector3 radiance;
    if (sun.y > kNoTwilight)
    {
        radiance += air.Radiance(view, sun, steps);
    }
    // By day the moon's light is lost in the sun's.
    if (moon.y > kNoTwilight && sun.y < 0.1f)
    {
        radiance += air.Radiance(view, moon, steps) * kMoonShare;
    }
    return radiance;
}

Deki::Vector3 ToDisplay(const Deki::Vector3& radiance, float exposure)
{
    // By brightness, not channel by channel, so a bright orange sunset stays
    // orange; only light past full brightness goes towards white.
    const Deki::Vector3 light(std::max(radiance.x, 0.0f) * exposure, std::max(radiance.y, 0.0f) * exposure,
                              std::max(radiance.z, 0.0f) * exposure);
    const float brightness = Luminance(light);
    if (brightness <= 1e-9f)
    {
        return Deki::Vector3(0.0f, 0.0f, 0.0f);
    }
    Deki::Vector3 mapped = light * ((1.0f - std::exp(-brightness)) / brightness);
    const float peak = std::max({ mapped.x, mapped.y, mapped.z });
    if (peak > 1.0f)
    {
        const float white = (peak - 1.0f) / peak;
        mapped = mapped * ((1.0f - white) / peak) + Deki::Vector3(white, white, white);
    }
    return Deki::Vector3(Srgb(mapped.x), Srgb(mapped.y), Srgb(mapped.z));
}

}  // namespace DekiSky
