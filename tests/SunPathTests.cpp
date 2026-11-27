// Where the sun goes: due south at noon north of the tropics, as high as the
// latitude allows on the equinox, up at six and down at six that day, longer
// days in summer, and the world's north and east the way the header says.

#include "SunPath.h"

#include <gtest/gtest.h>

#include <cmath>

namespace
{

using DekiSky::DirectionOf;
using DekiSky::kDegrees;
using DekiSky::kPi;
using DekiSky::SunPlace;

constexpr float kMarchEquinox = 81.0f;  // where the declination fit crosses 0
constexpr float kJuneSolstice = 172.0f;
constexpr float kDecemberSolstice = 355.0f;

/// The hour the sun crosses the horizon between `from` and `to`, found by
/// halving.
float CrossingHour(float from, float to, float day, float latitude)
{
    const bool risingFirst = SunPlace(from, day, latitude).elevation < 0.0f;
    for (int i = 0; i < 40; ++i)
    {
        const float middle = 0.5f * (from + to);
        const bool below = SunPlace(middle, day, latitude).elevation < 0.0f;
        if (below == risingFirst)
        {
            from = middle;
        }
        else
        {
            to = middle;
        }
    }
    return 0.5f * (from + to);
}

TEST(SunPath, AtNoonTheSunIsDueSouthNorthOfTheTropics)
{
    for (float day : { kMarchEquinox, kJuneSolstice, kDecemberSolstice })
    {
        const DekiSky::SkyPlace noon = SunPlace(12.0f, day, 45.0f * kDegrees);
        EXPECT_NEAR(noon.azimuth, kPi, 1e-4f) << "day " << day;
    }
    // And due north south of them.
    const DekiSky::SkyPlace south = SunPlace(12.0f, kJuneSolstice, -35.0f * kDegrees);
    EXPECT_NEAR(std::fmod(south.azimuth + kPi, 2.0f * kPi) - kPi, 0.0f, 1e-4f);
}

TEST(SunPath, OnTheEquinoxTheNoonSunIsAsHighAsTheLatitudeAllows)
{
    for (float latitude : { 0.0f, 20.0f, 40.0f, 60.0f })
    {
        const DekiSky::SkyPlace noon = SunPlace(12.0f, kMarchEquinox, latitude * kDegrees);
        // Within half a degree: the declination formula is a fit.
        EXPECT_NEAR(noon.elevation / kDegrees, 90.0f - latitude, 0.5f) << "latitude " << latitude;
    }
}

TEST(SunPath, OnTheEquinoxTheSunRisesAtSixAndSetsAtSix)
{
    const float latitude = 40.0f * kDegrees;
    EXPECT_NEAR(CrossingHour(3.0f, 9.0f, kMarchEquinox, latitude), 6.0f, 0.05f);
    EXPECT_NEAR(CrossingHour(15.0f, 21.0f, kMarchEquinox, latitude), 18.0f, 0.05f);
}

TEST(SunPath, SummerDaysAreLongerThanWinterDays)
{
    const float latitude = 50.0f * kDegrees;
    const auto length = [&](float day)
    { return CrossingHour(12.0f, 23.9f, day, latitude) - CrossingHour(0.1f, 12.0f, day, latitude); };
    const float summer = length(kJuneSolstice);
    const float winter = length(kDecemberSolstice);
    // About 16 h and 8 h at 50 degrees north.
    EXPECT_NEAR(summer, 16.2f, 0.4f);
    EXPECT_NEAR(winter, 7.8f, 0.4f);
}

TEST(SunPath, TheSunRisesInTheEastAndSetsInTheWest)
{
    const float latitude = 40.0f * kDegrees;
    const DekiSky::SkyPlace morning = SunPlace(7.0f, kMarchEquinox, latitude);
    const DekiSky::SkyPlace evening = SunPlace(17.0f, kMarchEquinox, latitude);
    EXPECT_GT(morning.azimuth, 0.0f);
    EXPECT_LT(morning.azimuth, kPi);
    EXPECT_GT(evening.azimuth, kPi);
    EXPECT_LT(evening.azimuth, 2.0f * kPi);
}

TEST(SunPath, NorthIsMinusZAndEastIsPlusX)
{
    DekiSky::SkyPlace place;
    place.elevation = 0.0f;
    place.azimuth = 0.0f;
    const Deki::Vector3 north = DirectionOf(place, 0.0f);
    EXPECT_NEAR(north.z, -1.0f, 1e-6f);
    place.azimuth = 0.5f * kPi;
    const Deki::Vector3 east = DirectionOf(place, 0.0f);
    EXPECT_NEAR(east.x, 1.0f, 1e-6f);
    // Turning north by 90 degrees turns east with it.
    const Deki::Vector3 turned = DirectionOf(place, 0.5f * kPi);
    EXPECT_NEAR(turned.z, 1.0f, 1e-6f);
    place.elevation = 0.5f * kPi;
    EXPECT_NEAR(DirectionOf(place, 1.0f).y, 1.0f, 1e-6f);
}

TEST(SunPath, DirectionsAreUnitVectors)
{
    for (float hour = 0.0f; hour < 24.0f; hour += 1.7f)
    {
        const Deki::Vector3 d = DirectionOf(SunPlace(hour, 100.0f, 30.0f * kDegrees), 0.3f);
        EXPECT_NEAR(d.Length(), 1.0f, 1e-5f);
    }
}

TEST(SunPath, TheStarsTurnOnceADayAndAFourMinutesMore)
{
    // In a sidereal day of 23 h 56 min the stars come back where they were.
    const float start = DekiSky::StarTurn(20.0f, 100.0f);
    const float nextNight = DekiSky::StarTurn(20.0f - 4.0f / 60.0f, 101.0f);
    const float wrapped = std::remainder(nextNight - start, 2.0f * kPi);
    EXPECT_NEAR(wrapped, 0.0f, 0.002f);
}

}  // namespace
