// A day's light: the high sun at the strength asked for and nearly white,
// the low sun warm and weaker, nothing from a sun under the horizon, the moon
// at night, the eye adjusting as it gets dark, the stars only at night, and
// the sky's colours as a screen shows them.

#include "Daylight.h"
#include "SunPath.h"

#include <gtest/gtest.h>

#include <cmath>

namespace
{

using DekiSky::Daylight;
using DekiSky::DaylightAt;
using DekiSky::DaylightSettings;
using DekiSky::kDegrees;
using DekiSky::Luminance;

Deki::Vector3 Up(float degrees)
{
    return Deki::Vector3(std::cos(degrees * kDegrees), std::sin(degrees * kDegrees), 0.0f);
}

Daylight At(float sunDegrees, const DaylightSettings& settings = {})
{
    const Deki::Vector3 sun = Up(sunDegrees);
    return DaylightAt(DekiSky::EarthAtmosphere(), sun, sun * -1.0f, settings);
}

TEST(Daylight, TheHighSunIsAsStrongAsAskedAndNearlyWhite)
{
    DaylightSettings settings;
    settings.sunStrength = 1.3f;
    const Daylight noon = At(60.0f, settings);
    EXPECT_NEAR(Luminance(noon.sun), 1.3f, 0.06f);
    EXPECT_LT(noon.sun.x / noon.sun.z, 1.15f);
    EXPECT_GT(noon.sun.x / noon.sun.z, 0.95f);
    EXPECT_FLOAT_EQ(noon.adaptation, 1.0f);
    EXPECT_FLOAT_EQ(noon.night, 0.0f);
}

TEST(Daylight, TheLowSunIsWarmer)
{
    const Daylight noon = At(60.0f);
    const Daylight evening = At(4.0f);
    EXPECT_GT(evening.sun.x / evening.sun.z, noon.sun.x / noon.sun.z * 1.3f);
    EXPECT_GT(evening.sun.x, evening.sun.y);
    EXPECT_GT(evening.sun.y, evening.sun.z);
}

TEST(Daylight, ASunUnderTheHorizonGivesNoLightAndTheMoonDoes)
{
    const Daylight night = At(-30.0f);
    EXPECT_EQ(Luminance(night.sun), 0.0f);
    EXPECT_GT(Luminance(night.moon), 0.0f);
    EXPECT_GT(Luminance(night.ambient), 0.0f);
    // A dim light, bluer than the day's.
    EXPECT_LT(Luminance(night.moon), Luminance(At(60.0f).sun) * 0.5f);
    EXPECT_GT(night.moon.z, night.moon.x);
}

TEST(Daylight, TheGroundThrowsBackItsShareOfTheLight)
{
    DaylightSettings black;
    black.groundAlbedo = Deki::Vector3(0.0f, 0.0f, 0.0f);
    DaylightSettings green;
    green.groundAlbedo = Deki::Vector3(0.05f, 0.2f, 0.05f);
    const Daylight none = At(60.0f, black);
    const Daylight grass = At(60.0f, green);
    EXPECT_EQ(Luminance(none.ground), 0.0f) << "black ground throws nothing back";
    EXPECT_GT(grass.ground.y, grass.ground.x * 1.5f) << "the ground's colour";
    EXPECT_GT(Luminance(At(60.0f).ground), Luminance(At(5.0f).ground)) << "less light as the sun sinks";
    EXPECT_EQ(Luminance(grass.ambient), Luminance(none.ambient)) << "the sky's light is the same";
}

TEST(Daylight, CloudsHoldBackTheSunAndLightTheShadeGrey)
{
    DaylightSettings overcast;
    overcast.cloudShade = 0.9f;
    const Daylight clear = At(60.0f);
    const Daylight grey = At(60.0f, overcast);
    EXPECT_LT(Luminance(grey.sun), Luminance(clear.sun) * 0.5f) << "little sun gets through";
    // About as bright in the shade as a clear day, and greyer.
    EXPECT_GT(Luminance(grey.ambient), Luminance(clear.ambient) * 0.7f);
    EXPECT_LT(Luminance(grey.ambient), Luminance(clear.ambient) * 1.6f);
    EXPECT_LT(grey.ambient.z / grey.ambient.x, clear.ambient.z / clear.ambient.x);
    EXPECT_LT(Luminance(grey.ground), Luminance(clear.ground)) << "less light on the ground";
}

TEST(Daylight, AStormIsDarkerThanAnOvercastDay)
{
    DaylightSettings overcast;
    overcast.cloudShade = 0.9f;
    DaylightSettings storm = overcast;
    storm.cloudThrough = 0.05f;
    EXPECT_LT(Luminance(At(60.0f, storm).ambient), Luminance(At(60.0f, overcast).ambient) * 0.6f);
}

TEST(Daylight, TheEyeAdjustsAsItGetsDarkUpToNightBrightness)
{
    DaylightSettings settings;
    settings.nightBrightness = 40.0f;
    float last = 0.0f;
    for (float degrees : { 60.0f, 20.0f, 5.0f, 0.0f, -4.0f, -8.0f })
    {
        const Daylight now = At(degrees, settings);
        EXPECT_GE(now.adaptation, last) << degrees;
        EXPECT_FLOAT_EQ(now.exposure, DekiSky::kSkyExposure * now.adaptation);
        last = now.adaptation;
    }
    // The moon lights the night: the eye adjusts only as far as that needs,
    // and never past Night Brightness.
    EXPECT_GT(At(-40.0f, settings).adaptation, 10.0f);
    settings.nightBrightness = 10.0f;
    EXPECT_FLOAT_EQ(At(-40.0f, settings).adaptation, 10.0f);
    settings.nightBrightness = 1.0f;
    EXPECT_FLOAT_EQ(At(-40.0f, settings).adaptation, 1.0f);
}

TEST(Daylight, NightLightLiftsTheNightAndLeavesTheDay)
{
    DaylightSettings lifted;
    lifted.nightLight = 4.0f;
    const Daylight night = At(-40.0f);
    const Daylight nightLifted = At(-40.0f, lifted);
    EXPECT_FLOAT_EQ(nightLifted.adaptation, night.adaptation * 4.0f);
    // A light multiplies colours already in sRGB: four times the light is 4^(1/2.2) times its value.
    const float asLight = std::pow(4.0f, 1.0f / 2.2f);
    EXPECT_NEAR(Luminance(nightLifted.ambient), Luminance(night.ambient) * asLight, Luminance(night.ambient) * 0.01f);
    // By day it changes nothing, and it comes in with the dusk.
    EXPECT_FLOAT_EQ(At(30.0f, lifted).adaptation, At(30.0f).adaptation);
    const float dusk = At(-9.0f, lifted).adaptation / At(-9.0f).adaptation;
    EXPECT_GT(dusk, 1.0f);
    EXPECT_LT(dusk, 4.0f);
}

TEST(Daylight, TheStarsComeOutOnlyAtNight)
{
    EXPECT_FLOAT_EQ(At(10.0f).night, 0.0f);
    EXPECT_FLOAT_EQ(At(-2.0f).night, 0.0f);
    const float dusk = At(-9.0f).night;
    EXPECT_GT(dusk, 0.0f);
    EXPECT_LT(dusk, 1.0f);
    EXPECT_FLOAT_EQ(At(-20.0f).night, 1.0f);
}

TEST(Daylight, NightAtIsTheNightOfTheMoment)
{
    for (float degrees : { 30.0f, -2.0f, -9.0f, -20.0f })
    {
        EXPECT_FLOAT_EQ(DekiSky::NightAt(std::sin(degrees * kDegrees)), At(degrees).night) << degrees;
    }
}

TEST(Daylight, TheSkyShowsOnTheScreenAsAClearBlueByDay)
{
    const Deki::Vector3 sun = Up(60.0f);
    const Deki::Vector3 zenith = DekiSky::SkyRadiance(DekiSky::EarthAtmosphere(), Deki::Vector3(0.0f, 1.0f, 0.0f), sun,
                                                      sun * -1.0f, DekiSky::kMoonShare, 24);
    const Deki::Vector3 shown = DekiSky::ToDisplay(zenith, DekiSky::kSkyExposure);
    EXPECT_GT(shown.z, shown.y);
    EXPECT_GT(shown.y, shown.x);
    EXPECT_GT(shown.z, 0.6f);
    EXPECT_LT(shown.x, 0.6f);
    // Nothing beyond what a screen can show.
    EXPECT_LE(DekiSky::ToDisplay(Deki::Vector3(100.0f, 100.0f, 100.0f), 100.0f).x, 1.0f);
    EXPECT_EQ(DekiSky::ToDisplay(Deki::Vector3(0.0f, 0.0f, 0.0f), 10.0f).x, 0.0f);
}

TEST(Daylight, ADimMoonGivesLessLightAndTheEyeAdjustsMore)
{
    DaylightSettings full;
    DaylightSettings thin;
    thin.moonBrightness = 0.05f;
    DaylightSettings none;
    none.moonBrightness = 0.0f;
    const Daylight a = At(-30.0f, full);
    const Daylight b = At(-30.0f, thin);
    const Daylight c = At(-30.0f, none);
    EXPECT_LT(Luminance(b.moon), Luminance(a.moon) * 0.5f);
    EXPECT_EQ(Luminance(c.moon), 0.0f);
    EXPECT_GT(b.adaptation, a.adaptation);
    // With no moon the eye adjusts as far as it can.
    EXPECT_FLOAT_EQ(c.adaptation, none.nightBrightness);
}

TEST(Daylight, TheNightSkyIsDarkButNotBlack)
{
    const Daylight night = At(-30.0f);
    const Deki::Vector3 sun = Up(-30.0f);
    const Deki::Vector3 zenith = DekiSky::SkyRadiance(DekiSky::EarthAtmosphere(), Deki::Vector3(0.0f, 1.0f, 0.0f), sun,
                                                      sun * -1.0f, DekiSky::kMoonShare, 24);
    const Deki::Vector3 shown = DekiSky::ToDisplay(zenith, night.exposure);
    EXPECT_GT(shown.z, 0.05f);
    EXPECT_LT(shown.z, 0.5f);
    EXPECT_GT(shown.z, shown.x);
}

}  // namespace
