// The sky's grid and table: a place and its direction go both ways, the grid
// is finest near the sun and the horizon, a table is worked out a few rows at
// a time into the copy behind and only then shown, and reads between its
// entries land between them.

#include "SkyGrid.h"
#include "SkyTable.h"

#include <gtest/gtest.h>

#include <cmath>

namespace
{

using DekiSky::GridDirection;
using DekiSky::GridPlace;
using DekiSky::kDegrees;
using DekiSky::SkyTable;

/// A moment with the sun `sunCos` up towards +X and a full moon opposite.
SkyTable::Moment Moment(float sunCos, float exposure = DekiSky::kSkyExposure)
{
    SkyTable::Moment moment;
    moment.sun = Deki::Vector3(std::sqrt(1.0f - sunCos * sunCos), sunCos, 0.0f);
    moment.moon = moment.sun * -1.0f;
    moment.exposure = exposure;
    return moment;
}

TEST(SkyGrid, APlaceAndItsDirectionGoBothWays)
{
    const Deki::Vector3 sun = Deki::Vector3(0.3f, 0.4f, -0.8f).Normalized();
    Deki::Vector3 towardSun;
    Deki::Vector3 side;
    DekiSky::SunFrame(sun, towardSun, side);
    for (float across = -0.95f; across < 1.0f; across += 0.17f)
    {
        for (float up = 0.03f; up < 1.0f; up += 0.11f)
        {
            const Deki::Vector3 d = GridDirection(across, up, towardSun, side);
            EXPECT_NEAR(d.Length(), 1.0f, 1e-5f);
            float backAcross = 0.0f;
            float backUp = 0.0f;
            GridPlace(d, towardSun, side, backAcross, backUp);
            EXPECT_NEAR(backAcross, across, 1e-4f);
            EXPECT_NEAR(backUp, up, 1e-4f);
        }
    }
}

TEST(SkyGrid, ZeroAcrossLooksTowardsTheSunAndHalfUpAtTheHorizon)
{
    const Deki::Vector3 sun = Deki::Vector3(0.0f, 0.5f, 1.0f).Normalized();
    Deki::Vector3 towardSun;
    Deki::Vector3 side;
    DekiSky::SunFrame(sun, towardSun, side);
    const Deki::Vector3 ahead = GridDirection(0.0f, 0.5f, towardSun, side);
    EXPECT_NEAR(ahead.z, 1.0f, 1e-6f);
    EXPECT_NEAR(GridDirection(0.3f, 1.0f, towardSun, side).y, 1.0f, 1e-6f);
    EXPECT_NEAR(GridDirection(0.3f, 0.0f, towardSun, side).y, -1.0f, 1e-6f);
}

TEST(SkyGrid, TheGridIsFinestNearTheSunAndTheHorizon)
{
    const float nearSun = DekiSky::AroundOf(0.1f) - DekiSky::AroundOf(0.0f);
    const float farSide = DekiSky::AroundOf(1.0f) - DekiSky::AroundOf(0.9f);
    EXPECT_LT(nearSun * 5.0f, farSide);
    const float nearHorizon = DekiSky::ElevationOf(0.55f) - DekiSky::ElevationOf(0.5f);
    const float nearZenith = DekiSky::ElevationOf(1.0f) - DekiSky::ElevationOf(0.95f);
    EXPECT_LT(nearHorizon * 5.0f, nearZenith);
    EXPECT_NEAR(DekiSky::ElevationOf(DekiSky::UpOf(10.0f * kDegrees)), 10.0f * kDegrees, 1e-5f);
}

TEST(SkyTable, ANewSkyIsWorkedOutBehindAndShownWhenDone)
{
    SkyTable table;
    ASSERT_TRUE(table.Resize(9, 9));
    EXPECT_FALSE(table.HasFront());
    table.Aim(Moment(0.8f));
    EXPECT_TRUE(table.Work(DekiSky::EarthAtmosphere(), 8, 0));
    ASSERT_TRUE(table.HasFront());
    const uint32_t noonZenith = table.At(4, 8);

    // An evening sky, a few rows at a time: the noon one stays in front.
    table.Aim(Moment(0.05f));
    EXPECT_TRUE(table.Busy());
    EXPECT_FALSE(table.Work(DekiSky::EarthAtmosphere(), 8, 4));
    EXPECT_EQ(table.At(4, 8), noonZenith);
    EXPECT_TRUE(table.Work(DekiSky::EarthAtmosphere(), 8, 5));
    EXPECT_FALSE(table.Busy());
    EXPECT_NE(table.At(4, 8), noonZenith);
    EXPECT_NEAR(table.Front().sun.y, 0.05f, 1e-6f);
}

TEST(SkyTable, ALightMovingEveryFrameStillGetsASky)
{
    SkyTable table;
    ASSERT_TRUE(table.Resize(9, 9));
    table.Aim(Moment(0.8f));
    ASSERT_TRUE(table.Work(DekiSky::EarthAtmosphere(), 8, 0));
    // The sun going down a little every frame, three rows worked out a
    // frame: a sky comes to the front every third frame, never more than
    // that far behind.
    int shown = 0;
    float up = 0.8f;
    for (int frame = 0; frame < 30; ++frame)
    {
        up -= 0.02f;
        table.Aim(Moment(up));
        shown += table.Work(DekiSky::EarthAtmosphere(), 8, 3) ? 1 : 0;
    }
    EXPECT_GE(shown, 9);
    EXPECT_NEAR(table.Front().sun.y, up, 0.07f);
}

TEST(SkyTable, AimingAtTheSameSkyAgainWorksNothingOut)
{
    SkyTable table;
    ASSERT_TRUE(table.Resize(5, 5));
    table.Aim(Moment(0.5f));
    table.Work(DekiSky::EarthAtmosphere(), 8, 0);
    table.Aim(Moment(0.5f + 0.00001f, DekiSky::kSkyExposure * 1.001f));
    EXPECT_FALSE(table.Busy());
}

TEST(SkyTable, ReadsBetweenEntriesLandBetweenThem)
{
    SkyTable table;
    ASSERT_TRUE(table.Resize(5, 5));
    table.Aim(Moment(0.5f));
    table.Work(DekiSky::EarthAtmosphere(), 8, 0);
    // Column 3 of 5 is across 0.5, column 4 across 1.
    const float a = static_cast<float>(table.At(3, 3) & 0xFF) / 255.0f;
    const float b = static_cast<float>(table.At(4, 3) & 0xFF) / 255.0f;
    EXPECT_NEAR(table.Sample(0.5f, 0.75f).x, a, 1e-5f);
    EXPECT_NEAR(table.Sample(0.75f, 0.75f).x, 0.5f * (a + b), 1e-5f);
    // With both lights in the sun's plane the sky is the same either side.
    EXPECT_NEAR(table.Sample(-0.75f, 0.75f).x, table.Sample(0.75f, 0.75f).x, 2.0f / 255.0f);
}

TEST(SkyTable, AMoonOffTheSunsPlaneLightsOneSideMore)
{
    SkyTable table;
    ASSERT_TRUE(table.Resize(9, 9));
    // Night: the sun far down, the moon 30 degrees up towards +Z (across
    // 0.71, up 0.79).
    SkyTable::Moment moment = Moment(-0.8f, 300.0f);
    moment.moon = Deki::Vector3(0.0f, 0.5f, 0.866f);
    table.Aim(moment);
    table.Work(DekiSky::EarthAtmosphere(), 8, 0);
    const float towardMoon = DekiSky::Luminance(table.Sample(0.71f, 0.79f));
    const float awayFromMoon = DekiSky::Luminance(table.Sample(-0.71f, 0.79f));
    EXPECT_GT(towardMoon, awayFromMoon * 1.2f);
}

}  // namespace
