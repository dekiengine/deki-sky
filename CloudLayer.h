#pragma once

// The clouds, as a map laid over the sky dome and the few colours that light
// it. The sky's shaders read both; the map is made once, and the colours are
// worked out again each frame on the CPU, which costs nothing.
//
// The map is laid on the dome by direction: a direction (x, y, z) is at
// (x, z) / (y + kDomeLift) * kDomeScale in it. A flat layer overhead would
// be (x, z) / y: clouds shrink and flatten towards the horizon, as they do,
// but smear into streaks there. kDomeLift keeps most of that perspective
// and stops the smear.
//
// The shape is Perlin-Worley noise, as Horizon Zero Dawn's clouds are made:
// soft noise swelled out by packed round billows, so the clouds come in
// heaps with cauliflower edges. Each texel holds how its shape ranks among
// all of them (red), so the cloud cover is only a threshold: a cover of 0.3
// keeps the top 30%. Green and blue hold the same, blurred a little and
// more: the shaders read them for how thick the cloud is round a place.
// Alpha holds a second shape ranked the same way, long streaks for cirrus.
//
// The shaders wear the edges with the same map read finer (Horizon Zero
// Dawn's erosion), drifting a little slower than the clouds so the edges
// change as the wind carries them, and light each pixel towards the sun's
// (or the moon's) place on the dome, from one more read of the map that way: the light that comes
// through the cloud (Beer's law), brighter looking towards the light (the
// silver lining), dark edges facing it (the powder effect), and the sky's
// light, less where the cloud is thick.

#include "Daylight.h"
#include "DekiSkyAPI.h"

#include <deki/Vector.h>
#include <deki/providers/Buffer.h>

#include <cstdint>

namespace DekiSky
{

/// What kind of clouds fill the sky.
enum class CloudStyle : uint8_t
{
    Cumulus = 0,   // fair-weather heaps with clear sky between
    Broken = 1,    // wider, flatter, greyer clumps, closer together
    Overcast = 2,  // a closed grey deck, lighter where the sun is behind it
    Cirrus = 3,    // thin high wisps, streaked along the wind
};

class DEKI_SKY_API CloudLayer
{
public:
    /// Texels a side of the map, which repeats.
    static constexpr int kSide = 512;
    static constexpr int kShift = 9;
    /// How the map is laid on the dome (see above): the horizon is
    /// kDomeScale / kDomeLift from the top, in repeats of the map.
    static constexpr float kDomeLift = 0.2f;
    static constexpr float kDomeScale = 0.28f;
    /// How high the clouds are, in metres: how fast the wind moves them
    /// across the sky.
    static constexpr float kHeightMetres = 1500.0f;
    /// Texels of the colours the shaders light the map with.
    static constexpr int kLightTexels = 4;
    /// The brightest light they hold: a texel v is light (v * v) * this.
    static constexpr float kLightRange = 16.0f;

    /// What lights the clouds, in the sky's light: 1 the sun's outside the
    /// air.
    struct Light
    {
        Deki::Vector3 toward = Deki::Vector3(0.0f, 1.0f, 0.0f);  // towards the sun or the moon, in the world
        Deki::Vector3 beam = Deki::Vector3(1.0f, 1.0f, 1.0f);    // its beam reaching the clouds
        Deki::Vector3 sky = Deki::Vector3(0.04f, 0.08f, 0.16f);  // the sky's light falling on them
        Deki::Vector3 glow;  // the sky's light just over the horizon below the key light: the twilight glow
        float exposure = kSkyExposure;                           // as the sky is drawn (Daylight)
        float cover = 0.4f;                                      // 0 a clear sky, 1 overcast
        CloudStyle style = CloudStyle::Cumulus;
    };

    /// Makes the map. False when there is not enough memory.
    bool Make();
    bool Made() const { return !m_Pixels.Empty(); }

    /// The map: kSide rows of kSide RGBA texels.
    const uint8_t* Pixels() const { return m_Pixels.Data(); }
    /// How a texel's shape ranks, 0 to 1: a cover of c makes it cloud
    /// where this is over 1 - c. `channel` 0 for the heaps, 3 for the wisps.
    float RankAt(int x, int y, int channel = 0) const
    {
        return static_cast<float>(
                   m_Pixels[static_cast<size_t>((y & (kSide - 1)) * kSide + (x & (kSide - 1))) * 4 + channel]) /
               255.0f;
    }

    /// The kLightTexels RGBA texels the shaders light the map with:
    ///   0  the light of cloud in the key light's beam, as the sky is drawn
    ///      before tone mapping (see kLightRange); alpha how much light the
    ///      cloud stops, an eighth of it
    ///   1  the same in the sky's (and the ground's) light; alpha how far
    ///      the finer read wears the edges
    ///   2  towards the key light (rgb, 0 to 1 for -1 to 1); alpha the cover
    ///      (CoverOf)
    ///   3  the style: red the wisps' share of the shape, green how closed
    ///      the deck is, blue how soon cloud hides the sky (an eighth),
    ///      alpha how large the clouds are (half)
    static void LightTexels(const Light& light, uint8_t* out);
    /// How much of the sky `style` covers with the Sky's `cover`: some
    /// styles close it more. The shaders take it in uColor's alpha.
    static float CoverOf(CloudStyle style, float cover);
    /// The look of `style` as the Mobile and Medium shader takes it in
    /// uParams: how much finer the map is read, how wispy, how closed a deck.
    static Deki::Vector3 LookOf(CloudStyle style);

private:
    Deki::Buffer<uint8_t> m_Pixels;
};

/// Gradient noise on a lattice `period` cells a side that wraps, so it
/// tiles: at (x, y) in cells, about -1 to 1. Exposed for its test.
DEKI_SKY_API float TilingNoise(float x, float y, int period, uint32_t seed);

/// Value noise on a lattice `across` by `down` cells that wraps, so it
/// tiles: about 0 to 1. Long cells make streaks. Exposed for its test.
DEKI_SKY_API float TilingStreaks(float x, float y, int across, int down, uint32_t seed);

/// Billows on a lattice `period` cells a side that wraps: one point in each
/// cell, 1 on a point, falling to 0 a cell away from the nearest (inverted
/// Worley noise). Exposed for its test.
DEKI_SKY_API float TilingBillows(float x, float y, int period, uint32_t seed);

}  // namespace DekiSky
