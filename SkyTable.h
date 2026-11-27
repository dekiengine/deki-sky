#pragma once

// The sky's colours on a grid (SkyGrid.h), as they show on the screen: what
// the dome's corners are coloured with, what a Medium sky reads a pixel at a
// time, and what the stars and the sun's disk are laid over.
//
// Working it out takes a line of sight through the air for every entry, too
// much for one frame on a small CPU, so it is worked out a few rows at a time
// into a copy behind the one shown, which comes to the front when it is
// done.

#include "Atmosphere.h"
#include "Daylight.h"
#include "DekiSkyAPI.h"

#include <deki/Vector.h>
#include <deki/providers/Buffer.h>

#include <cstdint>

namespace DekiSky
{

class DEKI_SKY_API SkyTable
{
public:
    /// What a table shows: how high the sun is (its cosine to up; the moon is
    /// opposite it) and how bright the sky is drawn.
    struct Moment
    {
        float sunCos = 1.0f;
        float exposure = kSkyExposure;
    };

    /// Makes room for `width` columns (across 0 to 1) by `height` rows (up 0
    /// to 1), each entry RGBA. False when there is not enough memory.
    bool Resize(int width, int height);
    int Width() const { return m_Width; }
    int Height() const { return m_Height; }

    /// Starts working out `moment` into the copy behind, unless it is already
    /// in front or being worked out.
    void Aim(const Moment& moment);
    /// Works out up to `rows` rows of the copy behind, all of them for 0.
    /// True when a new sky came to the front.
    bool Work(const Atmosphere& air, int steps, int rows);
    /// Whether a copy is being worked out.
    bool Busy() const { return m_NextRow >= 0; }
    /// Whether a sky has come to the front yet.
    bool HasFront() const { return m_HasFront; }
    const Moment& Front() const { return m_Front; }

    /// The sky in front: rows of RGBA, row 0 straight down.
    const uint8_t* Pixels() const { return m_Pixels[m_FrontIndex].Data(); }
    /// An entry of the sky in front, as 0xAABBGGRR.
    uint32_t At(int column, int row) const;
    /// The sky in front at (|across|, up), between entries, 0 to 1 a channel.
    Deki::Vector3 Sample(float across, float up) const;

    /// Whether `a` and `b` look the same: the sun within 0.05 degrees, the
    /// brightness within half a percent.
    static bool Alike(const Moment& a, const Moment& b);

private:
    void BuildRow(const Atmosphere& air, int row, int steps);

    Deki::Buffer<uint8_t> m_Pixels[2];
    int m_Width = 0;
    int m_Height = 0;
    int m_FrontIndex = 0;
    bool m_HasFront = false;
    Moment m_Front;
    Moment m_Back;
    int m_NextRow = -1;  // the next row of the copy behind, -1 when none is worked out
};

}  // namespace DekiSky
