#include "CloudLayer.h"

#include "SunPath.h"

#include <algorithm>
#include <cmath>

namespace DekiSky
{
namespace
{

uint32_t Mix(uint32_t v)
{
    v ^= v >> 16;
    v *= 0x7feb352dU;
    v ^= v >> 15;
    v *= 0x846ca68bU;
    v ^= v >> 16;
    return v;
}

/// A corner's number on a lattice `period` cells a side that wraps.
uint32_t CornerHash(int x, int y, int period, uint32_t seed)
{
    const uint32_t cx = static_cast<uint32_t>(((x % period) + period) % period);
    const uint32_t cy = static_cast<uint32_t>(((y % period) + period) % period);
    return Mix(cx * 73856093U ^ cy * 19349663U ^ seed);
}

/// 256 slopes round the circle, so a corner's slope is looked up, not worked
/// out with a sine and a cosine.
struct Slopes
{
    float x[256];
    float y[256];

    Slopes()
    {
        for (int i = 0; i < 256; ++i)
        {
            const float angle = static_cast<float>(i) / 256.0f * 2.0f * kPi;
            x[i] = std::cos(angle);
            y[i] = std::sin(angle);
        }
    }
};

const Slopes& TheSlopes()
{
    static const Slopes slopes;
    return slopes;
}

float Fade(float t)
{
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

float Ease(float from, float to, float x)
{
    const float t = std::min(std::max((x - from) / (to - from), 0.0f), 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// `count` values stretched to 0 to 255, `stride` bytes apart in `out`.
void ToBytes(const float* values, size_t count, uint8_t* out, size_t stride)
{
    float low = 1e9f;
    float high = -1e9f;
    for (size_t i = 0; i < count; ++i)
    {
        low = std::min(low, values[i]);
        high = std::max(high, values[i]);
    }
    for (size_t i = 0; i < count; ++i)
    {
        out[i * stride] = static_cast<uint8_t>(std::lround((values[i] - low) / std::max(high - low, 1e-6f) * 255.0f));
    }
}

// How much the soft noise gathers the round billows into clumps.
constexpr float kNoiseShare = 0.9f;
// The least depth a beam crosses to light a cloud, in texels.
constexpr float kEdgeDepth = 2.0f;
// How much brighter a lobe of cloud is than the creases round it.
constexpr float kLobe = 0.25f;
// The thickness over which cloud goes from none to whole: soft edges, which
// the billows wear away in the shaders.
constexpr float kSoftEdge = 48.0f;
// A texel's width, in metres.
constexpr float kTexelMetres = CloudLayer::kTileMetres / static_cast<float>(CloudLayer::kSide);
// How deep a column of cloud is for each step of the shape over the cover:
// 64 steps over it is 600 metres.
constexpr float kDepthPerStep = 600.0f / kTexelMetres / 64.0f;
// How much light a texel's width of cloud stops, as optical depth.
constexpr float kDensity = 0.35f;
// How much of the light falling on a cloud it sends down towards the eye.
constexpr float kBrightness = 0.22f;
// The sky's light on a cloud's base, with the ground's under it, which
// adds half as much again.
constexpr float kSkyAndGround = 1.5f;

}  // namespace

float TilingNoise(float x, float y, int period, uint32_t seed)
{
    const Slopes& slopes = TheSlopes();
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(x0);
    const float fy = y - static_cast<float>(y0);
    const auto corner = [&](int dx, int dy)
    {
        const uint32_t slope = CornerHash(x0 + dx, y0 + dy, period, seed) & 0xFFU;
        return slopes.x[slope] * (fx - static_cast<float>(dx)) + slopes.y[slope] * (fy - static_cast<float>(dy));
    };
    const float u = Fade(fx);
    const float v = Fade(fy);
    const float bottom = corner(0, 0) + (corner(1, 0) - corner(0, 0)) * u;
    const float top = corner(0, 1) + (corner(1, 1) - corner(0, 1)) * u;
    // Gradient noise peaks near 0.7: scaled to about -1 to 1.
    return (bottom + (top - bottom) * v) * 1.414f;
}

float TilingBillows(float x, float y, int period, uint32_t seed)
{
    // How far the nearest point is, by a smooth minimum over the points
    // round about: no crease where one point stops being the nearest.
    constexpr float kRound = 8.0f;
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    float sum = 0.0f;
    for (int dy = -1; dy <= 1; ++dy)
    {
        for (int dx = -1; dx <= 1; ++dx)
        {
            const uint32_t h = CornerHash(x0 + dx, y0 + dy, period, seed);
            const float px = static_cast<float>(x0 + dx) + static_cast<float>(h & 0xFFFFU) / 65536.0f;
            const float py = static_cast<float>(y0 + dy) + static_cast<float>(h >> 16) / 65536.0f;
            sum += std::exp(-kRound * std::sqrt((px - x) * (px - x) + (py - y) * (py - y)));
        }
    }
    const float nearest = -std::log(std::max(sum, 1e-9f)) / kRound;
    return 1.0f - std::min(std::max(nearest, 0.0f), 1.0f);
}

bool CloudLayer::Make()
{
    if (Made())
    {
        return true;
    }
    constexpr size_t kTexels = static_cast<size_t>(kSide) * kSide;
    constexpr size_t kDetailTexels = static_cast<size_t>(kDetailSide) * kDetailSide;
    if (!m_Pixels[0].Allocate(kTexels * 4, Deki::Memory::External) ||
        !m_Pixels[1].Allocate(kTexels * 4, Deki::Memory::External) ||
        !m_Detail.Allocate(kDetailTexels * 4, Deki::Memory::External))
    {
        return false;
    }
    Deki::Buffer<float> heights;
    Deki::Buffer<float> detail;
    if (!heights.Allocate(kTexels, Deki::Memory::External) || !detail.Allocate(kDetailTexels, Deki::Memory::External))
    {
        return false;
    }
    // Where the clouds are: several octaves of noise, the coarse ones bent
    // where the fine ones fall (a domain warp), so they curl instead of
    // lining up. Then round billows, so their edges heap up.
    for (int y = 0; y < kSide; ++y)
    {
        for (int x = 0; x < kSide; ++x)
        {
            const float u = static_cast<float>(x) / static_cast<float>(kSide);
            const float v = static_cast<float>(y) / static_cast<float>(kSide);
            const float warpX = TilingNoise(u * 4.0f, v * 4.0f, 4, 11u) * 0.35f;
            const float warpY = TilingNoise(u * 4.0f, v * 4.0f, 4, 23u) * 0.35f;
            float sum = 0.0f;
            float weight = 1.0f;
            int period = 4;
            for (int octave = 0; octave < 5; ++octave)
            {
                const float bend = octave < 2 ? 4.0f / static_cast<float>(period) : 0.0f;
                sum += weight * TilingNoise((u + warpX * bend) * static_cast<float>(period),
                                            (v + warpY * bend) * static_cast<float>(period), period,
                                            101u + static_cast<uint32_t>(octave));
                weight *= 0.5f;
                period *= 2;
            }
            const float wu = u + warpX * 0.5f;
            const float wv = v + warpY * 0.5f;
            const float billows = 0.5f * TilingBillows(wu * 8.0f, wv * 8.0f, 8, 201u) +
                                  0.3f * TilingBillows(wu * 16.0f, wv * 16.0f, 16, 202u) +
                                  0.2f * TilingBillows(u * 32.0f, v * 32.0f, 32, 203u);
            heights[static_cast<size_t>(y * kSide + x)] = billows * (1.0f + kNoiseShare * sum);
        }
    }
    if (!m_Shape.Allocate(kTexels, Deki::Memory::External))
    {
        return false;
    }
    ToBytes(heights.Data(), kTexels, m_Shape.Data(), 1);
    uint32_t counts[256] = {};
    for (size_t i = 0; i < kTexels; ++i)
    {
        ++counts[m_Shape[i]];
    }
    uint32_t reaching = 0;
    for (int thickness = 255; thickness >= 0; --thickness)
    {
        reaching += counts[thickness];
        m_Reaching[thickness] = reaching;
    }

    // The billows the shaders wear the edges with, grey.
    for (int y = 0; y < kDetailSide; ++y)
    {
        for (int x = 0; x < kDetailSide; ++x)
        {
            const float u = static_cast<float>(x) / static_cast<float>(kDetailSide);
            const float v = static_cast<float>(y) / static_cast<float>(kDetailSide);
            detail[static_cast<size_t>(y * kDetailSide + x)] =
                0.5f * TilingBillows(u * 4.0f, v * 4.0f, 4, 301u) + 0.3f * TilingBillows(u * 8.0f, v * 8.0f, 8, 302u) +
                0.2f * TilingBillows(u * 16.0f, v * 16.0f, 16, 303u) + 0.15f * TilingNoise(u * 8.0f, v * 8.0f, 8, 304u);
        }
    }
    for (int channel = 0; channel < 4; ++channel)
    {
        ToBytes(detail.Data(), kDetailTexels, m_Detail.Data() + channel, 4);
    }
    return true;
}

void CloudLayer::CoverFor(float cover)
{
    // Covers() counts a texel at the edge as half: the layer is `cover`
    // cloud when that many texels reach half way up the soft edge.
    const float wanted = std::min(std::max(cover, 0.0f), 1.0f) * static_cast<float>(kSide * kSide);
    if (wanted <= 0.0f)
    {
        m_From = 256.0f;
        return;
    }
    int thickness = 255;
    while (thickness > 0 && static_cast<float>(m_Reaching[thickness]) < wanted)
    {
        --thickness;
    }
    m_From = static_cast<float>(thickness) - kSoftEdge * 0.5f;
}

float CloudLayer::Covers(int thickness) const
{
    return Ease(m_From, m_From + kSoftEdge, static_cast<float>(thickness));
}

float CloudLayer::DepthOf(int thickness) const
{
    return std::max(static_cast<float>(thickness) - m_From, 0.0f) * kDepthPerStep;
}

bool CloudLayer::Alike(const Light& a, const Light& b)
{
    // Lights are compared by how much they differ for their size: a night's
    // light is thousands of times weaker than a day's.
    const auto near = [](float p, float q) { return std::fabs(p - q) <= 0.01f * std::max(p, q) + 1e-9f; };
    const auto nearAll = [&](const Deki::Vector3& p, const Deki::Vector3& q)
    { return near(p.x, q.x) && near(p.y, q.y) && near(p.z, q.z); };
    return a.toward.Dot(b.toward) > 1.0f - 1e-5f && nearAll(a.beam, b.beam) && nearAll(a.sky, b.sky) &&
           near(a.exposure, b.exposure) && std::fabs(a.cover - b.cover) < 0.002f;
}

void CloudLayer::Aim(const Light& light)
{
    if (!Made())
    {
        return;
    }
    if (Busy() ? Alike(light, m_Back) : (m_HasFront && Alike(light, m_Front)))
    {
        return;
    }
    m_Back = light;
    m_NextRow = 0;
    CoverFor(light.cover);
    BuildShades();
}

bool CloudLayer::Work(int rows)
{
    if (!Busy())
    {
        return false;
    }
    const int last = rows <= 0 ? kSide : std::min(m_NextRow + rows, kSide);
    for (; m_NextRow < last; ++m_NextRow)
    {
        BuildRow(m_NextRow);
    }
    if (m_NextRow < kSide)
    {
        return false;
    }
    m_NextRow = -1;
    m_FrontIndex = 1 - m_FrontIndex;
    m_Front = m_Back;
    m_HasFront = true;
    return true;
}

float CloudLayer::CoverAt(int x, int y) const
{
    if (!m_HasFront)
    {
        return 0.0f;
    }
    const size_t at = static_cast<size_t>((y & (kSide - 1)) * kSide + (x & (kSide - 1)));
    return static_cast<float>(Pixels()[at * 4 + 3]) / 255.0f;
}

void CloudLayer::BuildShades()
{
    // A few hundred colours tone mapped once, so each texel only blends
    // four of them.
    const Light& light = m_Back;
    for (int row = 0; row < kShadeRows; ++row)
    {
        const float skyShare = static_cast<float>(row) / static_cast<float>(kShadeRows - 1);
        for (int column = 0; column < kShadeColumns; ++column)
        {
            const float beamShare = static_cast<float>(column) / static_cast<float>(kShadeColumns - 1);
            m_Shades[row * kShadeColumns + column] = ToDisplay(
                (light.beam * beamShare + light.sky * (skyShare * kSkyAndGround)) * kBrightness, light.exposure);
        }
    }
}

void CloudLayer::BuildRow(int row)
{
    // The beam is followed from the base of each column of cloud up
    // towards the light, kSteps samples as far as the tallest cloud reaches
    // (no farther than kFarthest texels): where a sample is lower than the
    // top of the column it is over, the beam crosses cloud there.
    constexpr int kSteps = 6;
    constexpr float kFarthest = 40.0f;
    const Light& light = m_Back;
    float wayX = light.toward.x;
    float wayY = light.toward.z;
    const float level = std::sqrt(wayX * wayX + wayY * wayY);
    if (level > 1e-5f)
    {
        wayX /= level;
        wayY /= level;
    }
    const float rise = light.toward.y;
    const float far = rise > 1e-3f ? std::min(DepthOf(255) / rise, kFarthest) : kFarthest;
    const float step = far / static_cast<float>(kSteps);
    // A light under the layer shines on the clouds' bases, the side the eye
    // sees.
    const float fromBelow = Ease(0.04f, -0.02f, rise);
    const float overhead = std::min(std::max(rise * 3.0f, 0.0f), 1.0f);

    uint8_t* out = m_Pixels[1 - m_FrontIndex].Data() + static_cast<size_t>(row) * kSide * 4;
    for (int x = 0; x < kSide; ++x)
    {
        const int thickness = ShapeAt(x, row);
        float crossed = 0.0f;
        if (rise > 0.0f)
        {
            for (int k = 0; k < kSteps; ++k)
            {
                const float along = (static_cast<float>(k) + 0.5f) * step;
                const int sx = static_cast<int>(std::lround(static_cast<float>(x) + wayX * level * along));
                const int sy = static_cast<int>(std::lround(static_cast<float>(row) + wayY * level * along));
                if (along * rise < DepthOf(ShapeAt(sx, sy)))
                {
                    crossed += step;
                }
            }
        }
        // What comes straight through, and what gets through by scattering
        // many times: even thick cloud lets some light by, greyer.
        const float straight = std::exp(-std::max(crossed, kEdgeDepth) * kDensity);
        // A thin edge is lit as the body is: it only lets more of the sky
        // through, which the cover does.
        const int body = std::max(thickness, static_cast<int>(m_From + kSoftEdge));
        const float scattered = 1.0f / (1.0f + 0.15f * DepthOf(body) * kDensity);
        // What scatters down through a cloud came in through its top, which
        // a low light only grazes. Lit from below, thicker cloud gives back
        // more.
        const float beamShare = (0.45f * straight + 0.55f * scattered * overhead) * (1.0f - fromBelow) +
                                (0.55f + 0.4f * (1.0f - scattered)) * fromBelow;
        const float skyShare = 0.3f + 0.7f * scattered;
        // Each lobe of a heap catches a little more light than the creases
        // round it: how far this texel stands over the ones round it.
        constexpr int kAround = 3;
        const int around = ShapeAt(x - kAround, row) + ShapeAt(x + kAround, row) + ShapeAt(x, row - kAround) +
                           ShapeAt(x, row + kAround) + ShapeAt(x - 2, row - 2) + ShapeAt(x + 2, row - 2) +
                           ShapeAt(x - 2, row + 2) + ShapeAt(x + 2, row + 2);
        const float bulge = std::min(
            std::max((static_cast<float>(thickness) - static_cast<float>(around) / 8.0f) / 16.0f, -1.0f), 1.0f);
        const float lobe = 1.0f + kLobe * bulge;

        // The colour for these shares, blended from the four nearest shades.
        const float fc = std::min(beamShare * lobe, 1.0f) * static_cast<float>(kShadeColumns - 1);
        const float fr = std::min(skyShare * lobe, 1.0f) * static_cast<float>(kShadeRows - 1);
        const int c0 = std::min(static_cast<int>(fc), kShadeColumns - 2);
        const int r0 = std::min(static_cast<int>(fr), kShadeRows - 2);
        const float tc = fc - static_cast<float>(c0);
        const float tr = fr - static_cast<float>(r0);
        const Deki::Vector3* shade = m_Shades + r0 * kShadeColumns + c0;
        const Deki::Vector3 colour = (shade[0] * (1.0f - tc) + shade[1] * tc) * (1.0f - tr) +
                                     (shade[kShadeColumns] * (1.0f - tc) + shade[kShadeColumns + 1] * tc) * tr;
        const auto byte = [](float v)
        { return static_cast<uint8_t>(std::lround(std::min(std::max(v, 0.0f), 1.0f) * 255.0f)); };
        out[x * 4 + 0] = byte(colour.x);
        out[x * 4 + 1] = byte(colour.y);
        out[x * 4 + 2] = byte(colour.z);
        out[x * 4 + 3] = byte(Covers(thickness));
    }
}

}  // namespace DekiSky
