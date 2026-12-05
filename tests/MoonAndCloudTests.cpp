// The moon and the clouds: a new moon sits by the sun and a full moon
// opposite it, the moon rises about 50 minutes later each day, a half moon
// gives about a tenth of a full one's light; the clouds' noise, billows
// and streaks tile, a cover is the share of the sky they cover, a high sun
// lights them white and a low one orange, the styles close the deck or
// turn to wisps, the map knows how thick they are round a place and its
// clouds are heaps with clear sky between; a painted night is dark, with a
// glow round the moon, and its clouds are drawn as dark as it is.

#include "CloudLayer.h"
#include "PaintedSky.h"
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
            EXPECT_NEAR(DekiSky::TilingStreaks(x, y, 2, 8, 7u), DekiSky::TilingStreaks(x + 2.0f, y - 8.0f, 2, 8, 7u),
                        1e-5f);
            EXPECT_NEAR(DekiSky::TilingDomes(x, y, 4, 7u, 0.3f, 0.7f, 1.0f),
                        DekiSky::TilingDomes(x + 4.0f, y - 4.0f, 4, 7u, 0.3f, 0.7f, 1.0f), 1e-5f);
        }
    }
}

TEST(Clouds, DomesLeaveClearSkyBetweenThem)
{
    // Small domes, one in every cell: some of the lattice is on a dome, more
    // of it is not, and no dome is higher than the largest. With a share of
    // the cells left empty there is less on a dome; with none, nothing.
    const auto onDomes = [](float share)
    {
        int on = 0;
        for (int y = 0; y < 80; ++y)
        {
            for (int x = 0; x < 80; ++x)
            {
                const float height = DekiSky::TilingDomes(static_cast<float>(x) * 0.1f, static_cast<float>(y) * 0.1f, 8,
                                                          3u, 0.2f, 0.45f, share);
                EXPECT_GE(height, 0.0f);
                EXPECT_LE(height, 1.0f);
                on += height > 0.0f ? 1 : 0;
            }
        }
        return on;
    };
    const int all = onDomes(1.0f);
    EXPECT_GT(all, 400);
    EXPECT_LT(all, 3200);
    EXPECT_LT(onDomes(0.5f), all);
    EXPECT_EQ(onDomes(0.0f), 0);
}

TEST(Clouds, TheMapsCloudsAreHeapsNotThreads)
{
    // With a third of the sky clouded, a texel of cloud has cloud nearly all
    // round it: heaps are wide. A map of thin threads and specks would have
    // most of its cloud on an edge.
    const std::unique_ptr<DekiSky::CloudLayer> layer = std::make_unique<DekiSky::CloudLayer>();
    ASSERT_TRUE(layer->Make());
    constexpr float kFrom = 1.0f - 0.35f;
    int cloud = 0;
    int inside = 0;
    for (int y = 0; y < DekiSky::CloudLayer::kSide; ++y)
    {
        for (int x = 0; x < DekiSky::CloudLayer::kSide; ++x)
        {
            if (layer->RankAt(x, y) <= kFrom)
            {
                continue;
            }
            ++cloud;
            const bool all = layer->RankAt(x - 3, y) > kFrom && layer->RankAt(x + 3, y) > kFrom &&
                             layer->RankAt(x, y - 3) > kFrom && layer->RankAt(x, y + 3) > kFrom;
            inside += all ? 1 : 0;
        }
    }
    ASSERT_GT(cloud, 1000);
    EXPECT_GT(static_cast<float>(inside) / static_cast<float>(cloud), 0.8f);
}

TEST(Clouds, APaintedNightsCloudsAreDrawnAsDarkAsAsked)
{
    DekiSky::CloudLayer::Light light;
    light.beam = Deki::Vector3(0.004f, 0.004f, 0.004f);
    light.sky = Deki::Vector3(0.0002f, 0.0004f, 0.0008f);
    const float dim = DekiSky::CloudLayer::ExposureToShow(light, 0.02f);
    const float bright = DekiSky::CloudLayer::ExposureToShow(light, 0.2f);
    EXPECT_GT(dim, 0.0f);
    EXPECT_GT(bright, dim * 5.0f);
    // Half the light needs twice the exposure.
    DekiSky::CloudLayer::Light half = light;
    half.beam = light.beam * 0.5f;
    half.sky = light.sky * 0.5f;
    EXPECT_NEAR(DekiSky::CloudLayer::ExposureToShow(half, 0.02f), dim * 2.0f, dim * 0.01f);
}

TEST(PaintedSky, TheNightIsDarkBlueWithAGlowRoundTheMoon)
{
    const Deki::Vector3 sun = Deki::Vector3(0.5f, -0.6f, 0.62f).Normalized();
    const Deki::Vector3 moon = Deki::Vector3(-0.5f, 0.6f, -0.62f).Normalized();
    const Deki::Vector3 away = Deki::Vector3(0.5f, 0.6f, 0.62f).Normalized();
    const DekiSky::PaintedSky night(sun, moon, 1.0f);
    const Deki::Vector3 overhead = night.At(Deki::Vector3(0.0f, 1.0f, 0.0f));
    EXPECT_LT(overhead.x + overhead.y + overhead.z, 0.4f);
    EXPECT_GT(overhead.z, overhead.x * 2.0f);
    // Brighter at the moon than as far up the other side, and bluer than red.
    const Deki::Vector3 atMoon = night.At(moon);
    const Deki::Vector3 elsewhere = night.At(away);
    EXPECT_GT(atMoon.z, elsewhere.z + 0.1f);
    EXPECT_GT(atMoon.z, atMoon.x);
    // A new moon has no glow, and neither has the moon by day.
    const DekiSky::PaintedSky moonless(sun, moon, 0.0f);
    EXPECT_NEAR(moonless.At(moon).z, moonless.At(away).z, 0.02f);
    const Deki::Vector3 highSun = Deki::Vector3(0.3f, 0.8f, 0.5f).Normalized();
    const Deki::Vector3 dayMoon = Deki::Vector3(-0.6f, 0.5f, -0.6f).Normalized();
    const DekiSky::PaintedSky day(highSun, dayMoon, 1.0f);
    const DekiSky::PaintedSky dayMoonless(highSun, dayMoon, 0.0f);
    EXPECT_NEAR(day.At(dayMoon).z, dayMoonless.At(dayMoon).z, 1e-4f);
}

/// The share of the map that is cloud with `cover`.
float Covered(const DekiSky::CloudLayer& layer, float cover)
{
    int cloud = 0;
    for (int y = 0; y < DekiSky::CloudLayer::kSide; ++y)
    {
        for (int x = 0; x < DekiSky::CloudLayer::kSide; ++x)
        {
            cloud += layer.RankAt(x, y) > 1.0f - cover ? 1 : 0;
        }
    }
    return static_cast<float>(cloud) / static_cast<float>(DekiSky::CloudLayer::kSide * DekiSky::CloudLayer::kSide);
}

TEST(Clouds, ACoverIsTheShareOfTheSkyTheyCover)
{
    const std::unique_ptr<DekiSky::CloudLayer> layer = std::make_unique<DekiSky::CloudLayer>();
    ASSERT_TRUE(layer->Make());
    EXPECT_EQ(Covered(*layer, 0.0f), 0.0f);
    EXPECT_NEAR(Covered(*layer, 0.4f), 0.4f, 0.02f);
    EXPECT_GT(Covered(*layer, 1.0f), 0.99f);
}

/// A light texel's colour as the shaders decode it.
Deki::Vector3 Decoded(const uint8_t* texels, int texel)
{
    const auto one = [&](int channel)
    {
        const float root = static_cast<float>(texels[texel * 4 + channel]) / 255.0f;
        return root * root * DekiSky::CloudLayer::kLightRange;
    };
    return Deki::Vector3(one(0), one(1), one(2));
}

TEST(Clouds, AHighSunsLightIsWhiteAndALowSunsOrange)
{
    DekiSky::CloudLayer::Light light;
    uint8_t texels[DekiSky::CloudLayer::kLightTexels * 4];
    DekiSky::CloudLayer::LightTexels(light, texels);
    const Deki::Vector3 noon = Decoded(texels, 0);
    EXPECT_NEAR(noon.x / noon.z, 1.0f, 0.05f);
    light.beam = Deki::Vector3(0.54f, 0.23f, 0.05f);
    DekiSky::CloudLayer::LightTexels(light, texels);
    const Deki::Vector3 sunset = Decoded(texels, 0);
    EXPECT_GT(sunset.x, sunset.y * 2.0f);
    EXPECT_GT(sunset.y, sunset.z * 2.0f);
}

TEST(Clouds, TheLightTexelsSayWhereTheLightIsAndTheCover)
{
    DekiSky::CloudLayer::Light light;
    light.toward = Deki::Vector3(0.6f, 0.8f, 0.0f);
    light.cover = 0.3f;
    uint8_t texels[DekiSky::CloudLayer::kLightTexels * 4];
    DekiSky::CloudLayer::LightTexels(light, texels);
    EXPECT_NEAR(texels[8] / 255.0f * 2.0f - 1.0f, 0.6f, 0.01f);
    EXPECT_NEAR(texels[9] / 255.0f * 2.0f - 1.0f, 0.8f, 0.01f);
    EXPECT_NEAR(texels[10] / 255.0f * 2.0f - 1.0f, 0.0f, 0.01f);
    EXPECT_NEAR(texels[11] / 255.0f, 0.3f, 0.01f);
}

TEST(Clouds, TheWispsAreRankedToo)
{
    const std::unique_ptr<DekiSky::CloudLayer> layer = std::make_unique<DekiSky::CloudLayer>();
    ASSERT_TRUE(layer->Make());
    int cloud = 0;
    for (int y = 0; y < DekiSky::CloudLayer::kSide; ++y)
    {
        for (int x = 0; x < DekiSky::CloudLayer::kSide; ++x)
        {
            cloud += layer->RankAt(x, y, 3) > 0.6f ? 1 : 0;
        }
    }
    EXPECT_NEAR(static_cast<float>(cloud) / static_cast<float>(DekiSky::CloudLayer::kSide * DekiSky::CloudLayer::kSide),
                0.4f, 0.02f);
}

TEST(Clouds, OvercastClosesTheDeckAndCirrusIsWisps)
{
    DekiSky::CloudLayer::Light light;
    light.cover = 0.3f;
    uint8_t texels[DekiSky::CloudLayer::kLightTexels * 4];
    DekiSky::CloudLayer::LightTexels(light, texels);
    EXPECT_EQ(texels[12], 0);  // no wisps
    EXPECT_EQ(texels[13], 0);  // no deck
    light.look = DekiSky::CloudLayer::StyleLook(DekiSky::CloudStyle::Overcast);
    DekiSky::CloudLayer::LightTexels(light, texels);
    EXPECT_GT(texels[13], 100);
    EXPECT_GT(texels[11], 200);  // more cover
    light.look = DekiSky::CloudLayer::StyleLook(DekiSky::CloudStyle::Cirrus);
    DekiSky::CloudLayer::LightTexels(light, texels);
    EXPECT_EQ(texels[12], 255);
    // Wisps stop little light: less than a heap.
    const uint8_t wispAbsorb = texels[3];
    light.look = DekiSky::CloudLayer::StyleLook(DekiSky::CloudStyle::Cumulus);
    DekiSky::CloudLayer::LightTexels(light, texels);
    EXPECT_LT(wispAbsorb, texels[3]);
    // No cover stays clear, whatever the style.
    light.cover = 0.0f;
    light.look = DekiSky::CloudLayer::StyleLook(DekiSky::CloudStyle::Broken);
    DekiSky::CloudLayer::LightTexels(light, texels);
    EXPECT_EQ(texels[11], 0);
}

TEST(Clouds, ThickCloudsAreThickerAroundToo)
{
    // The blurred channels follow the shape: where the shape ranks high, so
    // does what is round it.
    const std::unique_ptr<DekiSky::CloudLayer> layer = std::make_unique<DekiSky::CloudLayer>();
    ASSERT_TRUE(layer->Make());
    float high = 0.0f;
    float low = 0.0f;
    int highCount = 0;
    int lowCount = 0;
    const uint8_t* pixels = layer->Pixels();
    for (int i = 0; i < DekiSky::CloudLayer::kSide * DekiSky::CloudLayer::kSide; ++i)
    {
        const uint8_t rank = pixels[i * 4];
        const float around = static_cast<float>(pixels[i * 4 + 2]) / 255.0f;
        if (rank > 230)
        {
            high += around;
            ++highCount;
        }
        else if (rank < 25)
        {
            low += around;
            ++lowCount;
        }
    }
    ASSERT_GT(highCount, 100);
    ASSERT_GT(lowCount, 100);
    EXPECT_GT(high / static_cast<float>(highCount), low / static_cast<float>(lowCount) + 0.2f);
}

}  // namespace

TEST(CloudLayer, ADeckHoldsBackMoreSunThanThinWisps)
{
    EXPECT_EQ(DekiSky::CloudLayer::Shade(DekiSky::CloudStyle::Cumulus, 0.0f), 0.0f) << "no clouds, all the sun";
    EXPECT_GT(DekiSky::CloudLayer::Shade(DekiSky::CloudStyle::Overcast, 0.6f), 0.8f);
    EXPECT_LT(DekiSky::CloudLayer::Shade(DekiSky::CloudStyle::Cirrus, 0.6f), 0.3f);
    EXPECT_GT(DekiSky::CloudLayer::Shade(DekiSky::CloudStyle::Cumulus, 0.6f),
              DekiSky::CloudLayer::Shade(DekiSky::CloudStyle::Cumulus, 0.3f));
}

TEST(CloudLayer, TheShadeIsDarkUnderCloudAndClearElsewhere)
{
    DekiSky::CloudLayer layer;
    ASSERT_TRUE(layer.Make());
    std::vector<uint8_t> clear(DekiSky::CloudLayer::kShadeSide * DekiSky::CloudLayer::kShadeSide);
    std::vector<uint8_t> some(clear.size());
    layer.ShadeMap(DekiSky::CloudStyle::Cumulus, 0.0f, 0.0f, clear.data());
    layer.ShadeMap(DekiSky::CloudStyle::Cumulus, 0.4f, 0.0f, some.data());
    int lit = 0;
    int dark = 0;
    for (size_t i = 0; i < clear.size(); ++i)
    {
        EXPECT_EQ(clear[i], 255) << "no clouds, no shade";
        lit += some[i] > 230;
        dark += some[i] < 40;
    }
    // Some of the ground under cloud, more of it in the sun.
    EXPECT_GT(dark, static_cast<int>(some.size() / 20));
    EXPECT_GT(lit, static_cast<int>(some.size() / 3));
    EXPECT_NEAR(1.0f / DekiSky::CloudLayer::ShadePerMetre(DekiSky::CloudStyle::Cumulus, 40.0f), 320.0f, 1.0f)
        << "eight shadows across a repeat";
}

TEST(CloudLayer, CloudsChangeSlowlyAndRepeatWithTheMap)
{
    using DekiSky::CloudLayer;
    // Repeats with the map, so no seam.
    EXPECT_NEAR(CloudLayer::ChangeAt(0.1f, 0.3f, 2.0f), CloudLayer::ChangeAt(1.1f, -0.7f, 2.0f), 1e-4f);
    // Within -1 to 1, and different later.
    float most = 0.0f;
    float moved = 0.0f;
    for (int i = 0; i < 64; ++i)
    {
        const float u = static_cast<float>(i) / 64.0f;
        const float v = static_cast<float>(i * 7 % 64) / 64.0f;
        most = std::max(most, std::fabs(CloudLayer::ChangeAt(u, v, 0.0f)));
        moved += std::fabs(CloudLayer::ChangeAt(u, v, 2.0f) - CloudLayer::ChangeAt(u, v, 0.0f));
    }
    EXPECT_LE(most, 1.0f);
    EXPECT_GT(moved / 64.0f, 0.2f);

    CloudLayer layer;
    ASSERT_TRUE(layer.Make());
    std::vector<uint8_t> whole(CloudLayer::kShadeSide * CloudLayer::kShadeSide);
    std::vector<uint8_t> rows(whole.size());
    layer.ShadeMap(DekiSky::CloudStyle::Cumulus, 0.4f, 1.5f, whole.data());
    for (int first = 0; first < CloudLayer::kShadeSide; first += 16)
    {
        layer.ShadeRows(DekiSky::CloudStyle::Cumulus, 0.4f, 1.5f, first, 16, rows.data());
    }
    EXPECT_EQ(rows, whole) << "made a few rows at a time, the same";
}

TEST(CloudLayer, WeatherBlendsFromOneLookToTheNext)
{
    using DekiSky::CloudLayer;
    using DekiSky::CloudStyle;
    const CloudLayer::Look clear = CloudLayer::StyleLook(CloudStyle::Cumulus);
    const CloudLayer::Look storm = CloudLayer::StyleLook(CloudStyle::Storm);
    EXPECT_TRUE(CloudLayer::Mix(clear, storm, 0.0f) == clear);
    EXPECT_TRUE(CloudLayer::Mix(clear, storm, 1.0f) == storm);
    const CloudLayer::Look half = CloudLayer::Mix(clear, storm, 0.5f);
    EXPECT_NEAR(half.absorb, (clear.absorb + storm.absorb) * 0.5f, 1e-5f);
    EXPECT_NEAR(half.deck, 0.5f, 1e-5f);
    // On the way to a storm the clouds hold back more and more sun.
    EXPECT_LT(CloudLayer::Shade(clear, 0.3f), CloudLayer::Shade(half, 0.5f));
    EXPECT_LT(CloudLayer::Shade(half, 0.5f), CloudLayer::Shade(storm, 0.8f));
    EXPECT_GT(CloudLayer::Shade(storm, 0.8f), 0.95f);
    EXPECT_LT(storm.through, clear.through) << "a storm lets little light through";
}

TEST(CloudLayer, LightningFlashesNowAndThen)
{
    using DekiSky::CloudLayer;
    int flashes = 0;
    bool was = false;
    float brightest = 0.0f;
    for (int i = 0; i < 60 * 100; ++i)  // a minute, every 10 ms
    {
        const double t = 1000.0 + i * 0.01;
        EXPECT_EQ(CloudLayer::Lightning(t, 0.0f), 0.0f);
        const float f = CloudLayer::Lightning(t, 1.0f);
        EXPECT_EQ(f, CloudLayer::Lightning(t, 1.0f)) << "the same for whoever asks";
        brightest = std::max(brightest, f);
        const bool is = f > 0.05f;
        flashes += is && !was;
        was = is;
    }
    // About one every two seconds, each a flicker or two.
    EXPECT_GT(flashes, 15);
    EXPECT_LT(flashes, 80);
    EXPECT_LE(brightest, 1.0f);
    EXPECT_GT(brightest, 0.5f);
}

TEST(CloudLayer, CloudsThinOutToAClearSky)
{
    using DekiSky::CloudLayer;
    using DekiSky::CloudStyle;
    // A storm fading to nothing: its cover and shade fall smoothly to 0,
    // with no step at the end.
    const CloudLayer::Look storm = CloudLayer::StyleLook(CloudStyle::Storm);
    float lastCover = 1.0f;
    for (int i = 100; i >= 0; --i)
    {
        const float cover = i * 0.01f;
        const CloudLayer::Look look = CloudLayer::Thinned(storm, cover);
        const float covers = CloudLayer::CoverOf(look, cover);
        EXPECT_LE(covers, lastCover + 1e-5f);
        EXPECT_LT(lastCover - covers, 0.06f) << "at cover " << cover;
        lastCover = covers;
    }
    EXPECT_EQ(lastCover, 0.0f);
    EXPECT_NEAR(CloudLayer::Thinned(storm, 0.01f).deck, 0.0f, 0.01f) << "the deck opens";
    EXPECT_TRUE(CloudLayer::Thinned(storm, 0.6f) == storm) << "a clouded sky as it was";
}
