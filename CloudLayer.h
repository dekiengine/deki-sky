#pragma once

// A layer of clouds, as a tiling image the sky's shaders read: the clouds'
// colour, lit by the sun or the moon (rgb), and how much of the sky they
// cover (a). Their shape is made once; their light is worked out again, a
// few rows a frame, when the light or the cover changes, so a pixel only
// reads the image and lays it over the sky.
//
// The shape is heaped: soft noise for where the clouds are, round billows
// for their edges. Each texel is a column of cloud, thicker where the shape
// is higher. The light is worked out as clouds are lit: the sun's beam is
// followed up through the columns on its way, so thick clouds are a little
// greyer underneath and their sides turned to the sun are bright, a low sun
// leaves their bases to the sky's light, and a sun just under the horizon
// lights the bases from below, orange and pink. The colours
// are in the sky's own light, drawn as the sky is (Daylight.h), so clouds
// always sit right against it, by day and by night.
//
// A second, smaller image of billows is read at a finer scale to wear the
// edges away into puffs; it drifts a little slower than the clouds, so the
// edges change as they go. The insides stay smooth, as real clouds look.

#include "Daylight.h"
#include "DekiSkyAPI.h"

#include <deki/Vector.h>
#include <deki/providers/Buffer.h>

#include <cstdint>

namespace DekiSky
{

class DEKI_SKY_API CloudLayer
{
public:
    /// Texels a side of the image, which repeats. One repeat is kTileMetres
    /// of sky, so a texel is about 40 metres.
    static constexpr int kSide = 256;
    static constexpr int kShift = 8;
    static constexpr float kTileMetres = 10000.0f;
    /// How high the layer is, in metres above the eye.
    static constexpr float kHeightMetres = 1500.0f;
    /// Texels a side of the billows' image.
    static constexpr int kDetailSide = 128;
    static constexpr int kDetailShift = 7;

    /// What lights the clouds, in the sky's light: 1 the sun's outside the
    /// air.
    struct Light
    {
        Deki::Vector3 toward = Deki::Vector3(0.0f, 1.0f, 0.0f);  // towards the sun or the moon, in the world
        Deki::Vector3 beam = Deki::Vector3(0.9f, 0.85f, 0.8f);   // its beam reaching the layer
        Deki::Vector3 sky = Deki::Vector3(0.1f, 0.14f, 0.24f);   // the sky's light falling on the layer
        float exposure = kSkyExposure;                           // as the sky is drawn (Daylight)
        float cover = 0.4f;                                      // 0 a clear sky, 1 overcast
    };

    /// Makes the shape, the billows and room for the image. False when there
    /// is not enough memory.
    bool Make();
    bool Made() const { return !m_Shape.Empty(); }

    /// Starts working out the image for `light` into the copy behind, unless
    /// it is already in front or being worked out.
    void Aim(const Light& light);
    /// Works out up to `rows` rows of the copy behind, all of them for 0.
    /// True when a new image came to the front.
    bool Work(int rows);
    bool Busy() const { return m_NextRow >= 0; }
    bool HasFront() const { return m_HasFront; }

    /// The image in front: kSide rows of kSide RGBA texels.
    const uint8_t* Pixels() const { return m_Pixels[m_FrontIndex].Data(); }
    /// The billows: kDetailSide rows of kDetailSide RGBA texels, grey.
    const uint8_t* DetailPixels() const { return m_Detail.Data(); }
    /// How thick the cloud is at a texel, 0 to 255: the shape before the cover.
    uint8_t ShapeAt(int x, int y) const
    {
        return m_Shape[static_cast<size_t>((y & (kSide - 1)) * kSide + (x & (kSide - 1)))];
    }
    /// How much a texel of the image in front covers, 0 to 1, before its
    /// edge is worn away by the billows.
    float CoverAt(int x, int y) const;

    /// Whether two lights give the same image to the eye.
    static bool Alike(const Light& a, const Light& b);

private:
    void BuildRow(int row);
    void BuildShades();
    /// How much of the sky the shape `thickness` (0 to 255) covers: 0 below
    /// m_From, 1 a little above it.
    float Covers(int thickness) const;
    /// How deep the column of cloud at shape `thickness` is, in texels.
    float DepthOf(int thickness) const;
    /// Sets m_From so that `cover` of the layer is cloud: the shape's
    /// thickness that this share of its texels reach.
    void CoverFor(float cover);

    Deki::Buffer<uint8_t> m_Shape;
    Deki::Buffer<uint8_t> m_Detail;
    // How many texels of the shape reach each thickness or more.
    uint32_t m_Reaching[256] = {};
    float m_From = 256.0f;
    // The colours of cloud lit by a share of the beam (across) and of the
    // sky (down), as the sky is drawn, for the light being worked out.
    static constexpr int kShadeColumns = 33;
    static constexpr int kShadeRows = 9;
    Deki::Vector3 m_Shades[kShadeColumns * kShadeRows];
    Deki::Buffer<uint8_t> m_Pixels[2];
    int m_FrontIndex = 0;
    bool m_HasFront = false;
    Light m_Front;
    Light m_Back;
    int m_NextRow = -1;
};

/// Gradient noise on a lattice `period` cells a side that wraps, so it
/// tiles: at (x, y) in cells, about -1 to 1. Exposed for its test.
DEKI_SKY_API float TilingNoise(float x, float y, int period, uint32_t seed);

/// Billows on a lattice `period` cells a side that wraps: one point in each
/// cell, 1 on a point, falling to 0 a cell away from the nearest. Exposed
/// for its test.
DEKI_SKY_API float TilingBillows(float x, float y, int period, uint32_t seed);

}  // namespace DekiSky
