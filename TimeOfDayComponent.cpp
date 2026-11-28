#include "TimeOfDayComponent.h"

#include "Atmosphere.h"

#include "deki-rendering/RenderingFeatures.h"
#ifdef DEKI_FEATURE_LIGHTS
#include "deki-rendering/Light.h"
#endif

#include <deki/Color.h>
#include <deki/Object.h>
#include <deki/Time.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace DekiSky
{
namespace
{
constexpr float kDaysInYear = 365.0f;

#ifdef DEKI_FEATURE_LIGHTS
/// The scene's first active Light of `type`.
DekiRendering::Light* FirstLight(const Deki::Object* owner, DekiRendering::LightType type)
{
    static std::vector<const DekiRendering::Light*> s_Found;
    DekiRendering::Light::InScene(owner ? owner->GetOwnerScene() : nullptr, s_Found);
    for (const DekiRendering::Light* light : s_Found)
    {
        if (light->type == type)
        {
            return const_cast<DekiRendering::Light*>(light);
        }
    }
    return nullptr;
}

/// Gives `light` the colour and intensity that make `value` (a colour times
/// an intensity, per channel), or no intensity when it is dark.
void Show(DekiRendering::Light& light, const Deki::Vector3& value)
{
    const float strongest = std::max({ value.x, value.y, value.z });
    if (strongest <= 1e-4f)
    {
        light.intensity = 0.0f;
        return;
    }
    const auto channel = [&](float v)
    { return static_cast<uint8_t>(std::lround(std::min(std::max(v / strongest, 0.0f), 1.0f) * 255.0f)); };
    light.color = Deki::Color(channel(value.x), channel(value.y), channel(value.z));
    light.intensity = std::min(strongest, 8.0f);
}

/// Points a directional `light` towards `toward`: from there it shines.
void PointFrom(DekiRendering::Light& light, const Deki::Vector3& toward)
{
    // Never from under the horizon: by then it gives no light, and a light
    // from below would show on the undersides of things as it fades.
    constexpr float kLowest = 2.0f;
    const float pitch = std::asin(std::min(std::max(toward.y, -1.0f), 1.0f)) / kDegrees;
    light.type = DekiRendering::LightType::Directional;
    light.pitch = std::max(pitch, kLowest);
    light.yaw = std::atan2(-toward.x, toward.z) / kDegrees;
}
#endif

}  // namespace

bool TimeOfDayComponent::Inputs::operator==(const Inputs& o) const
{
    return hour == o.hour && latitude == o.latitude && north == o.north && sunStrength == o.sunStrength &&
           ambientStrength == o.ambientStrength && nightBrightness == o.nightBrightness && moonAge == o.moonAge &&
           moon == o.moon && dayOfYear == o.dayOfYear && sun == o.sun && ambient == o.ambient;
}

Deki::Vector3 TimeOfDayComponent::SunDirection() const
{
    return DirectionOf(SunPlace(hour, static_cast<float>(dayOfYear), latitude * kDegrees), north * kDegrees);
}

Deki::Vector3 TimeOfDayComponent::MoonDirection() const
{
    if (moon == MoonCycle::Full)
    {
        return SunDirection() * -1.0f;
    }
    // moonAge is the age at noon; the moon ages with the hour.
    const float age = moonAge + (hour - 12.0f) / 24.0f;
    return DirectionOf(MoonPlace(hour, static_cast<float>(dayOfYear), age, latitude * kDegrees), north * kDegrees);
}

float TimeOfDayComponent::MoonLight() const
{
    return moon == MoonCycle::Full ? 1.0f : MoonBrightness(SunDirection().Dot(MoonDirection()));
}

float TimeOfDayComponent::StarAngle() const
{
    return StarTurn(hour, static_cast<float>(dayOfYear));
}

DaylightSettings TimeOfDayComponent::Settings() const
{
    DaylightSettings settings;
    settings.sunStrength = sunStrength;
    settings.ambientStrength = ambientStrength;
    settings.nightBrightness = nightBrightness;
    settings.moonBrightness = MoonLight();
    return settings;
}

void TimeOfDayComponent::Update()
{
    if (dayLength <= 0.0f)
    {
        return;
    }
    const float seconds = Deki::Time::GetDeltaTimeF() / 1000.0f;
    hour += seconds * 24.0f / (dayLength * 60.0f);
    while (hour >= 24.0f)
    {
        hour -= 24.0f;
        dayOfYear = dayOfYear % static_cast<int32_t>(kDaysInYear) + 1;
        moonAge = std::fmod(moonAge + 1.0f, kSynodicMonth);
    }
    // The picture changes by itself, so a view that draws only on a change
    // keeps drawing.
    Deki::Time::NoteTimeDrivenFrame();
}

void TimeOfDayComponent::RuntimeUpdate(float deltaTime)
{
    (void)deltaTime;
    LightScene();
}

void TimeOfDayComponent::LightScene()
{
#ifdef DEKI_FEATURE_LIGHTS
    DekiRendering::Light* sun = sunLight.Get();
    if (!sun)
    {
        sun = FirstLight(GetOwner(), DekiRendering::LightType::Directional);
    }
    DekiRendering::Light* ambient = ambientLight.Get();
    if (!ambient)
    {
        ambient = FirstLight(GetOwner(), DekiRendering::LightType::Ambient);
    }

    const Inputs now{ hour,    latitude, north,     sunStrength, ambientStrength, nightBrightness,
                      moonAge, moon,     dayOfYear, sun,         ambient };
    if (m_HasApplied && now == m_Applied)
    {
        return;
    }
    m_Applied = now;
    m_HasApplied = true;

    const Deki::Vector3 toSun = SunDirection();
    const Deki::Vector3 toMoon = MoonDirection();
    const Daylight light = DaylightAt(EarthAtmosphere(), toSun, toMoon, Settings());
    if (sun)
    {
        // One Light is the sun and the moon, whichever gives more light, so
        // the scene keeps its shadows all night.
        const bool sunWins = Luminance(light.sun) >= Luminance(light.moon);
        PointFrom(*sun, sunWins ? toSun : toMoon);
        Show(*sun, sunWins ? light.sun : light.moon);
    }
    if (ambient)
    {
        Show(*ambient, light.ambient);
    }
#endif
}

}  // namespace DekiSky
