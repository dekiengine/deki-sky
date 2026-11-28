#pragma once

// A layer of clouds, as a tiling image the sky's shaders read: the clouds'
// colour, lit by the sun or the moon (rgb), and how much of the sky they
// cover (a). Their shape is made once; their light is worked out again, a
// few rows a frame, when the light or the cover changes, so a pixel only
// reads the image and lays it over the sky.
//
// The light is worked out as clouds are lit: each texel is shaded by the
// cloud between it and the light, so the sides turned from the sun are
// darker, and a low sun colours them orange and pink from below.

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

    /// What lights the clouds.
    struct Light
    {
        Deki::Vector3 toward = Deki::Vector3(0.0f, 1.0f, 0.0f);   // towards the sun or the moon, in the world
        Deki::Vector3 direct = Deki::Vector3(1.0f, 1.0f, 1.0f);   // its light, as a Light shows it (Daylight)
        Deki::Vector3 ambient = Deki::Vector3(0.5f, 0.5f, 0.5f);  // the sky's light, the same way
        float cover = 0.4f;                                       // 0 a clear sky, 1 overcast
    };

    /// Makes the shape and room for the image. False when there is not
    /// enough memory.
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
    /// How thick the cloud is at a texel, 0 to 255: the shape before the cover.
    uint8_t ShapeAt(int x, int y) const
    {
        return m_Shape[static_cast<size_t>((y & (kSide - 1)) * kSide + (x & (kSide - 1)))];
    }
    /// How much a texel of the image in front covers, 0 to 1.
    float CoverAt(int x, int y) const;

    /// Whether two lights give the same image to the eye.
    static bool Alike(const Light& a, const Light& b);

private:
    void BuildRow(int row);
    /// How much of the sky the shape `thickness` (0 to 255) covers: 0 below
    /// m_From, 1 a little above it.
    float Covers(int thickness) const;
    /// Sets m_From so that `cover` of the layer is cloud: the shape's
    /// thickness that this share of its texels reach.
    void CoverFor(float cover);

    Deki::Buffer<uint8_t> m_Shape;
    // How many texels of the shape reach each thickness or more.
    uint32_t m_Reaching[256] = {};
    float m_From = 256.0f;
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

}  // namespace DekiSky
