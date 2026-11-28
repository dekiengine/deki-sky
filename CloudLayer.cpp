#include "CloudLayer.h"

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

/// The lattice's slope at a corner, wrapped to the period.
void Gradient(int x, int y, int period, uint32_t seed, float& gx, float& gy)
{
    const uint32_t cx = static_cast<uint32_t>(((x % period) + period) % period);
    const uint32_t cy = static_cast<uint32_t>(((y % period) + period) % period);
    const float angle =
        static_cast<float>(Mix(cx * 73856093U ^ cy * 19349663U ^ seed) & 0xFFFF) / 65536.0f * 6.28318531f;
    gx = std::cos(angle);
    gy = std::sin(angle);
}

float Fade(float t)
{
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

}  // namespace

float TilingNoise(float x, float y, int period, uint32_t seed)
{
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(x0);
    const float fy = y - static_cast<float>(y0);
    const auto corner = [&](int dx, int dy)
    {
        float gx = 0.0f;
        float gy = 0.0f;
        Gradient(x0 + dx, y0 + dy, period, seed, gx, gy);
        return gx * (fx - static_cast<float>(dx)) + gy * (fy - static_cast<float>(dy));
    };
    const float u = Fade(fx);
    const float v = Fade(fy);
    const float bottom = corner(0, 0) + (corner(1, 0) - corner(0, 0)) * u;
    const float top = corner(0, 1) + (corner(1, 1) - corner(0, 1)) * u;
    // Gradient noise peaks near 0.7: scaled to about -1 to 1.
    return (bottom + (top - bottom) * v) * 1.414f;
}

bool CloudLayer::Make()
{
    if (Made())
    {
        return true;
    }
    constexpr size_t kTexels = static_cast<size_t>(kSide) * kSide;
    if (!m_Pixels[0].Allocate(kTexels * 4, Deki::Memory::External) ||
        !m_Pixels[1].Allocate(kTexels * 4, Deki::Memory::External))
    {
        return false;
    }
    Deki::Buffer<float> heights;
    if (!heights.Allocate(kTexels, Deki::Memory::External) || !m_Shape.Allocate(kTexels, Deki::Memory::External))
    {
        return false;
    }
    // Heaped clouds: several octaves of noise, the coarse ones bending where
    // the fine ones fall (a domain warp), so edges curl instead of lining up.
    float low = 1e9f;
    float high = -1e9f;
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
            for (int octave = 0; octave < 6; ++octave)
            {
                const float bend = octave < 2 ? 1.0f : 0.0f;
                sum += weight *
                       TilingNoise((u + warpX * bend / static_cast<float>(period) * 4.0f) * static_cast<float>(period),
                                   (v + warpY * bend / static_cast<float>(period) * 4.0f) * static_cast<float>(period),
                                   period, 101u + static_cast<uint32_t>(octave));
                weight *= 0.5f;
                period *= 2;
            }
            heights[static_cast<size_t>(y * kSide + x)] = sum;
            low = std::min(low, sum);
            high = std::max(high, sum);
        }
    }
    uint32_t counts[256] = {};
    for (size_t i = 0; i < kTexels; ++i)
    {
        m_Shape[i] = static_cast<uint8_t>(std::lround((heights[i] - low) / std::max(high - low, 1e-6f) * 255.0f));
        ++counts[m_Shape[i]];
    }
    uint32_t reaching = 0;
    for (int thickness = 255; thickness >= 0; --thickness)
    {
        reaching += counts[thickness];
        m_Reaching[thickness] = reaching;
    }
    return true;
}

// The thickness over which cloud goes from none to whole: soft edges.
constexpr float kSoftEdge = 40.0f;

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
    const float t = std::min(std::max((static_cast<float>(thickness) - m_From) / kSoftEdge, 0.0f), 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

bool CloudLayer::Alike(const Light& a, const Light& b)
{
    const auto near = [](const Deki::Vector3& p, const Deki::Vector3& q)
    { return std::fabs(p.x - q.x) < 0.005f && std::fabs(p.y - q.y) < 0.005f && std::fabs(p.z - q.z) < 0.005f; };
    return a.toward.Dot(b.toward) > 1.0f - 1e-5f && near(a.direct, b.direct) && near(a.ambient, b.ambient) &&
           std::fabs(a.cover - b.cover) < 0.002f;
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

void CloudLayer::BuildRow(int row)
{
    // The way to the light along the layer, in texels, and how far it goes
    // through a cloud's depth: a low light crosses more of it. The layer is
    // taken as 300 m deep.
    constexpr float kDepthTexels = 300.0f / (kTileMetres / static_cast<float>(kSide));
    constexpr int kSamples = 4;
    const Light& light = m_Back;
    float wayX = light.toward.x;
    float wayY = light.toward.z;
    const float level = std::sqrt(wayX * wayX + wayY * wayY);
    if (level > 1e-5f)
    {
        wayX /= level;
        wayY /= level;
    }
    const float rise = std::max(light.toward.y, 0.0f);
    const float reach = std::min(kDepthTexels * level / std::max(rise, 0.05f), 12.0f);
    // From below the horizon the light reaches the clouds' undersides.
    const float under = light.toward.y < 0.0f ? 0.6f : 1.0f;

    uint8_t* out = m_Pixels[1 - m_FrontIndex].Data() + static_cast<size_t>(row) * kSide * 4;
    for (int x = 0; x < kSide; ++x)
    {
        const float here = Covers(ShapeAt(x, row));
        float shade = 0.0f;
        for (int k = 1; k <= kSamples; ++k)
        {
            const float along = reach * static_cast<float>(k) / static_cast<float>(kSamples);
            const int sx = static_cast<int>(std::lround(static_cast<float>(x) + wayX * along));
            const int sy = static_cast<int>(std::lround(static_cast<float>(row) + wayY * along));
            shade += Covers(ShapeAt(sx, sy));
        }
        const float lit = std::exp(-shade * 0.9f) * under;
        // Cloud scatters most of what reaches it many times over, so even
        // its shaded side is bright; lit faces take the light's colour, and
        // thick cloud is a little greyer underneath.
        const float body = 1.0f - 0.1f * here;
        const Deki::Vector3 colour =
            (light.direct * (0.65f + 0.35f * lit) + light.ambient * (0.55f + 0.2f * (1.0f - here))) * body;
        const auto byte = [](float v)
        { return static_cast<uint8_t>(std::lround(std::min(std::max(v, 0.0f), 1.0f) * 255.0f)); };
        out[x * 4 + 0] = byte(colour.x);
        out[x * 4 + 1] = byte(colour.y);
        out[x * 4 + 2] = byte(colour.z);
        out[x * 4 + 3] = byte(here);
    }
}

}  // namespace DekiSky
