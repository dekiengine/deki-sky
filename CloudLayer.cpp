#include "CloudLayer.h"

#include "SunPath.h"

#include <deki/providers/FileSystem.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace DekiSky
{

namespace
{

// The map as Make made it, kept in the game's own files (F:/): making it
// takes a small device's CPU half a second at every start (the RG40XX H's),
// reading it back a few hundredths. Not in the editor, whose files are the
// project's. kKeptVersion goes up whenever Make makes another map.
constexpr uint32_t kKeptMagic = 0x504D4344u;  // "DCMP"
constexpr uint32_t kKeptVersion = 2;

void KeptPath(uint32_t seed, char* path, size_t room)
{
    std::snprintf(path, room, "F:/clouds-%u-%u-%u.bin", static_cast<unsigned>(seed),
                  static_cast<unsigned>(CloudLayer::kSide), static_cast<unsigned>(kKeptVersion));
}

}  // namespace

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

// Each style's look (CloudLayer::Look), in CloudStyle's order.
constexpr CloudLayer::Look kLooks[] = {
    { 3.0f, 0.6f, 0.0f, 0.0f, 7.0f, 1.0f, 0.0f, 0.18f, 1.0f },    // Cumulus
    { 3.5f, 0.45f, 0.0f, 0.0f, 5.0f, 1.2f, 0.3f, 0.18f, 1.0f },   // Broken
    { 2.0f, 0.2f, 0.0f, 0.6f, 3.0f, 1.25f, 0.5f, 0.18f, 1.0f },   // Overcast
    { 0.4f, 0.0f, 1.0f, 0.0f, 1.3f, 0.55f, 0.15f, 0.18f, 1.0f },  // Cirrus
    { 5.0f, 0.0f, 0.0f, 1.0f, 3.0f, 1.4f, 0.7f, 0.05f, 0.25f },   // Storm
    { 2.0f, 0.0f, 0.0f, 1.0f, 3.0f, 1.3f, 0.55f, 0.4f, 1.9f },    // Snow
    { 3.0f, 0.0f, 0.0f, 1.0f, 3.0f, 1.35f, 0.6f, 0.24f, 0.8f },   // Rain
};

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

float TilingDomes(float x, float y, int period, uint32_t seed, float smallest, float largest, float share)
{
    const int x0 = static_cast<int>(std::floor(x));
    const int y0 = static_cast<int>(std::floor(y));
    float highest = 0.0f;
    for (int dy = -1; dy <= 1; ++dy)
    {
        for (int dx = -1; dx <= 1; ++dx)
        {
            const uint32_t h = CornerHash(x0 + dx, y0 + dy, period, seed);
            // A second number for the cell: how large its dome is, and whether it has one.
            const uint32_t h2 = Mix(h ^ 0x68E31DA4U);
            if (static_cast<float>(h2 >> 16) / 65535.0f >= share)
            {
                continue;
            }
            const float px = static_cast<float>(x0 + dx) + static_cast<float>(h & 0xFFFFU) / 65536.0f;
            const float py = static_cast<float>(y0 + dy) + static_cast<float>(h >> 16) / 65536.0f;
            // Small domes are common, large ones few.
            const float size = static_cast<float>(h2 & 0xFFFFU) / 65535.0f;
            const float radius = smallest + (largest - smallest) * size * size;
            const float away = ((px - x) * (px - x) + (py - y) * (py - y)) / (radius * radius);
            if (away < 1.0f)
            {
                highest = std::max(highest, (1.0f - away) * radius / largest);
            }
        }
    }
    return highest;
}

bool CloudLayer::Make(uint32_t seed)
{
    if (Made() && seed == m_Seed)
    {
        return true;
    }
    m_Seed = seed;
    if (LoadKept(seed))
    {
        return true;
    }
    // Mixed into every noise's own number: 0 keeps them as they always were.
    const uint32_t s = seed * 0x9E3779B9u;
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
    // Heaps: a few large domes, with smaller ones on them and beside them,
    // and smaller ones again on those, as a cumulus is a pile of rounded
    // towers. A smaller dome counts only as far as there is heap under it,
    // so they gather into clouds with clear sky between and do not lie
    // about as dots. All of it is bent a little (a domain warp) so no
    // outline is a circle, and soft noise makes some heaps taller than
    // others and keeps the clear sky in an order of its own: a growing
    // cover spreads the clouds out from the heaps.
    for (int y = 0; y < kSide; ++y)
    {
        for (int x = 0; x < kSide; ++x)
        {
            const float u = static_cast<float>(x) / static_cast<float>(kSide);
            const float v = static_cast<float>(y) / static_cast<float>(kSide);
            const float wu = u + TilingNoise(u * 6.0f, v * 6.0f, 6, 11u ^ s) * 0.03f +
                             TilingNoise(u * 14.0f, v * 14.0f, 14, 12u ^ s) * 0.012f;
            const float wv = v + TilingNoise(u * 6.0f, v * 6.0f, 6, 23u ^ s) * 0.03f +
                             TilingNoise(u * 14.0f, v * 14.0f, 14, 24u ^ s) * 0.012f;
            constexpr float kOnHeap = 1.6f;  // how soon a smaller dome counts in full
            float heap = TilingDomes(wu * 6.0f, wv * 6.0f, 6, 301u ^ s, 0.25f, 0.62f, 0.75f);
            heap += 0.45f * TilingDomes(wu * 13.0f, wv * 13.0f, 13, 302u ^ s, 0.3f, 0.75f, 1.0f) *
                    std::min(heap * kOnHeap, 1.0f);
            heap += 0.22f * TilingDomes(wu * 27.0f, wv * 27.0f, 27, 303u ^ s, 0.35f, 0.8f, 1.0f) *
                    std::min(heap * kOnHeap, 1.0f);
            heap += 0.1f * TilingDomes(wu * 55.0f, wv * 55.0f, 55, 304u ^ s, 0.4f, 0.85f, 1.0f) *
                    std::min(heap * kOnHeap, 1.0f);
            const float soft = 0.5f + 0.5f * TilingNoise(u * 4.0f, v * 4.0f, 4, 401u ^ s) +
                               0.25f * TilingNoise(u * 8.0f, v * 8.0f, 8, 402u ^ s);
            shape[static_cast<size_t>(y * kSide + x)] = heap * (0.6f + 0.8f * soft) + 0.12f * soft;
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
            const float bend = (TilingStreaks(u * 3.0f, v * 3.0f, 3, 3, 7u ^ s) - 0.5f) * 0.25f;
            float sum = 0.0f;
            float weight = 0.5f;
            int across = 2;
            int down = 16;
            for (int octave = 0; octave < 5; ++octave)
            {
                sum += weight * TilingStreaks(u * static_cast<float>(across), (v + bend) * static_cast<float>(down),
                                              across, down, (50u + static_cast<uint32_t>(octave)) ^ s);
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
    Keep(seed);
    return true;
}

bool CloudLayer::LoadKept([[maybe_unused]] uint32_t seed)
{
#ifdef DEKI_EDITOR
    return false;
#else
    char path[64];
    KeptPath(seed, path, sizeof(path));
    Deki::IFileSystem* files = Deki::FileSystem::GetFileSystemForPath(path);
    if (!files || !files->FileExists(path))
    {
        return false;
    }
    Deki::IFileSystem::FileHandle file = files->OpenFile(path, Deki::IFileSystem::OpenMode::ReadBinary);
    if (!file)
    {
        return false;
    }
    constexpr size_t kBytes = static_cast<size_t>(kSide) * kSide * 4;
    uint32_t head[2] = {};  // the magic, the bytes
    bool read = files->ReadFile(file, head, sizeof(head)) == sizeof(head) && head[0] == kKeptMagic &&
                head[1] == kBytes && m_Pixels.Allocate(kBytes, Deki::Memory::External) &&
                files->ReadFile(file, m_Pixels.Data(), kBytes) == kBytes;
    files->CloseFile(file);
    if (!read)
    {
        m_Pixels.Reset();
    }
    return read;
#endif
}

void CloudLayer::Keep([[maybe_unused]] uint32_t seed) const
{
#ifdef DEKI_EDITOR
#else
    char path[64];
    KeptPath(seed, path, sizeof(path));
    Deki::IFileSystem* files = Deki::FileSystem::GetFileSystemForPath(path);
    Deki::IFileSystem::FileHandle file =
        files ? files->OpenFile(path, Deki::IFileSystem::OpenMode::WriteBinary) : nullptr;
    if (!file)
    {
        return;
    }
    const uint32_t head[2] = { kKeptMagic, static_cast<uint32_t>(m_Pixels.Count()) };
    files->WriteFile(file, head, sizeof(head));
    files->WriteFile(file, m_Pixels.Data(), m_Pixels.Count());
    files->CloseFile(file);
#endif
}

CloudLayer::Look CloudLayer::StyleLook(CloudStyle style)
{
    return kLooks[std::min(static_cast<int>(style), static_cast<int>(CloudStyle::Rain))];
}

CloudLayer::Look CloudLayer::Mix(const Look& from, const Look& to, float t)
{
    t = std::min(std::max(t, 0.0f), 1.0f);
    const auto mix = [t](float a, float b) { return a * (1.0f - t) + b * t; };
    Look out;
    out.absorb = mix(from.absorb, to.absorb);
    out.wear = mix(from.wear, to.wear);
    out.wisps = mix(from.wisps, to.wisps);
    out.deck = mix(from.deck, to.deck);
    out.opaque = mix(from.opaque, to.opaque);
    out.size = mix(from.size, to.size);
    out.moreCover = mix(from.moreCover, to.moreCover);
    out.through = mix(from.through, to.through);
    out.lit = mix(from.lit, to.lit);
    return out;
}

CloudLayer::Look CloudLayer::Thinned(const Look& look, float cover)
{
    constexpr float kFull = 0.25f;  // below this cover they start to thin
    const float t = std::min(std::max(cover / kFull, 0.0f), 1.0f);
    const float ramp = t * t * (3.0f - 2.0f * t);
    Look out = look;
    out.deck *= ramp;
    out.moreCover *= ramp;
    return out;
}

float CloudLayer::ExposureToShow(const Light& light, float brightness)
{
    // As LightTexels lights cloud, in the sky's light and what the shaders
    // make of the beam on a side turned neither to it nor from it, and as
    // they tone map it: 1 - e^-(light times exposure).
    constexpr float kGroundAlbedo = 0.3f;
    constexpr float kBeamShare = 0.4f;
    const Deki::Vector3 ground = (light.beam * std::max(light.toward.y, 0.0f) + light.sky) * kGroundAlbedo;
    const float lit =
        Luminance((light.sky + ground) * kSkyBrightness + light.beam * (kBeamBrightness * kBeamShare)) * light.look.lit;
    return -std::log(1.0f - std::min(std::max(brightness, 0.0f), 0.97f)) / std::max(lit, 1e-9f);
}

float CloudLayer::CoverOf(const Look& look, float cover)
{
    return cover > 0.0f ? std::min(cover + look.moreCover, 1.0f) : 0.0f;
}

float CloudLayer::Shade(const Look& look, float cover)
{
    // A cloud as thick as the style's stops 1 - e^-absorb of the beam.
    return CoverOf(look, cover) * (1.0f - std::exp(-look.absorb));
}

float CloudLayer::Lightning(double seconds, float often)
{
    if (often <= 0.0f)
    {
        return 0.0f;
    }
    // Half-second slots, each with a flash by chance, somewhere in its first
    // part, so a flash ends inside its slot.
    constexpr double kSlot = 0.5;
    const double slot = std::floor(seconds / kSlot);
    uint32_t h = static_cast<uint32_t>(static_cast<int64_t>(slot)) * 0x9E3779B1u;
    const auto next = [&h]()
    {
        h ^= h >> 15;
        h *= 0x2C1B3C6Du;
        h ^= h >> 12;
        h *= 0x297A2D39u;
        h ^= h >> 15;
        return static_cast<float>(h & 0xFFFFFF) / 16777215.0f;
    };
    const float chance = next();
    const float start = next() * 0.12f;
    const float strength = 0.5f + 0.5f * next();
    if (chance >= std::min(often, 1.0f) * 0.25f)
    {
        return 0.0f;
    }
    const float t = static_cast<float>(seconds - slot * kSlot) - start;
    if (t < 0.0f || t > 0.35f)
    {
        return 0.0f;
    }
    // A flash, and a second flicker just after.
    const float first = std::exp(-t * 14.0f);
    const float second = t > 0.09f ? 0.7f * std::exp(-(t - 0.09f) * 11.0f) : 0.0f;
    return std::min(first + second, 1.0f) * strength;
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

void CloudLayer::ShadeMap(const Look& look, float cover, float phase, uint8_t* out) const
{
    ShadeRows(look, cover, phase, 0, kShadeSide, out);
}

void CloudLayer::ShadeRows(const Look& look, float cover, float phase, int first, int count, uint8_t* out) const
{
    // As the shaders lay cloud: a texel whose rank is over 1 - cover is
    // cloud, the more the further over, and a deck closes the rest. A byte
    // is a block of texels' share of cloud, so the shade is soft; cloud
    // stops e^-(how much) of the beam.
    const float covers = CoverOf(look, cover);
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

float CloudLayer::ShadePerMetre(const Look& look, float shadowSize)
{
    // About eight clouds across the map; larger clouds read coarser.
    constexpr float kCloudsAcross = 8.0f;
    return 1.0f / (std::max(shadowSize, 1.0f) * kCloudsAcross * look.size);
}

float CloudLayer::SkyPerMetre(const Look& look)
{
    // Overhead the dome lays kDomeScale / (1 + kDomeLift) repeats over the
    // clouds' height.
    return kDomeScale / (1.0f + kDomeLift) / kHeightMetres / look.size;
}

Deki::Vector3 CloudLayer::LookOf(const Look& look)
{
    return Deki::Vector3(1.0f / look.size, look.wisps, look.deck);
}

Deki::Vector3 CloudLayer::DeckRadiance(const Light& light)
{
    // As the shaders light a deck: the sky's and the ground's light, less
    // where it is thick (half way here).
    constexpr float kGroundAlbedo = 0.3f;
    const Deki::Vector3 ground = (light.beam * std::max(light.toward.y, 0.0f) + light.sky) * kGroundAlbedo;
    return (light.sky + ground) * (kSkyBrightness * light.look.lit * (1.0f - (0.2f + 0.3f * light.look.deck) * 0.5f));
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
    const Look& look = light.look;
    const float cover = CoverOf(look, light.cover);
    // A storm's deck is lit dimly all through (Look::lit).
    put(0, encode((light.beam * kBeamBrightness + light.glow * kGlowBrightness) * look.lit), look.absorb / 8.0f);
    // Lightning lights them from inside, bluish white, as bright to the eye
    // whatever the exposure.
    constexpr float kFlashSeen = 6.0f;
    const Deki::Vector3 flash =
        Deki::Vector3(0.88f, 0.92f, 1.0f) * (light.flash * kFlashSeen / std::max(light.exposure, 1e-3f));
    put(1, encode((light.sky + ground) * (kSkyBrightness * look.lit) + flash), look.wear);
    put(2, light.toward.Normalized() * 0.5f + Deki::Vector3(0.5f, 0.5f, 0.5f), cover);
    put(3, Deki::Vector3(look.wisps, look.deck, look.opaque / 8.0f), look.size / 2.0f);
    put(4, Deki::Vector3(), light.change);
    // Places 0 to 1 in 16 bits each: the clouds move by a texel of the map
    // in many frames, so 8 bits would step.
    const auto sixteen = [&](int texel, float a, float b)
    {
        const auto code = [](float v)
        { return static_cast<uint32_t>(std::lround(std::min(std::max(v, 0.0f), 1.0f) * 65535.0f)); };
        const uint32_t ca = code(a);
        const uint32_t cb = code(b);
        out[texel * 4 + 0] = static_cast<uint8_t>(ca >> 8);
        out[texel * 4 + 1] = static_cast<uint8_t>(ca & 255u);
        out[texel * 4 + 2] = static_cast<uint8_t>(cb >> 8);
        out[texel * 4 + 3] = static_cast<uint8_t>(cb & 255u);
    };
    sixteen(5, light.driftX, light.driftZ);
    sixteen(6, light.fineX, light.fineZ);
    sixteen(7, light.phase, 0.0f);
    sixteen(8, light.streakX, light.streakZ);
}

}  // namespace DekiSky
