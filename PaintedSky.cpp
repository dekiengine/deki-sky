#include "PaintedSky.h"

#include <algorithm>
#include <cmath>

namespace DekiSky
{
namespace
{

/// The painted sky with the sun at one height: its colour overhead, at the
/// horizon towards the sun and away from it, and the glow round the sun.
struct Key
{
    float sunHeight;  // the sun's direction's y
    Deki::Vector3 zenith;
    Deki::Vector3 toward;
    Deki::Vector3 away;
    Deki::Vector3 glow;
};

// From night to noon. Between two keys the colours ease from one to the next.
const Key kKeys[] = {
    { -0.30f, { 0.02f, 0.04f, 0.11f }, { 0.05f, 0.08f, 0.19f }, { 0.04f, 0.07f, 0.17f }, { 0.0f, 0.0f, 0.0f } },
    { -0.12f, { 0.07f, 0.10f, 0.28f }, { 0.40f, 0.26f, 0.42f }, { 0.12f, 0.14f, 0.32f }, { 0.30f, 0.12f, 0.22f } },
    { -0.02f, { 0.20f, 0.26f, 0.56f }, { 0.98f, 0.52f, 0.32f }, { 0.52f, 0.44f, 0.66f }, { 0.55f, 0.24f, 0.10f } },
    { 0.10f, { 0.33f, 0.53f, 0.82f }, { 1.00f, 0.80f, 0.55f }, { 0.62f, 0.74f, 0.92f }, { 0.42f, 0.28f, 0.12f } },
    { 0.35f, { 0.33f, 0.58f, 0.86f }, { 0.78f, 0.88f, 0.94f }, { 0.72f, 0.85f, 0.94f }, { 0.25f, 0.22f, 0.15f } },
    { 1.00f, { 0.31f, 0.56f, 0.86f }, { 0.76f, 0.87f, 0.94f }, { 0.72f, 0.85f, 0.94f }, { 0.20f, 0.20f, 0.15f } },
};
constexpr int kKeyCount = static_cast<int>(sizeof(kKeys) / sizeof(kKeys[0]));

Deki::Vector3 Mix(const Deki::Vector3& a, const Deki::Vector3& b, float t)
{
    return a + (b - a) * t;
}

/// The painted sky for a sun `sunHeight` high: the two keys round it, eased
/// between.
Key KeyAt(float sunHeight)
{
    if (sunHeight <= kKeys[0].sunHeight)
    {
        return kKeys[0];
    }
    for (int k = 1; k < kKeyCount; ++k)
    {
        if (sunHeight <= kKeys[k].sunHeight)
        {
            const Key& a = kKeys[k - 1];
            const Key& b = kKeys[k];
            float t = (sunHeight - a.sunHeight) / (b.sunHeight - a.sunHeight);
            t = t * t * (3.0f - 2.0f * t);
            return { sunHeight, Mix(a.zenith, b.zenith, t), Mix(a.toward, b.toward, t), Mix(a.away, b.away, t),
                     Mix(a.glow, b.glow, t) };
        }
    }
    return kKeys[kKeyCount - 1];
}

}  // namespace

Deki::Vector3 PaintedSkyAt(const Deki::Vector3& direction, const Deki::Vector3& sun)
{
    const Key key = KeyAt(sun.y);
    // Towards the sun round the horizon, 0 away to 1 towards it, gathered
    // close to it so the warm colours stay on its side.
    const float level = std::sqrt(direction.x * direction.x + direction.z * direction.z);
    const float sunLevel = std::sqrt(sun.x * sun.x + sun.z * sun.z);
    float facing = 0.5f;
    if (level > 1e-4f && sunLevel > 1e-4f)
    {
        facing = (direction.x * sun.x + direction.z * sun.z) / (level * sunLevel) * 0.5f + 0.5f;
    }
    const Deki::Vector3 horizon = Mix(key.away, key.toward, facing * facing * facing);
    Deki::Vector3 colour;
    if (direction.y >= 0.0f)
    {
        // A thin pale band at the horizon, the zenith's blue most of the way
        // up.
        const float below = 1.0f - direction.y;
        const float up = 1.0f - below * below * below;
        colour = Mix(horizon, key.zenith, up);
    }
    else
    {
        // Under the horizon a little darker, as the haze over the ground.
        colour = horizon * (1.0f - 0.25f * std::min(-direction.y * 3.0f, 1.0f));
    }
    // The glow round the sun: a wide soft one and a tighter bright one.
    const float toSun = std::max(direction.Dot(sun), 0.0f);
    const float toSun4 = toSun * toSun * toSun * toSun;
    const float toSun16 = toSun4 * toSun4 * toSun4 * toSun4;
    colour = colour + key.glow * (toSun4 * 0.4f + toSun16 * 0.6f);
    return Deki::Vector3(std::min(colour.x, 1.0f), std::min(colour.y, 1.0f), std::min(colour.z, 1.0f));
}

Deki::Vector3 PaintedSunOf(const Deki::Vector3& sun)
{
    float t = std::min(std::max((sun.y + 0.02f) / 0.32f, 0.0f), 1.0f);
    t = t * t * (3.0f - 2.0f * t);
    return Mix(Deki::Vector3(1.0f, 0.62f, 0.32f), Deki::Vector3(1.0f, 0.97f, 0.86f), t);
}

}  // namespace DekiSky
