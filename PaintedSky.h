#pragma once

// The Stylized look's sky: colours picked by hand for each part of the day,
// not worked out from the light through the air. A deep blue overhead fading
// to a pale horizon by day, a warm band towards a low sun, and a dark blue
// night with a soft glow round the moon, as painted skies in games are.

#include <deki/Vector.h>

namespace DekiSky
{

/// The painted sky of a moment: the sun along `sun` and the moon along
/// `moon` (unit length, in the world), `moonLight` how bright the moon is
/// for its phase, 1 when full. What does not depend on where one looks is
/// worked out once, here.
class PaintedSky
{
public:
    PaintedSky(const Deki::Vector3& sun, const Deki::Vector3& moon, float moonLight);

    /// Its colour along `direction` (unit length, in the world): a colour to
    /// show, 0 to 1 a channel, already sRGB.
    Deki::Vector3 At(const Deki::Vector3& direction) const;

private:
    Deki::Vector3 m_Sun;
    Deki::Vector3 m_Moon;
    Deki::Vector3 m_Zenith;
    Deki::Vector3 m_Toward;
    Deki::Vector3 m_Away;
    Deki::Vector3 m_Glow;
    Deki::Vector3 m_MoonGlow;
    float m_SunLevel = 0.0f;
};

/// The painted sun's colour: warm white high up, orange low down.
Deki::Vector3 PaintedSunOf(const Deki::Vector3& sun);

}  // namespace DekiSky
