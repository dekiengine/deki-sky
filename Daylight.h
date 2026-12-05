#pragma once

// What a moment of the day looks like: the light the sun, the moon and the
// sky give the ground, how bright the sky is drawn, and how much the stars
// show. The Time of Day lights the scene from it and the Sky draws with it,
// so the two always agree.
//
// The eye adjusts to the dark, so at dusk and at night everything is drawn
// brighter than the light alone would make it, up to Night Brightness times.

#include "Atmosphere.h"
#include "DekiSkyAPI.h"

#include <deki/Vector.h>

namespace DekiSky
{

/// What the sky's radiance is multiplied by before it is tone mapped, with
/// the eye not adjusted: a noon sky comes out a clear mid blue.
inline constexpr float kSkyExposure = 25.0f;
/// The full moon's light, as a share of the sun's. The real one is about
/// 1 / 400,000; this is a game's moon, bright enough to walk by.
inline constexpr float kMoonShare = 0.004f;
/// Below this cosine to up (18 degrees under the horizon) a light no longer
/// reaches any of the air the eye looks through.
inline constexpr float kNoTwilight = -0.31f;

/// The knobs of the look.
struct DaylightSettings
{
    /// The sun light's intensity with the sun high.
    float sunStrength = 1.0f;
    /// The ambient light's intensity with the sun high.
    float ambientStrength = 0.5f;
    /// How far the eye adjusts in the dark: at most this many times brighter.
    float nightBrightness = 60.0f;
    /// How many times the light of the night is drawn, past what the eye's
    /// adjusting gives it: 1 as it is, 4 a night to walk and see by. By day
    /// it changes nothing.
    float nightLight = 1.0f;
    /// How bright the moon is for its phase, 1 when full (SunPath.h's
    /// MoonBrightness).
    float moonBrightness = 1.0f;
    /// How much of the light on it the ground throws back, per channel,
    /// linear: what faces down is lit by that.
    Deki::Vector3 groundAlbedo = Deki::Vector3(0.18f, 0.17f, 0.13f);
    /// How much of the sun's beam the clouds hold back, 0 to 1: their cover
    /// times how much light one stops (CloudLayer::Shade). What they hold
    /// back comes through as grey light from all over the sky instead.
    float cloudShade = 0.0f;
    /// How much of the light on the clouds comes through them, grey
    /// (CloudLayer::Look::through): a storm's little.
    float cloudThrough = 0.18f;
    /// The clouds cast shadows of their own (the Sky's Cloud Shadows): the
    /// sun keeps its strength, held back only under them.
    bool cloudShadows = false;
};

/// A moment of the day.
struct Daylight
{
    /// The light the sun, the moon and the sky give the ground, as a Light
    /// shows it (its colour times its intensity, 1 a colour as it is); 0
    /// when below the horizon. In display terms, ready for a Light.
    Deki::Vector3 sun;
    Deki::Vector3 moon;
    /// The sky's light on what faces up, and the light off the ground on
    /// what faces down, for an ambient Light by sky and ground.
    Deki::Vector3 ambient;
    Deki::Vector3 ground;
    /// What the sky's radiance is multiplied by before it is tone mapped.
    float exposure = kSkyExposure;
    /// How much the eye has adjusted: 1 by day, up to Night Brightness.
    float adaptation = 1.0f;
    /// 0 by day, 1 once the sun is 14 degrees under the horizon: how much
    /// the stars show.
    float night = 0.0f;
};

/// How far into the night it is with the sun `sunHeight` up (its direction's
/// Y): 0 by day, rising through the dusk from 4 degrees under the horizon to
/// 1 at 14 degrees under it.
DEKI_SKY_API float NightAt(float sunHeight);

/// The moment with the sun towards `sun` and the moon towards `moon` (unit
/// vectors, Y up).
DEKI_SKY_API Daylight DaylightAt(const Atmosphere& air, const Deki::Vector3& sun, const Deki::Vector3& moon,
                                 const DaylightSettings& settings);

/// The light reaching the eye from `view` with the sun towards `sun` and the
/// moon towards `moon`, the moon's light `moonShare` of the sun's
/// (kMoonShare for a full moon).
DEKI_SKY_API Deki::Vector3 SkyRadiance(const Atmosphere& air, const Deki::Vector3& view, const Deki::Vector3& sun,
                                       const Deki::Vector3& moon, float moonShare, int steps);

/// `radiance` as it shows on the screen, 0 to 1 a channel: times `exposure`,
/// its brightness tone mapped (1 - e^-x) keeping its hue, and in sRGB.
DEKI_SKY_API Deki::Vector3 ToDisplay(const Deki::Vector3& radiance, float exposure);

/// How bright a colour is to the eye (Rec. 709).
inline float Luminance(const Deki::Vector3& c)
{
    return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
}

}  // namespace DekiSky
