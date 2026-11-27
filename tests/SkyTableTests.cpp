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
    table.Aim({ 0.8f, DekiSky::kSkyExposure });
    EXPECT_TRUE(table.Work(DekiSky::EarthAtmosphere(), 8, 0));
    ASSERT_TRUE(table.HasFront());
    const uint32_t noonZenith = table.At(0, 8);

    // An evening sky, a few rows at a time: the noon one stays in front.
    table.Aim({ 0.05f, DekiSky::kSkyExposure });
    EXPECT_TRUE(table.Busy());
    EXPECT_FALSE(table.Work(DekiSky::EarthAtmosphere(), 8, 4));
    EXPECT_EQ(table.At(0, 8), noonZenith);
    EXPECT_TRUE(table.Work(DekiSky::EarthAtmosphere(), 8, 5));
    EXPECT_FALSE(table.Busy());
    EXPECT_NE(table.At(0, 8), noonZenith);
    EXPECT_NEAR(table.Front().sunCos, 0.05f, 1e-6f);
}

TEST(SkyTable, AimingAtTheSameSkyAgainWorksNothingOut)
{
    SkyTable table;
    ASSERT_TRUE(table.Resize(5, 5));
    table.Aim({ 0.5f, DekiSky::kSkyExposure });
    table.Work(DekiSky::EarthAtmosphere(), 8, 0);
    table.Aim({ 0.5f + 0.0001f, DekiSky::kSkyExposure * 1.001f });
    EXPECT_FALSE(table.Busy());
}

TEST(SkyTable, ReadsBetweenEntriesLandBetweenThem)
{
    SkyTable table;
    ASSERT_TRUE(table.Resize(5, 5));
    table.Aim({ 0.5f, DekiSky::kSkyExposure });
    table.Work(DekiSky::EarthAtmosphere(), 8, 0);
    const float a = static_cast<float>(table.At(1, 3) & 0xFF) / 255.0f;
    const float b = static_cast<float>(table.At(2, 3) & 0xFF) / 255.0f;
    EXPECT_NEAR(table.Sample(0.25f, 0.75f).x, a, 1e-5f);
    EXPECT_NEAR(table.Sample(0.375f, 0.75f).x, 0.5f * (a + b), 1e-5f);
    // The far side one way is the far side the other.
    EXPECT_NEAR(table.Sample(-0.375f, 0.75f).x, table.Sample(0.375f, 0.75f).x, 1e-6f);
}

}  // namespace
