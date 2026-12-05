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
// The shape is heaps of domes: a few large ones, each with smaller ones on
// it and beside it, and smaller ones again on those, as a cumulus is a pile
// of rounded towers with clear sky between. Each texel holds how its shape
// ranks among all of them (red), so the cloud cover is only a threshold: a
// cover of 0.3 keeps the top 30%. Green and blue hold the same, blurred a little and
// more: the shaders read them for how thick the cloud is round a place.
// Alpha holds a second shape ranked the same way, long streaks for cirrus.
//
// The shaders wear the edges with the same map read finer (Horizon Zero
// Dawn's erosion), drifting a little slower than the clouds so the edges
// change as the wind carries them, and light each pixel from one more read
// of the map, towards the sun's (or the moon's) place on the dome: a
// heap's side turned that way is in the beam, the side turned from it and
// its middle are in its own shade, brighter looking towards the light (the
// silver lining), and the sky's light, less under a heap.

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
    Storm = 4,     // a dark, low thundercloud deck that lets little light through
    Snow = 5,      // a soft, pale grey deck, as before and while it snows
    Rain = 6,      // a closed, flat grey deck, darker than Overcast: steady rain with no thunder in it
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
    static constexpr int kLightTexels = 16;
    static constexpr int kLightShift = 4;
    /// How much the clouds grow and shrink as they change (ChangeAt), in
    /// rank, and the fastest they do, in radians a second.
    static constexpr float kChange = 0.2f;
    static constexpr float kFastestChange = 0.2f;
    /// The brightest light they hold: a texel v is light (v * v) * this.
    static constexpr float kLightRange = 16.0f;

    /// How a style of cloud looks: how much light a cloud stops, how far the
    /// edges wear, the wisps' share, how closed the deck is, how soon cloud
    /// hides the sky, how large the clouds are, how much it adds to the
    /// cover, how much of the light on a closed deck comes through, and how
    /// brightly the sky lights the clouds. A Sky blends two as the weather
    /// changes (Mix).
    struct Look
    {
        float absorb = 3.0f;
        float wear = 0.6f;
        float wisps = 0.0f;
        float deck = 0.0f;
        float opaque = 4.0f;
        float size = 1.0f;
        float moreCover = 0.0f;
        float through = 0.18f;
        float lit = 1.0f;
        bool operator==(const Look&) const = default;
    };
    /// The look of `style`.
    static Look StyleLook(CloudStyle style);
    /// `from` blended to `to` by `t`, 0 to 1.
    static Look Mix(const Look& from, const Look& to, float t);
    /// `look` with `cover` of the sky clouded: towards a clear sky a deck
    /// opens and the style's extra cover goes, so clouds thin out to
    /// nothing rather than vanish at once.
    static Look Thinned(const Look& look, float cover);

    /// What lights the clouds, in the sky's light: 1 the sun's outside the
    /// air.
    struct Light
    {
        Deki::Vector3 toward = Deki::Vector3(0.0f, 1.0f, 0.0f);  // towards the sun or the moon, in the world
        Deki::Vector3 beam = Deki::Vector3(1.0f, 1.0f, 1.0f);    // its beam reaching the clouds
        Deki::Vector3 sky = Deki::Vector3(0.04f, 0.08f, 0.16f);  // the sky's light falling on them
        Deki::Vector3 glow;             // the sky's light just over the horizon below the key light: the twilight glow
        float exposure = kSkyExposure;  // as the sky is drawn (Daylight)
        float cover = 0.4f;             // 0 a clear sky, 1 overcast
        Look look;                      // the clouds' style, or a blend of two
        float flash = 0.0f;             // a lightning flash lighting them from inside, 0 to 1 (Lightning)
        float change = 0.0f;            // how fast the clouds change, 0 to 1 (the Sky's Cloud Change)
        // How far the wind has moved the clouds, in repeats of the map (x
        // and z), and the finer read kDetail times finer at 0.85 of the
        // speed; each 0 to 1, as the map repeats. How far they have changed,
        // 0 to 1 of kPhaseRange (ChangeAt's phase).
        float driftX = 0.0f;
        float driftZ = 0.0f;
        float fineX = 0.0f;
        float fineZ = 0.0f;
        float phase = 0.0f;
        // How far the wind has moved them along and across the way cirrus
        // streaks lie (the shaders' uColor red and green), 0 to 1 each.
        float streakX = 0.0f;
        float streakZ = 0.0f;
    };

    /// How much finer the shaders read the map to wear the edges
    /// (sky-clouds.shader's kDetail), and how far ChangeAt's phase runs
    /// before it starts again.
    static constexpr float kDetail = 6.0f;
    static constexpr float kPhaseRange = 628.31853f;

    /// Makes the map for `seed` (0 the clouds as they always were, each
    /// other number another sky), again when the seed changes. False when
    /// there is not enough memory.
    bool Make(uint32_t seed = 0);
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
    ///   4  alpha how fast the clouds change (ChangeAt), 1 kFastestChange
    ///   5  how far the wind has moved them (driftX, driftZ), each in 16
    ///      bits: red and green high and low of x, blue and alpha of z
    ///   6  the same for the finer read (fineX, fineZ)
    ///   7  red and green: how far they have changed (phase), 16 bits
    ///   8  how far the wind has moved them in the cirrus streaks' place
    ///      (streakX, streakZ), as texel 5
    ///   9 to 15 unused
    static void LightTexels(const Light& light, uint8_t* out);
    /// The exposure at which a cloud's side under `light`, turned neither
    /// to the key light nor from it, shows `brightness` bright (0 to 1,
    /// before sRGB): a painted sky's clouds are drawn by it, so they are as
    /// dark as the night is painted.
    static float ExposureToShow(const Light& light, float brightness);
    /// The light of a closed deck's underside under `light`, as the sky is
    /// drawn before tone mapping and exposure (give it to ToDisplay with
    /// the light's exposure): what rain and snow fade the distance into.
    static Deki::Vector3 DeckRadiance(const Light& light);
    /// How much of the sky `style` covers with the Sky's `cover`: some
    /// styles close it more. The shaders take it in uColor's alpha.
    static float CoverOf(const Look& look, float cover);
    static float CoverOf(CloudStyle style, float cover) { return CoverOf(StyleLook(style), cover); }
    /// How much of the sun's beam clouds of `style` hold back with the Sky's
    /// `cover`, on average over the sky: their cover times how much light
    /// one stops. Thin cirrus stops little; a deck nearly all.
    static float Shade(const Look& look, float cover);
    static float Shade(CloudStyle style, float cover) { return Shade(StyleLook(style), cover); }
    /// The look of `style` as the Mobile and Medium shader takes it in
    /// uParams: how much finer the map is read, how wispy, how closed a deck.
    static Deki::Vector3 LookOf(const Look& look);
    static Deki::Vector3 LookOf(CloudStyle style) { return LookOf(StyleLook(style)); }

    /// Texels a side of the shade the clouds cast (ShadeMap).
    static constexpr int kShadeSide = 128;
    static constexpr int kShadeShift = 7;
    /// The shade clouds of `style` cast with the Sky's `cover`, laid flat:
    /// kShadeSide rows of kShadeSide bytes, each how much of the sun's beam
    /// gets through, 255 all of it. The map's shape, a block of texels
    /// to a byte, so it is soft. The map must be made.
    /// `phase` is how far the clouds have changed (ChangeAt).
    void ShadeMap(const Look& look, float cover, float phase, uint8_t* out) const;
    void ShadeMap(CloudStyle style, float cover, float phase, uint8_t* out) const
    {
        ShadeMap(StyleLook(style), cover, phase, out);
    }
    /// ShadeMap's rows `first` to `first + count - 1` only, into `out`'s.
    void ShadeRows(const Look& look, float cover, float phase, int first, int count, uint8_t* out) const;
    void ShadeRows(CloudStyle style, float cover, float phase, int first, int count, uint8_t* out) const
    {
        ShadeRows(StyleLook(style), cover, phase, first, count, out);
    }
    /// How the clouds grow (up to 1) and shrink (down to -1) at map place
    /// (`u`, `v`), in repeats, `phase` radians on: slow waves that repeat
    /// with the map. The shaders' ChangeAt.
    static float ChangeAt(float u, float v, float phase);
    /// Repeats of the map the wind moves a second, a metre a second.
    static float WindToMap();
    /// Repeats of the shade map a metre of ground, for a cloud's shadow
    /// about `shadowSize` metres wide.
    static float ShadePerMetre(const Look& look, float shadowSize);
    static float ShadePerMetre(CloudStyle style, float shadowSize)
    {
        return ShadePerMetre(StyleLook(style), shadowSize);
    }
    /// Repeats of the map a metre across the sky overhead, clouds
    /// kHeightMetres up: how far the shade moves as the sun does.
    static float SkyPerMetre(const Look& look);
    /// How bright lightning is at `seconds`, 0 to 1, with flashes `often`
    /// (0 never, 1 about every two seconds): a bright flicker or two, then
    /// dark. The same for anything that asks at that moment.
    static float Lightning(double seconds, float often);

private:
    /// The map for `seed` as it was kept the last time it was made, if it
    /// was: false when not (or in the editor), and Make makes it.
    bool LoadKept(uint32_t seed);
    /// Keeps the map just made for `seed` in the game's own files.
    void Keep(uint32_t seed) const;

    Deki::Buffer<uint8_t> m_Pixels;
    uint32_t m_Seed = 0;
};

/// Gradient noise on a lattice `period` cells a side that wraps, so it
/// tiles: at (x, y) in cells, about -1 to 1. Exposed for its test.
DEKI_SKY_API float TilingNoise(float x, float y, int period, uint32_t seed);

/// Value noise on a lattice `across` by `down` cells that wraps, so it
/// tiles: about 0 to 1. Long cells make streaks. Exposed for its test.
DEKI_SKY_API float TilingStreaks(float x, float y, int across, int down, uint32_t seed);

/// Domes on a lattice `period` cells a side that wraps: one in each cell
/// with a `share` of the cells, from `smallest` to `largest` cells in radius,
/// most of them small. How high the highest is over (x, y): 1 on top of one
/// as large as they come, less on a smaller one and down its sides, 0 off
/// them all. Exposed for its test.
DEKI_SKY_API float TilingDomes(float x, float y, int period, uint32_t seed, float smallest, float largest, float share);

/// Billows on a lattice `period` cells a side that wraps: one point in each
/// cell, 1 on a point, falling to 0 a cell away from the nearest (inverted
/// Worley noise). Exposed for its test.
DEKI_SKY_API float TilingBillows(float x, float y, int period, uint32_t seed);

}  // namespace DekiSky
