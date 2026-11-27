// The air: the tables built into the package are the ones the maths makes,
// light thins more near the horizon and blue more than red, the noon sky is
// blue and the setting sun's side red, haze glows round the sun, and the sky
// is dark once the sun is well under the horizon.
//
// With DEKI_SKY_WRITE_TABLES set to a file name, the first test writes the
// tables there, as AtmosphereTables.inl: do that after changing the maths.

#include "Atmosphere.h"
#include "SunPath.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

namespace
{

using DekiSky::Atmosphere;
using DekiSky::AtmosphereTables;
using DekiSky::kDegrees;

/// Towards elevation `degrees` along +X.
Deki::Vector3 Up(float degrees)
{
    return Deki::Vector3(std::cos(degrees * kDegrees), std::sin(degrees * kDegrees), 0.0f);
}

void WriteTables(const AtmosphereTables& tables, const char* path)
{
    FILE* file = std::fopen(path, "w");
    ASSERT_NE(file, nullptr) << path;
    std::fprintf(file, "// The Earth's tables (Atmosphere.h), as BuildAtmosphereTables works them\n"
                       "// out. Written by tests/AtmosphereTests.cpp with DEKI_SKY_WRITE_TABLES set:\n"
                       "// do not edit by hand.\n\n// clang-format off\n"
                       "const AtmosphereTables kEarthTables = {\n");
    const auto rows = [&](const float* values, int rowCount, int width)
    {
        std::fprintf(file, "    {\n");
        for (int row = 0; row < rowCount; ++row)
        {
            std::fprintf(file, "        {");
            for (int column = 0; column < width; ++column)
            {
                const float* v = values + (row * width + column) * 3;
                std::fprintf(file, "{%.6g,%.6g,%.6g}%s", v[0], v[1], v[2], column + 1 < width ? "," : "");
            }
            std::fprintf(file, "},\n");
        }
        std::fprintf(file, "    },\n");
    };
    rows(&tables.transmittance[0][0][0], AtmosphereTables::kTransmittanceHeight, AtmosphereTables::kTransmittanceWidth);
    rows(&tables.multiple[0][0][0], AtmosphereTables::kMultipleHeight, AtmosphereTables::kMultipleWidth);
    std::fprintf(file, "    {");
    for (int i = 0; i < AtmosphereTables::kIrradianceSize; ++i)
    {
        const float* v = tables.irradiance[i];
        std::fprintf(file, "{%.6g,%.6g,%.6g}%s", v[0], v[1], v[2],
                     i + 1 < AtmosphereTables::kIrradianceSize ? "," : "");
    }
    std::fprintf(file, "},\n};\n// clang-format on\n");
    std::fclose(file);
}

TEST(Atmosphere, TheBuiltInTablesAreWhatTheMathsMakes)
{
    const std::unique_ptr<AtmosphereTables> made = std::make_unique<AtmosphereTables>();
    DekiSky::BuildAtmosphereTables(*made);
    if (const char* path = std::getenv("DEKI_SKY_WRITE_TABLES"))
    {
        WriteTables(*made, path);
    }
    const AtmosphereTables& built = DekiSky::EarthAtmosphere().Tables();
    const float* a = &made->transmittance[0][0][0];
    const float* b = &built.transmittance[0][0][0];
    const size_t count = sizeof(AtmosphereTables) / sizeof(float);
    int differ = 0;
    for (size_t i = 0; i < count; ++i)
    {
        // Six figures are written.
        if (std::fabs(a[i] - b[i]) > 1e-5f * std::fabs(a[i]) + 1e-9f)
        {
            ++differ;
        }
    }
    EXPECT_EQ(differ, 0) << "AtmosphereTables.inl is out of date: run with DEKI_SKY_WRITE_TABLES=<its path>";
}

TEST(Atmosphere, TheTransmittanceTablePlacesGoBothWays)
{
    for (float height : { 0.0f, 0.2f, 3.0f, 40.0f, 99.0f })
    {
        for (float cosZenith : { 1.0f, 0.5f, 0.1f, 0.0f, -0.05f })
        {
            float u = 0.0f;
            float v = 0.0f;
            Atmosphere::TransmittanceUv(height, cosZenith, u, v);
            float backHeight = 0.0f;
            float backCos = 0.0f;
            Atmosphere::TransmittanceAt(u, v, backHeight, backCos);
            EXPECT_NEAR(backHeight, height, 2e-3f + height * 1e-4f);
            // Below the tangent to the ground the table holds the tangent.
            if (cosZenith >= 0.0f)
            {
                EXPECT_NEAR(backCos, cosZenith, 2e-3f) << height << " " << cosZenith;
            }
        }
    }
}

TEST(Atmosphere, LightThinsTowardsTheHorizonAndBlueMostOfAll)
{
    const Atmosphere& air = DekiSky::EarthAtmosphere();
    const Deki::Vector3 up = air.Transmittance(0.0f, 1.0f);
    const Deki::Vector3 low = air.Transmittance(0.0f, std::sin(5.0f * kDegrees));
    EXPECT_GT(up.x, 0.9f);
    EXPECT_GT(up.x, up.y);
    EXPECT_GT(up.y, up.z);
    EXPECT_LT(low.x, up.x);
    EXPECT_LT(low.z / low.x, up.z / up.x);
    // Higher up there is less air to cross.
    EXPECT_GT(air.Transmittance(10.0f, 1.0f).z, up.z);
    // Into the ground, none.
    EXPECT_EQ(air.Transmittance(0.2f, -0.5f).x, 0.0f);
}

TEST(Atmosphere, TheNoonSkyIsBlueAndBrighterTowardsTheHorizon)
{
    const Atmosphere& air = DekiSky::EarthAtmosphere();
    const Deki::Vector3 sun = Up(60.0f);
    const Deki::Vector3 zenith = air.Radiance(Deki::Vector3(0.0f, 1.0f, 0.0f), sun);
    EXPECT_GT(zenith.z, zenith.y);
    EXPECT_GT(zenith.y, zenith.x);
    const Deki::Vector3 horizon = air.Radiance(Deki::Vector3(0.0f, 0.03f, 1.0f).Normalized(), sun);
    EXPECT_GT(horizon.x + horizon.y + horizon.z, zenith.x + zenith.y + zenith.z);
}

TEST(Atmosphere, TheSettingSunsSideOfTheSkyIsRed)
{
    const Atmosphere& air = DekiSky::EarthAtmosphere();
    const Deki::Vector3 sun = Up(1.0f);
    const Deki::Vector3 towards = air.Radiance(Up(2.0f), sun);
    EXPECT_GT(towards.x, towards.y);
    EXPECT_GT(towards.y, towards.z);
    // And the other side is much darker.
    const Deki::Vector3 away = air.Radiance(Deki::Vector3(-1.0f, 0.03f, 0.0f).Normalized(), sun);
    EXPECT_LT(away.x, towards.x * 0.3f);
}

TEST(Atmosphere, HazeGlowsRoundTheSun)
{
    const Atmosphere& air = DekiSky::EarthAtmosphere();
    const Deki::Vector3 sun = Up(30.0f);
    const float near = air.Radiance(Up(33.0f), sun).y;
    const float far = air.Radiance(Deki::Vector3(0.0f, std::sin(33.0f * kDegrees), std::cos(33.0f * kDegrees)), sun).y;
    EXPECT_GT(near, far * 2.0f);
    EXPECT_GT(Atmosphere::MiePhase(1.0f), Atmosphere::MiePhase(0.0f) * 50.0f);
}

TEST(Atmosphere, LightScatteredMoreThanOnceAddsLight)
{
    const Atmosphere& air = DekiSky::EarthAtmosphere();
    const Deki::Vector3 multiple = air.MultipleScattering(0.0f, 0.8f);
    EXPECT_GT(multiple.x, 0.0f);
    EXPECT_GT(multiple.z, multiple.x);
    // With the sun under the planet there is none.
    EXPECT_LT(air.MultipleScattering(0.0f, -0.9f).z, multiple.z * 0.01f);
}

TEST(Atmosphere, TheSkyIsDarkOnceTheSunIsWellDown)
{
    const Atmosphere& air = DekiSky::EarthAtmosphere();
    const Deki::Vector3 zenith(0.0f, 1.0f, 0.0f);
    const float noon = air.Radiance(zenith, Up(60.0f)).z;
    const float twilight = air.Radiance(zenith, Up(-4.0f)).z;
    const float night = air.Radiance(zenith, Up(-20.0f)).z;
    EXPECT_LT(twilight, noon * 0.02f);
    EXPECT_GT(twilight, night);
    EXPECT_LT(night, noon * 1e-5f);
}

TEST(Atmosphere, TheSkyLightsTheGroundMoreAsTheSunRises)
{
    const Atmosphere& air = DekiSky::EarthAtmosphere();
    float last = -1.0f;
    for (float degrees = -10.0f; degrees <= 90.0f; degrees += 10.0f)
    {
        const float now = air.SkyIrradiance(std::sin(degrees * kDegrees)).z;
        EXPECT_GT(now, last) << degrees;
        last = now;
    }
    EXPECT_EQ(air.SkyIrradiance(-0.9f).x, 0.0f);
}

}  // namespace
