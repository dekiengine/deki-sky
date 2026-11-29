#pragma once

// The sky's colours on a grid (SkyGrid.h), as they show on the screen: what
// the dome's corners are coloured with, what a Medium sky reads a pixel at a
// time, and what the stars, the disks and the clouds are laid over.
//
// The grid turns with the key light (the sun, or the moon at night), which
// is towards +X in the table's own frame; the other light can be anywhere,
// so the table covers the whole way round, across -1 to 1.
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
    /// What a table shows: towards the sun and the moon in the table's frame
    /// (the key light towards +X), how much light the moon gives (kMoonShare
    /// for a full moon), and how bright the sky is drawn.
    struct Moment
    {
        Deki::Vector3 sun = Deki::Vector3(0.0f, 1.0f, 0.0f);
        Deki::Vector3 moon = Deki::Vector3(0.0f, -1.0f, 0.0f);
        float moonShare = kMoonShare;
        float exposure = kSkyExposure;
    };

    /// Makes room for `width` columns (across -1 to 1) by `height` rows (up 0
    /// to 1), each entry RGBA. False when there is not enough memory.
    bool Resize(int width, int height);
    int Width() const { return m_Width; }
    int Height() const { return m_Height; }

    /// Starts working out `moment` into the copy behind, unless it is already
    /// in front, or another is being worked out: that one is finished and
    /// shown first, so a light that moves every frame still gets a sky, a
    /// step behind. Called every frame, it starts the newest once that is.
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
    /// The sky in front at (across, up), between entries, 0 to 1 a channel.
    Deki::Vector3 Sample(float across, float up) const;

    /// Whether `a` and `b` look the same: the lights within 0.05 degrees,
    /// the moon's light and the brightness within half a percent.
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
