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

/// `values` blurred in place over `radius` texels each way, twice across and
/// twice down (near a Gaussian), wrapping round the edges; `spare` as big.
void Blur(float* values, float* spare, int radius)
{
    constexpr int kSide = CloudLayer::kSide;
    const float share = 1.0f / static_cast<float>(2 * radius + 1);
    for (int pass = 0; pass < 4; ++pass)
    {
        const bool across = pass % 2 == 0;
        for (int line = 0; line < kSide; ++line)
        {
            const auto at = [&](int i)
            {
                const int wrapped = i & (kSide - 1);
                return static_cast<size_t>(across ? line * kSide + wrapped : wrapped * kSide + line);
            };
            float sum = 0.0f;
            for (int i = -radius; i <= radius; ++i)
            {
                sum += values[at(i)];
            }
            for (int i = 0; i < kSide; ++i)
            {
                spare[at(i)] = sum * share;
                sum += values[at(i + radius + 1)] - values[at(i - radius)];
            }
        }
        std::copy(spare, spare + static_cast<size_t>(kSide) * kSide, values);
    }
}

// How bright cloud is in the key light's beam and in the sky's light, for
// each unit of either.
constexpr float kBeamBrightness = 0.12f;
constexpr float kSkyBrightness = 0.08f;
constexpr float kGlowBrightness = 0.12f;

// Each style: how much light the cloud stops, how far the edges wear,
// the wisps' share, how closed the deck is, how soon cloud hides the
// sky, how large the clouds are, and how much it adds to the cover.
struct Look
{
    float absorb, wear, wisps, deck, opaque, size, moreCover;
};
constexpr Look kLooks[] = {
    { 3.0f, 0.6f, 0.0f, 0.0f, 4.0f, 1.0f, 0.0f },    // Cumulus
    { 3.5f, 0.45f, 0.0f, 0.0f, 3.5f, 1.2f, 0.3f },   // Broken
    { 2.0f, 0.2f, 0.0f, 0.6f, 3.0f, 1.25f, 0.5f },   // Overcast
    { 0.4f, 0.0f, 1.0f, 0.0f, 1.3f, 0.55f, 0.15f },  // Cirrus
};

const Look& StyleLook(CloudStyle style)
{
    return kLooks[std::min(static_cast<int>(style), 3)];
}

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

float TilingStreaks(float x, float y, int across, int down, uint32_t seed)
{
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(x0);
    const float fy = y - static_cast<float>(y0);
    const float u = fx * fx * (3.0f - 2.0f * fx);
    const float v = fy * fy * (3.0f - 2.0f * fy);
    const auto corner = [&](int dx, int dy)
    {
        const uint32_t cx = static_cast<uint32_t>((((x0 + dx) % across) + across) % across);
        const uint32_t cy = static_cast<uint32_t>((((y0 + dy) % down) + down) % down);
        return static_cast<float>(Mix(cx * 73856093U ^ cy * 19349663U ^ seed) & 0xFFFFU) / 65535.0f;
    };
    const float bottom = corner(0, 0) + (corner(1, 0) - corner(0, 0)) * u;
    const float top = corner(0, 1) + (corner(1, 1) - corner(0, 1)) * u;
    return bottom + (top - bottom) * v;
}

float TilingBillows(float x, float y, int period, uint32_t seed)
{
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    float nearest = 4.0f;
    for (int dy = -1; dy <= 1; ++dy)
    {
        for (int dx = -1; dx <= 1; ++dx)
        {
            const uint32_t h = CornerHash(x0 + dx, y0 + dy, period, seed);
            const float px = static_cast<float>(x0 + dx) + static_cast<float>(h & 0xFFFFU) / 65536.0f;
            const float py = static_cast<float>(y0 + dy) + static_cast<float>(h >> 16) / 65536.0f;
            nearest = std::min(nearest, (px - x) * (px - x) + (py - y) * (py - y));
        }
    }
    return 1.0f - std::min(std::sqrt(nearest), 1.0f);
}

bool CloudLayer::Make()
{
    if (Made())
    {
        return true;
    }
    constexpr size_t kTexels = static_cast<size_t>(kSide) * kSide;
    constexpr int kBins = 4096;
    Deki::Buffer<float> shape;
    Deki::Buffer<float> blurred;
    Deki::Buffer<float> spare;
    Deki::Buffer<uint32_t> below;
    if (!shape.Allocate(kTexels, Deki::Memory::External) || !blurred.Allocate(kTexels, Deki::Memory::External) ||
        !spare.Allocate(kTexels, Deki::Memory::External) || !below.Allocate(kBins + 1, Deki::Memory::External) ||
        !m_Pixels.Allocate(kTexels * 4, Deki::Memory::External))
    {
        return false;
    }
    // Perlin-Worley: soft noise, bent a little where coarser noise falls (a
    // domain warp) so the heaps curl, swelled out by packed round billows:
    // remap(perlin, billows - 1, 1, 0, 1).
    for (int y = 0; y < kSide; ++y)
    {
        for (int x = 0; x < kSide; ++x)
        {
            const float u = static_cast<float>(x) / static_cast<float>(kSide);
            const float v = static_cast<float>(y) / static_cast<float>(kSide);
            const float wu = u + TilingNoise(u * 4.0f, v * 4.0f, 4, 11u) * 0.03f;
            const float wv = v + TilingNoise(u * 4.0f, v * 4.0f, 4, 23u) * 0.03f;
            float perlin = 0.5f;
            float weight = 0.5f;
            int period = 6;
            for (int octave = 0; octave < 5; ++octave)
            {
                perlin += weight * TilingNoise(wu * static_cast<float>(period), wv * static_cast<float>(period), period,
                                               101u + static_cast<uint32_t>(octave));
                weight *= 0.5f;
                period *= 2;
            }
            const float billows = 0.625f * TilingBillows(wu * 12.0f, wv * 12.0f, 12, 201u) +
                                  0.25f * TilingBillows(wu * 24.0f, wv * 24.0f, 24, 202u) +
                                  0.125f * TilingBillows(wu * 48.0f, wv * 48.0f, 48, 203u);
            shape[static_cast<size_t>(y * kSide + x)] = (perlin - (billows - 1.0f)) / (2.0f - billows);
        }
    }
    // Each texel's rank among them all, so a cover is a threshold.
    const auto rank = [&](float* values)
    {
        float low = 1e9f;
        float high = -1e9f;
        for (size_t i = 0; i < kTexels; ++i)
        {
            low = std::min(low, values[i]);
            high = std::max(high, values[i]);
        }
        const float toBin = static_cast<float>(kBins - 1) / std::max(high - low, 1e-6f);
        std::fill(below.Data(), below.Data() + kBins + 1, 0u);
        for (size_t i = 0; i < kTexels; ++i)
        {
            ++below[static_cast<size_t>((values[i] - low) * toBin) + 1];
        }
        for (size_t bin = 1; bin <= static_cast<size_t>(kBins); ++bin)
        {
            below[bin] += below[bin - 1];
        }
        for (size_t i = 0; i < kTexels; ++i)
        {
            const size_t bin = static_cast<size_t>((values[i] - low) * toBin);
            values[i] = (static_cast<float>(below[bin]) + 0.5f * static_cast<float>(below[bin + 1] - below[bin])) /
                        static_cast<float>(kTexels);
        }
    };
    rank(shape.Data());
    const auto byte = [](float v)
    { return static_cast<uint8_t>(std::lround(std::min(std::max(v, 0.0f), 1.0f) * 255.0f)); };
    for (size_t i = 0; i < kTexels; ++i)
    {
        m_Pixels[i * 4 + 0] = byte(shape[i]);
    }
    // Blurred a little and more: how thick the cloud is round a place.
    std::copy(shape.Data(), shape.Data() + kTexels, blurred.Data());
    Blur(blurred.Data(), spare.Data(), 2);
    for (size_t i = 0; i < kTexels; ++i)
    {
        m_Pixels[i * 4 + 1] = byte(blurred[i]);
    }
    Blur(blurred.Data(), spare.Data(), 6);
    for (size_t i = 0; i < kTexels; ++i)
    {
        m_Pixels[i * 4 + 2] = byte(blurred[i]);
    }
    // The wisps: noise in long cells, bent a little so the streaks curl.
    for (int y = 0; y < kSide; ++y)
    {
        for (int x = 0; x < kSide; ++x)
        {
            const float u = static_cast<float>(x) / static_cast<float>(kSide);
            const float v = static_cast<float>(y) / static_cast<float>(kSide);
            const float bend = (TilingStreaks(u * 3.0f, v * 3.0f, 3, 3, 7u) - 0.5f) * 0.25f;
            float sum = 0.0f;
            float weight = 0.5f;
            int across = 2;
            int down = 16;
            for (int octave = 0; octave < 5; ++octave)
            {
                sum += weight * TilingStreaks(u * static_cast<float>(across), (v + bend) * static_cast<float>(down),
                                              across, down, 50u + static_cast<uint32_t>(octave));
                weight *= 0.5f;
                across *= 2;
                down *= 2;
            }
            shape[static_cast<size_t>(y * kSide + x)] = sum;
        }
    }
    rank(shape.Data());
    for (size_t i = 0; i < kTexels; ++i)
    {
        m_Pixels[i * 4 + 3] = byte(shape[i]);
    }
    return true;
}

float CloudLayer::CoverOf(CloudStyle style, float cover)
{
    return cover > 0.0f ? std::min(cover + StyleLook(style).moreCover, 1.0f) : 0.0f;
}

float CloudLayer::Shade(CloudStyle style, float cover)
{
    // A cloud as thick as the style's stops 1 - e^-absorb of the beam.
    return CoverOf(style, cover) * (1.0f - std::exp(-StyleLook(style).absorb));
}

float CloudLayer::ChangeAt(float u, float v, float phase)
{
    constexpr float kTurn = 6.2831853f;
    const float a = std::sin(kTurn * (3.0f * u + v) + phase);
    const float b = std::sin(kTurn * (2.0f * v - u) - phase * 0.77f);
    const float c = std::sin(kTurn * (2.0f * u - 3.0f * v) + phase * 0.61f + 1.7f);
    return (a + b + c) * (1.0f / 3.0f);
}

float CloudLayer::WindToMap()
{
    return kDomeScale / (1.0f + kDomeLift) / kHeightMetres;
}

void CloudLayer::ShadeMap(CloudStyle style, float cover, float phase, uint8_t* out) const
{
    ShadeRows(style, cover, phase, 0, kShadeSide, out);
}

void CloudLayer::ShadeRows(CloudStyle style, float cover, float phase, int first, int count, uint8_t* out) const
{
    // As the shaders lay cloud: a texel whose rank is over 1 - cover is
    // cloud, the more the further over, and a deck closes the rest. A byte
    // is a block of texels' share of cloud, so the shade is soft; cloud
    // stops e^-(how much) of the beam.
    const Look& look = StyleLook(style);
    const float covers = CoverOf(style, cover);
    const float from = 1.0f - covers;
    const float span = std::max(covers, 0.02f);
    const float deck = covers > 0.0f ? look.deck : 0.0f;
    constexpr int kBlock = kSide / kShadeSide;
    for (int y = first; y < first + count && y < kShadeSide; ++y)
    {
        for (int x = 0; x < kShadeSide; ++x)
        {
            float density = 0.0f;
            if (covers > 0.0f)
            {
                // The change is slow across the map: one for the block.
                const float grows = kChange * ChangeAt((static_cast<float>(x) + 0.5f) / kShadeSide,
                                                       (static_cast<float>(y) + 0.5f) / kShadeSide, phase);
                for (int by = 0; by < kBlock; ++by)
                {
                    for (int bx = 0; bx < kBlock; ++bx)
                    {
                        const float rank = RankAt(x * kBlock + bx, y * kBlock + by) + grows;
                        density += std::min(std::max((rank - from) / span, 0.0f), 1.0f);
                    }
                }
                density /= static_cast<float>(kBlock * kBlock);
            }
            const float through = std::exp(-(density * 2.0f + deck) * look.absorb);
            out[y * kShadeSide + x] = static_cast<uint8_t>(std::lround(through * 255.0f));
        }
    }
}

float CloudLayer::ShadePerMetre(CloudStyle style, float shadowSize)
{
    // About eight clouds across the map; larger clouds read coarser.
    constexpr float kCloudsAcross = 8.0f;
    return 1.0f / (std::max(shadowSize, 1.0f) * kCloudsAcross * StyleLook(style).size);
}

float CloudLayer::SkyPerMetre(CloudStyle style)
{
    // Overhead the dome lays kDomeScale / (1 + kDomeLift) repeats over the
    // clouds' height.
    return kDomeScale / (1.0f + kDomeLift) / kHeightMetres / StyleLook(style).size;
}

Deki::Vector3 CloudLayer::LookOf(CloudStyle style)
{
    const Look& look = StyleLook(style);
    return Deki::Vector3(1.0f / look.size, look.wisps, look.deck);
}

void CloudLayer::LightTexels(const Light& light, uint8_t* out)
{
    const auto byte = [](float v)
    { return static_cast<uint8_t>(std::lround(std::min(std::max(v, 0.0f), 1.0f) * 255.0f)); };
    const auto put = [&](int texel, const Deki::Vector3& colour, float alpha)
    {
        out[texel * 4 + 0] = byte(colour.x);
        out[texel * 4 + 1] = byte(colour.y);
        out[texel * 4 + 2] = byte(colour.z);
        out[texel * 4 + 3] = byte(alpha);
    };
    // Light as the sky is drawn, before it is tone mapped: the shaders add
    // it up and tone map it as the sky's. Square roots of a share of
    // kLightRange keep dark colours precise in 8 bits.
    const auto encode = [&](const Deki::Vector3& linear)
    {
        const auto one = [&](float v) { return std::sqrt(std::max(v * light.exposure, 0.0f) / kLightRange); };
        return Deki::Vector3(one(linear.x), one(linear.y), one(linear.z));
    };
    // Under a cloud, the ground lights it as well as the sky: greyer and
    // warmer than the sky's blue.
    constexpr float kGroundAlbedo = 0.3f;
    const Deki::Vector3 ground = (light.beam * std::max(light.toward.y, 0.0f) + light.sky) * kGroundAlbedo;
    // The side turned to the key light is lit by its beam and, once the
    // sun is down, by the bright twilight glow under it.
    const Look& look = StyleLook(light.style);
    const float cover = CoverOf(light.style, light.cover);
    put(0, encode(light.beam * kBeamBrightness + light.glow * kGlowBrightness), look.absorb / 8.0f);
    put(1, encode((light.sky + ground) * kSkyBrightness), look.wear);
    put(2, light.toward.Normalized() * 0.5f + Deki::Vector3(0.5f, 0.5f, 0.5f), cover);
    put(3, Deki::Vector3(look.wisps, look.deck, look.opaque / 8.0f), look.size / 2.0f);
    put(4, Deki::Vector3(), light.change);
    for (int texel = 5; texel < kLightTexels; ++texel)
    {
        put(texel, Deki::Vector3(), 0.0f);
    }
}

}  // namespace DekiSky
