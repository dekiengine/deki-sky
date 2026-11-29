#include "SkyTable.h"
#include "SkyGrid.h"

#include <algorithm>
#include <cmath>

namespace DekiSky
{

bool SkyTable::Resize(int width, int height)
{
    if (width == m_Width && height == m_Height && !m_Pixels[0].Empty())
    {
        return true;
    }
    m_Width = 0;
    m_Height = 0;
    m_HasFront = false;
    m_NextRow = -1;
    const size_t bytes = static_cast<size_t>(std::max(width, 2)) * static_cast<size_t>(std::max(height, 2)) * 4;
    for (Deki::Buffer<uint8_t>& pixels : m_Pixels)
    {
        if (!pixels.Allocate(bytes, Deki::Memory::External))
        {
            return false;
        }
    }
    m_Width = std::max(width, 2);
    m_Height = std::max(height, 2);
    return true;
}

bool SkyTable::Alike(const Moment& a, const Moment& b)
{
    // 0.05 degrees between two directions: their dot this close to 1.
    constexpr float kSameWay = 1.0f - 3.8e-7f;
    return a.sun.Dot(b.sun) > kSameWay && a.moon.Dot(b.moon) > kSameWay &&
           std::fabs(a.moonShare - b.moonShare) <= 0.005f * b.moonShare &&
           std::fabs(a.exposure - b.exposure) <= 0.005f * b.exposure;
}

void SkyTable::Aim(const Moment& moment)
{
    if (m_Width == 0)
    {
        return;
    }
    // One being worked out is finished first, whatever is asked for
    // meanwhile: with the light moving every frame, as a day run fast does,
    // starting over each time would never show a sky at all. The next call
    // after it is shown starts the one wanted then.
    if (Busy() || (m_HasFront && Alike(moment, m_Front)))
    {
        return;
    }
    m_Back = moment;
    m_NextRow = 0;
}

bool SkyTable::Work(const Atmosphere& air, int steps, int rows)
{
    if (!Busy())
    {
        return false;
    }
    const int last = rows <= 0 ? m_Height : std::min(m_NextRow + rows, m_Height);
    for (; m_NextRow < last; ++m_NextRow)
    {
        BuildRow(air, m_NextRow, steps);
    }
    if (m_NextRow < m_Height)
    {
        return false;
    }
    m_NextRow = -1;
    m_FrontIndex = 1 - m_FrontIndex;
    m_Front = m_Back;
    m_HasFront = true;
    return true;
}

void SkyTable::BuildRow(const Atmosphere& air, int row, int steps)
{
    // The table's own frame: the key light towards +X.
    const Deki::Vector3 towardKey(1.0f, 0.0f, 0.0f);
    const Deki::Vector3 side(0.0f, 0.0f, 1.0f);
    uint8_t* out = m_Pixels[1 - m_FrontIndex].Data() + static_cast<size_t>(row) * m_Width * 4;
    const float up = static_cast<float>(row) / static_cast<float>(m_Height - 1);
    for (int column = 0; column < m_Width; ++column)
    {
        const float across = static_cast<float>(column) / static_cast<float>(m_Width - 1) * 2.0f - 1.0f;
        const Deki::Vector3 view = GridDirection(across, up, towardKey, side);
        const Deki::Vector3 shown =
            ToDisplay(SkyRadiance(air, view, m_Back.sun, m_Back.moon, m_Back.moonShare, steps), m_Back.exposure);
        out[column * 4 + 0] = static_cast<uint8_t>(std::lround(std::min(shown.x, 1.0f) * 255.0f));
        out[column * 4 + 1] = static_cast<uint8_t>(std::lround(std::min(shown.y, 1.0f) * 255.0f));
        out[column * 4 + 2] = static_cast<uint8_t>(std::lround(std::min(shown.z, 1.0f) * 255.0f));
        out[column * 4 + 3] = 255;
    }
}

uint32_t SkyTable::At(int column, int row) const
{
    const uint8_t* p = Pixels() + (static_cast<size_t>(row) * m_Width + column) * 4;
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}

Deki::Vector3 SkyTable::Sample(float across, float up) const
{
    if (!m_HasFront)
    {
        return Deki::Vector3(0.0f, 0.0f, 0.0f);
    }
    const float x = std::min(std::max(across * 0.5f + 0.5f, 0.0f), 1.0f) * static_cast<float>(m_Width - 1);
    const float y = std::min(std::max(up, 0.0f), 1.0f) * static_cast<float>(m_Height - 1);
    const int x0 = std::min(static_cast<int>(x), m_Width - 2);
    const int y0 = std::min(static_cast<int>(y), m_Height - 2);
    const float fx = x - static_cast<float>(x0);
    const float fy = y - static_cast<float>(y0);
    const auto entry = [&](int column, int row)
    {
        const uint8_t* p = Pixels() + (static_cast<size_t>(row) * m_Width + column) * 4;
        return Deki::Vector3(p[0], p[1], p[2]) * (1.0f / 255.0f);
    };
    const Deki::Vector3 low = entry(x0, y0) * (1.0f - fx) + entry(x0 + 1, y0) * fx;
    const Deki::Vector3 high = entry(x0, y0 + 1) * (1.0f - fx) + entry(x0 + 1, y0 + 1) * fx;
    return low * (1.0f - fy) + high * fy;
}

}  // namespace DekiSky
