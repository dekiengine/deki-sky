// The moon and the clouds: a new moon sits by the sun and a full moon
// opposite it, the moon rises about 50 minutes later each day, a half moon
// gives about a tenth of a full one's light; the clouds' noise and billows
// tile, no cover makes a clear sky and full cover an overcast one, the side
// of a cloud turned from the sun is darker, thick cloud is greyer than thin
// under a high sun, and a sun just under the horizon lights the bases.

#include "CloudLayer.h"
#include "SunPath.h"

#include <gtest/gtest.h>

#include <cmath>
#include <memory>

namespace
{

using DekiSky::DirectionOf;
using DekiSky::kDegrees;
using DekiSky::kSynodicMonth;
using DekiSky::MoonPlace;
using DekiSky::SunPlace;

constexpr float kLatitude = 40.0f * kDegrees;

/// The angle between the sun and the moon, in degrees.
float Apart(float hour, float day, float age)
{
    const Deki::Vector3 sun = DirectionOf(SunPlace(hour, day, kLatitude), 0.0f);
    const Deki::Vector3 moon = DirectionOf(MoonPlace(hour, day, age, kLatitude), 0.0f);
    return std::acos(std::fmin(std::fmax(sun.Dot(moon), -1.0f), 1.0f)) / kDegrees;
}

/// The hour the moon is highest on `day`, its age that day at noon `age`.
float HighestHour(float day, float age)
{
    float best = 0.0f;
    float bestElevation = -10.0f;
    for (float hour = 0.0f; hour < 24.0f; hour += 0.01f)
    {
        const float elevation = MoonPlace(hour, day, age + (hour - 12.0f) / 24.0f, kLatitude).elevation;
        if (elevation > bestElevation)
        {
            bestElevation = elevation;
            best = hour;
        }
    }
    return best;
}

TEST(Moon, ANewMoonSitsByTheSunAndAFullMoonOppositeIt)
{
    for (float day : { 30.0f, 172.0f, 300.0f })
    {
        // Off the ecliptic by up to its tilt, and the sun's own fit differs a little.
        EXPECT_LT(Apart(10.0f, day, 0.0f), 7.0f) << day;
        EXPECT_GT(Apart(10.0f, day, kSynodicMonth * 0.5f), 173.0f) << day;
        EXPECT_NEAR(Apart(10.0f, day, kSynodicMonth * 0.25f), 90.0f, 7.0f) << day;
    }
}

TEST(Moon, TheMoonRisesAbout50MinutesLaterEachDay)
{
    const float today = HighestHour(100.0f, 10.0f);
    const float tomorrow = HighestHour(101.0f, 11.0f);
    EXPECT_NEAR((tomorrow - today) * 60.0f, 50.0f, 15.0f);
}

TEST(Moon, AHalfMoonGivesAboutATenthOfAFullMoonsLight)
{
    EXPECT_NEAR(DekiSky::MoonBrightness(-1.0f), 1.0f, 1e-5f);
    const float half = DekiSky::MoonBrightness(0.0f);
    EXPECT_GT(half, 0.06f);
    EXPECT_LT(half, 0.14f);
    EXPECT_LT(DekiSky::MoonBrightness(0.95f), 0.01f);
}

TEST(Clouds, TheNoiseTiles)
{
    for (float x = 0.1f; x < 4.0f; x += 0.37f)
    {
        for (float y = 0.2f; y < 4.0f; y += 0.41f)
        {
            EXPECT_NEAR(DekiSky::TilingNoise(x, y, 4, 7u), DekiSky::TilingNoise(x + 4.0f, y - 4.0f, 4, 7u), 1e-5f);
            EXPECT_NEAR(DekiSky::TilingBillows(x, y, 4, 7u), DekiSky::TilingBillows(x + 4.0f, y - 4.0f, 4, 7u), 1e-5f);
        }
    }
}

/// The share of the layer the clouds cover with `cover`.
float Covered(DekiSky::CloudLayer& layer, float cover)
{
    DekiSky::CloudLayer::Light light;
    light.cover = cover;
    layer.Aim(light);
    layer.Work(0);
    float sum = 0.0f;
    for (int y = 0; y < DekiSky::CloudLayer::kSide; ++y)
    {
        for (int x = 0; x < DekiSky::CloudLayer::kSide; ++x)
        {
            sum += layer.CoverAt(x, y);
        }
    }
    return sum / static_cast<float>(DekiSky::CloudLayer::kSide * DekiSky::CloudLayer::kSide);
}

TEST(Clouds, NoCoverIsAClearSkyAndFullCoverOvercast)
{
    const std::unique_ptr<DekiSky::CloudLayer> layer = std::make_unique<DekiSky::CloudLayer>();
    ASSERT_TRUE(layer->Make());
    EXPECT_EQ(Covered(*layer, 0.0f), 0.0f);
    // About the share asked for.
    EXPECT_NEAR(Covered(*layer, 0.4f), 0.4f, 0.05f);
    EXPECT_GT(Covered(*layer, 1.0f), 0.95f);
}

TEST(Clouds, TheSideTurnedFromTheSunIsDarker)
{
    const std::unique_ptr<DekiSky::CloudLayer> layer = std::make_unique<DekiSky::CloudLayer>();
    ASSERT_TRUE(layer->Make());
    DekiSky::CloudLayer::Light light;
    light.toward = Deki::Vector3(1.0f, 0.2f, 0.0f).Normalized();
    light.beam = Deki::Vector3(1.0f, 0.8f, 0.6f);
    light.sky = Deki::Vector3(0.03f, 0.05f, 0.1f);
    // Dim enough that no colour reaches white, where shades would merge.
    light.exposure = 6.0f;
    light.cover = 0.6f;
    layer->Aim(light);
    layer->Work(0);
    // Along each row, cloud texels whose way to the sun (+X) is clear are
    // brighter on the whole than ones with cloud in the way.
    float clear = 0.0f;
    float shaded = 0.0f;
    int clearCount = 0;
    int shadedCount = 0;
    const uint8_t* pixels = layer->Pixels();
    for (int y = 0; y < DekiSky::CloudLayer::kSide; ++y)
    {
        for (int x = 0; x < DekiSky::CloudLayer::kSide; ++x)
        {
            if (layer->CoverAt(x, y) < 0.9f)
            {
                continue;
            }
            const float red = pixels[(y * DekiSky::CloudLayer::kSide + x) * 4] / 255.0f;
            if (layer->CoverAt(x + 3, y) < 0.05f)
            {
                clear += red;
                ++clearCount;
            }
            else if (layer->CoverAt(x + 3, y) > 0.9f)
            {
                shaded += red;
                ++shadedCount;
            }
        }
    }
    ASSERT_GT(clearCount, 10);
    ASSERT_GT(shadedCount, 10);
    EXPECT_GT(clear / clearCount, shaded / shadedCount * 1.1f);
}

/// How bright the layer's cloud is on the whole, red green and blue added,
/// over texels whose shape is between `from` and `to` (0 to 255).
float BrightnessOf(const DekiSky::CloudLayer& layer, int from, int to)
{
    float sum = 0.0f;
    int count = 0;
    const uint8_t* pixels = layer.Pixels();
    for (int y = 0; y < DekiSky::CloudLayer::kSide; ++y)
    {
        for (int x = 0; x < DekiSky::CloudLayer::kSide; ++x)
        {
            const int shape = layer.ShapeAt(x, y);
            if (shape >= from && shape <= to)
            {
                const uint8_t* texel = pixels + (y * DekiSky::CloudLayer::kSide + x) * 4;
                sum += static_cast<float>(texel[0] + texel[1] + texel[2]) / 765.0f;
                ++count;
            }
        }
    }
    return count > 0 ? sum / static_cast<float>(count) : 0.0f;
}

TEST(Clouds, ThickCloudIsGreyerThanThinUnderAHighSun)
{
    const std::unique_ptr<DekiSky::CloudLayer> layer = std::make_unique<DekiSky::CloudLayer>();
    ASSERT_TRUE(layer->Make());
    DekiSky::CloudLayer::Light light;
    light.toward = Deki::Vector3(0.3f, 0.9f, 0.0f).Normalized();
    light.exposure = 6.0f;
    light.cover = 0.3f;
    layer->Aim(light);
    layer->Work(0);
    // The edges of a 30% cover are a little over the shape's 70th
    // percentile; its thickest parts near the top.
    const float thin = BrightnessOf(*layer, 180, 195);
    const float thick = BrightnessOf(*layer, 248, 255);
    EXPECT_LT(thick, thin * 0.97f);
}

TEST(Clouds, ASunJustUnderTheHorizonLightsTheBases)
{
    const std::unique_ptr<DekiSky::CloudLayer> layer = std::make_unique<DekiSky::CloudLayer>();
    ASSERT_TRUE(layer->Make());
    DekiSky::CloudLayer::Light light;
    light.beam = Deki::Vector3(0.5f, 0.2f, 0.05f);
    light.sky = Deki::Vector3(0.015f, 0.02f, 0.03f);
    light.exposure = 90.0f;
    light.cover = 0.5f;
    light.toward = Deki::Vector3(1.0f, 0.06f, 0.0f).Normalized();
    layer->Aim(light);
    layer->Work(0);
    const float above = BrightnessOf(*layer, 200, 255);
    light.toward = Deki::Vector3(1.0f, -0.01f, 0.0f).Normalized();
    layer->Aim(light);
    layer->Work(0);
    const float under = BrightnessOf(*layer, 200, 255);
    EXPECT_GT(under, above * 1.2f);
}

}  // namespace
