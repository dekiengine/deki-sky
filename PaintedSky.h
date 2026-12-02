#pragma once

// The Stylized look's sky: colours picked by hand for each part of the day,
// not worked out from the light through the air. A deep blue overhead fading
// to a pale horizon by day, a warm band towards a low sun, and a dark blue
// night, as painted skies in games are.

#include <deki/Vector.h>

namespace DekiSky
{

/// The painted sky's colour along `direction` (unit length, in the world),
/// the sun along `sun`: a colour to show, 0 to 1 a channel, already sRGB.
Deki::Vector3 PaintedSkyAt(const Deki::Vector3& direction, const Deki::Vector3& sun);

/// The painted sun's colour: warm white high up, orange low down.
Deki::Vector3 PaintedSunOf(const Deki::Vector3& sun);

}  // namespace DekiSky
