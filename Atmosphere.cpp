#include "Atmosphere.h"
#include "SunPath.h"  // kPi

#include <algorithm>
#include <cmath>

namespace DekiSky
{
namespace
{
// How much air, haze and ozone scatter and absorb, per kilometre, at their
// thickest (Hillaire 2020, after Bruneton 2017).
const Deki::Vector3 kRayleighScattering(5.802e-3f, 13.558e-3f, 33.1e-3f);
constexpr float kMieScattering = 3.996e-3f;
constexpr float kMieExtinction = 4.440e-3f;
const Deki::Vector3 kOzoneAbsorption(0.650e-3f, 1.881e-3f, 0.085e-3f);
constexpr float kRayleighHeight = 8.0f;  // the air thins by e every 8 km
constexpr float kMieHeight = 1.2f;

/// What the air holds at a height: its scattering per kind and all it takes
/// out, per kilometre.
struct Medium
{
    Deki::Vector3 rayleigh;
    float mie = 0.0f;
    Deki::Vector3 extinction;
};

Medium MediumAt(float height)
{
    const float rayleigh = std::exp(-std::max(height, 0.0f) / kRayleighHeight);
    const float mie = std::exp(-std::max(height, 0.0f) / kMieHeight);
    // Ozone lies in a layer round 25 km, thinning to nothing at 10 and 40.
    const float ozone = std::max(0.0f, 1.0f - std::fabs(height - 25.0f) / 15.0f);
    Medium medium;
    medium.rayleigh = kRayleighScattering * rayleigh;
    medium.mie = kMieScattering * mie;
    medium.extinction = medium.rayleigh +
                        Deki::Vector3(kMieExtinction * mie, kMieExtinction * mie, kMieExtinction * mie) +
                        kOzoneAbsorption * ozone;
    return medium;
}

Deki::Vector3 Exp(const Deki::Vector3& v)
{
    return Deki::Vector3(std::exp(v.x), std::exp(v.y), std::exp(v.z));
}

/// How far a line from radius `r`, at cosine `cosZenith` to up there, goes
/// before it meets the sphere of radius `radius` from inside; negative when
/// it never does.
float DistanceToSphere(float r, float cosZenith, float radius)
{
    const float discriminant = r * r * (cosZenith * cosZenith - 1.0f) + radius * radius;
    if (discriminant < 0.0f)
    {
        return -1.0f;
    }
    return -r * cosZenith + std::sqrt(discriminant);
}

/// Whether a line from radius `r` at cosine `cosZenith` to up meets the
/// ground, and how far away.
bool MeetsGround(float r, float cosZenith, float& distance)
{
    if (cosZenith >= 0.0f)
    {
        return false;
    }
    const float discriminant =
        r * r * (cosZenith * cosZenith - 1.0f) + Atmosphere::kGroundRadius * Atmosphere::kGroundRadius;
    if (discriminant < 0.0f)
    {
        return false;
    }
    distance = -r * cosZenith - std::sqrt(discriminant);
    return distance >= 0.0f;
}

/// Bilinear read of a table of rgb entries, `width` x `height`, with an
/// entry at each end: (0, 0) is the first, (1, 1) the last.
Deki::Vector3 ReadTable(const float* table, int width, int height, float u, float v)
{
    const float x = std::min(std::max(u, 0.0f), 1.0f) * static_cast<float>(width - 1);
    const float y = std::min(std::max(v, 0.0f), 1.0f) * static_cast<float>(height - 1);
    const int x0 = std::min(static_cast<int>(x), width - 2);
    const int y0 = std::min(static_cast<int>(y), height - 2);
    const float fx = x - static_cast<float>(x0);
    const float fy = y - static_cast<float>(y0);
    const auto at = [&](int column, int row)
    {
        const float* entry = table + (row * width + column) * 3;
        return Deki::Vector3(entry[0], entry[1], entry[2]);
    };
    const Deki::Vector3 top = at(x0, y0) * (1.0f - fx) + at(x0 + 1, y0) * fx;
    const Deki::Vector3 bottom = at(x0, y0 + 1) * (1.0f - fx) + at(x0 + 1, y0 + 1) * fx;
    return top * (1.0f - fy) + bottom * fy;
}

/// The point `distance` along `direction` from height `r` straight up from
/// the planet's middle, as its radius and the cosine of `towards` with up
/// there.
void Along(float r, const Deki::Vector3& direction, float distance, const Deki::Vector3& towards, float& outR,
           float& outCos)
{
    const Deki::Vector3 at(direction.x * distance, r + direction.y * distance, direction.z * distance);
    outR = at.Length();
    outCos = outR > 0.0f ? at.Dot(towards) / outR : 1.0f;
}

/// The light a medium scatters over a step of `step` km, from a source of
/// `source` a kilometre, integrated exactly for a medium that stays the same
/// along it (Hillaire 2015); `through` is what the step lets through.
Deki::Vector3 OverStep(const Deki::Vector3& source, const Deki::Vector3& extinction, const Deki::Vector3& through,
                       float step)
{
    const auto one = [&](float s, float e, float t) { return e > 0.0f ? s * (1.0f - t) / e : s * step; };
    return Deki::Vector3(one(source.x, extinction.x, through.x), one(source.y, extinction.y, through.y),
                         one(source.z, extinction.z, through.z));
}

void Store(float* entry, const Deki::Vector3& value)
{
    entry[0] = value.x;
    entry[1] = value.y;
    entry[2] = value.z;
}

}  // namespace

float Atmosphere::RayleighPhase(float cosAngle)
{
    return 3.0f / (16.0f * kPi) * (1.0f + cosAngle * cosAngle);
}

float Atmosphere::MiePhase(float cosAngle)
{
    const float g2 = kMieG * kMieG;
    const float k = 3.0f / (8.0f * kPi) * (1.0f - g2) / (2.0f + g2);
    const float denominator = 1.0f + g2 - 2.0f * kMieG * cosAngle;
    return k * (1.0f + cosAngle * cosAngle) / (denominator * std::sqrt(denominator));
}

void Atmosphere::TransmittanceUv(float height, float cosZenith, float& u, float& v)
{
    const float r = kGroundRadius + std::max(height, 0.0f);
    const float top = std::sqrt(kTopRadius * kTopRadius - kGroundRadius * kGroundRadius);
    const float rho = std::sqrt(std::max(r * r - kGroundRadius * kGroundRadius, 0.0f));
    const float d = std::max(DistanceToSphere(r, cosZenith, kTopRadius), 0.0f);
    const float dMin = kTopRadius - r;
    const float dMax = rho + top;
    u = dMax > dMin ? (d - dMin) / (dMax - dMin) : 0.0f;
    v = rho / top;
}

void Atmosphere::TransmittanceAt(float u, float v, float& height, float& cosZenith)
{
    const float top = std::sqrt(kTopRadius * kTopRadius - kGroundRadius * kGroundRadius);
    const float rho = top * v;
    const float r = std::sqrt(rho * rho + kGroundRadius * kGroundRadius);
    const float dMin = kTopRadius - r;
    const float dMax = rho + top;
    const float d = dMin + u * (dMax - dMin);
    cosZenith = d <= 0.0f ? 1.0f : (top * top - rho * rho - d * d) / (2.0f * r * d);
    cosZenith = std::min(std::max(cosZenith, -1.0f), 1.0f);
    height = r - kGroundRadius;
}

namespace
{
void BuildTransmittance(AtmosphereTables& out)
{
    constexpr int kSteps = 40;
    constexpr int kWidth = AtmosphereTables::kTransmittanceWidth;
    constexpr int kHeight = AtmosphereTables::kTransmittanceHeight;
    for (int row = 0; row < kHeight; ++row)
    {
        for (int column = 0; column < kWidth; ++column)
        {
            float height = 0.0f;
            float cosZenith = 1.0f;
            Atmosphere::TransmittanceAt(static_cast<float>(column) / static_cast<float>(kWidth - 1),
                                        static_cast<float>(row) / static_cast<float>(kHeight - 1), height, cosZenith);
            const float r = Atmosphere::kGroundRadius + height;
            const float length = std::max(DistanceToSphere(r, cosZenith, Atmosphere::kTopRadius), 0.0f);
            const float step = length / static_cast<float>(kSteps);
            Deki::Vector3 depth;
            for (int i = 0; i < kSteps; ++i)
            {
                float at = 0.0f;
                float unused = 0.0f;
                Along(r, Deki::Vector3(std::sqrt(std::max(1.0f - cosZenith * cosZenith, 0.0f)), cosZenith, 0.0f),
                      (static_cast<float>(i) + 0.5f) * step, Deki::Vector3(0.0f, 1.0f, 0.0f), at, unused);
                depth += MediumAt(at - Atmosphere::kGroundRadius).extinction * step;
            }
            Store(out.transmittance[row][column], Exp(depth * -1.0f));
        }
    }
}
}  // namespace

Deki::Vector3 Atmosphere::Transmittance(float height, float cosZenith) const
{
    float distance = 0.0f;
    if (MeetsGround(kGroundRadius + std::max(height, 0.0f), cosZenith, distance))
    {
        return Deki::Vector3(0.0f, 0.0f, 0.0f);
    }
    float u = 0.0f;
    float v = 0.0f;
    TransmittanceUv(height, cosZenith, u, v);
    return ReadTable(&m_Tables->transmittance[0][0][0], AtmosphereTables::kTransmittanceWidth,
                     AtmosphereTables::kTransmittanceHeight, u, v);
}

Deki::Vector3 Atmosphere::MultipleScattering(float height, float cosSunZenith) const
{
    return ReadTable(&m_Tables->multiple[0][0][0], AtmosphereTables::kMultipleWidth, AtmosphereTables::kMultipleHeight,
                     cosSunZenith * 0.5f + 0.5f, std::max(height, 0.0f) / (kTopRadius - kGroundRadius));
}

Deki::Vector3 Atmosphere::Radiance(const Deki::Vector3& view, const Deki::Vector3& light, int steps) const
{
    const float r = kGroundRadius + kViewHeight;
    float groundAt = 0.0f;
    const bool ground = MeetsGround(r, view.y, groundAt);
    const float length = ground ? groundAt : std::max(DistanceToSphere(r, view.y, kTopRadius), 0.0f);
    const float cosAngle = view.Dot(light);
    const float rayleighPhase = RayleighPhase(cosAngle);
    const float miePhase = MiePhase(cosAngle);
    const int count = std::max(steps, 1);

    Deki::Vector3 through(1.0f, 1.0f, 1.0f);
    Deki::Vector3 radiance;
    float before = 0.0f;
    for (int i = 0; i < count; ++i)
    {
        // Closer together near the eye, where the air is thickest.
        const float a = static_cast<float>(i + 1) / static_cast<float>(count);
        const float after = length * a * a;
        const float step = after - before;
        const float sampleAt = before + step * 0.3f;
        before = after;

        float at = 0.0f;
        float cosAt = 0.0f;
        Along(r, view, sampleAt, light, at, cosAt);
        const float height = at - kGroundRadius;
        const Medium medium = MediumAt(height);
        const Deki::Vector3 haze(medium.mie, medium.mie, medium.mie);
        const Deki::Vector3 source =
            (medium.rayleigh * rayleighPhase + haze * miePhase) * Transmittance(height, cosAt) +
            (medium.rayleigh + haze) * MultipleScattering(height, cosAt);
        const Deki::Vector3 stepThrough = Exp(medium.extinction * -step);
        radiance += through * OverStep(source, medium.extinction, stepThrough, step);
        through = through * stepThrough;
    }
    if (ground)
    {
        // The ground the line of sight ends on, lit by the sun through the air.
        float at = 0.0f;
        float cosAt = 0.0f;
        Along(r, view, groundAt, light, at, cosAt);
        radiance += through * Transmittance(0.0f, cosAt) * (std::max(cosAt, 0.0f) * kGroundAlbedo / kPi);
    }
    return radiance;
}

Deki::Vector3 Atmosphere::SkyIrradiance(float cosSunZenith) const
{
    constexpr int kSize = AtmosphereTables::kIrradianceSize;
    constexpr float kLowest = AtmosphereTables::kIrradianceLowest;
    const auto entry = [&](int i)
    {
        const float* e = m_Tables->irradiance[i];
        return Deki::Vector3(e[0], e[1], e[2]);
    };
    const float place = (cosSunZenith - kLowest) / (1.0f - kLowest) * static_cast<float>(kSize - 1);
    if (place <= 0.0f)
    {
        return entry(0) * std::max(place + 1.0f, 0.0f);
    }
    const int i = std::min(static_cast<int>(place), kSize - 2);
    const float f = std::min(place - static_cast<float>(i), 1.0f);
    return entry(i) * (1.0f - f) + entry(i + 1) * f;
}

namespace
{

void BuildMultiple(const Atmosphere& air, AtmosphereTables& out)
{
    // Hillaire's method: from each place, light comes in from every direction
    // after one scattering; it is scattered again with an even phase, and the
    // share that goes on to scatter again (f) makes a geometric series, so
    // L2 / (1 - f) is all the orders after the first.
    constexpr int kDirections = 32;
    constexpr int kSteps = 16;
    constexpr int kWidth = AtmosphereTables::kMultipleWidth;
    constexpr int kHeight = AtmosphereTables::kMultipleHeight;
    constexpr float kEvenPhase = 1.0f / (4.0f * kPi);
    constexpr float kGround = Atmosphere::kGroundRadius;
    Deki::Vector3 directions[kDirections];
    for (int i = 0; i < kDirections; ++i)
    {
        // Evenly over the sphere, on a Fibonacci spiral.
        const float y = 1.0f - (static_cast<float>(i) + 0.5f) * 2.0f / static_cast<float>(kDirections);
        const float around = static_cast<float>(i) * 2.39996323f;
        const float level = std::sqrt(std::max(1.0f - y * y, 0.0f));
        directions[i] = Deki::Vector3(level * std::cos(around), y, level * std::sin(around));
    }
    for (int row = 0; row < kHeight; ++row)
    {
        const float height =
            static_cast<float>(row) / static_cast<float>(kHeight - 1) * (Atmosphere::kTopRadius - kGround);
        const float r = kGround + std::max(height, 0.01f);
        for (int column = 0; column < kWidth; ++column)
        {
            const float cosSun = static_cast<float>(column) / static_cast<float>(kWidth - 1) * 2.0f - 1.0f;
            const Deki::Vector3 sun(std::sqrt(std::max(1.0f - cosSun * cosSun, 0.0f)), cosSun, 0.0f);
            Deki::Vector3 secondOrder;
            Deki::Vector3 passedOn;
            for (const Deki::Vector3& direction : directions)
            {
                float groundAt = 0.0f;
                const bool ground = MeetsGround(r, direction.y, groundAt);
                const float length =
                    ground ? groundAt : std::max(DistanceToSphere(r, direction.y, Atmosphere::kTopRadius), 0.0f);
                const float step = length / static_cast<float>(kSteps);
                Deki::Vector3 through(1.0f, 1.0f, 1.0f);
                Deki::Vector3 light;
                Deki::Vector3 share;
                for (int i = 0; i < kSteps; ++i)
                {
                    float at = 0.0f;
                    float cosAt = 0.0f;
                    Along(r, direction, (static_cast<float>(i) + 0.5f) * step, sun, at, cosAt);
                    const Medium medium = MediumAt(at - kGround);
                    const Deki::Vector3 scattering =
                        medium.rayleigh + Deki::Vector3(medium.mie, medium.mie, medium.mie);
                    const Deki::Vector3 stepThrough = Exp(medium.extinction * -step);
                    light += through * OverStep(scattering * air.Transmittance(at - kGround, cosAt) * kEvenPhase,
                                                medium.extinction, stepThrough, step);
                    share += through * OverStep(scattering, medium.extinction, stepThrough, step);
                    through = through * stepThrough;
                }
                if (ground)
                {
                    float at = 0.0f;
                    float cosAt = 0.0f;
                    Along(r, direction, groundAt, sun, at, cosAt);
                    light += through * air.Transmittance(0.0f, cosAt) *
                             (std::max(cosAt, 0.0f) * Atmosphere::kGroundAlbedo / kPi);
                }
                secondOrder += light / static_cast<float>(kDirections);
                passedOn += share / static_cast<float>(kDirections);
            }
            Store(out.multiple[row][column],
                  Deki::Vector3(secondOrder.x / (1.0f - passedOn.x), secondOrder.y / (1.0f - passedOn.y),
                                secondOrder.z / (1.0f - passedOn.z)));
        }
    }
}

void BuildIrradiance(const Atmosphere& air, AtmosphereTables& out)
{
    // The sky over level ground, weighted by how squarely each part of it
    // shines down: rings even in the cosine, and only one side of the sun's
    // plane, as the other mirrors it.
    constexpr int kRings = 8;
    constexpr int kAround = 8;
    constexpr int kSteps = 16;
    constexpr int kSize = AtmosphereTables::kIrradianceSize;
    constexpr float kLowest = AtmosphereTables::kIrradianceLowest;
    for (int i = 0; i < kSize; ++i)
    {
        const float cosSun = kLowest + (1.0f - kLowest) * static_cast<float>(i) / static_cast<float>(kSize - 1);
        const Deki::Vector3 sun(std::sqrt(std::max(1.0f - cosSun * cosSun, 0.0f)), cosSun, 0.0f);
        Deki::Vector3 sum;
        for (int ring = 0; ring < kRings; ++ring)
        {
            const float up = (static_cast<float>(ring) + 0.5f) / static_cast<float>(kRings);
            const float level = std::sqrt(std::max(1.0f - up * up, 0.0f));
            for (int around = 0; around < kAround; ++around)
            {
                const float angle = (static_cast<float>(around) + 0.5f) / static_cast<float>(kAround) * kPi;
                const Deki::Vector3 view(level * std::cos(angle), up, level * std::sin(angle));
                sum += air.Radiance(view, sun, kSteps) * up;
            }
        }
        // Each sample stands for (1 / kRings) of the cosine and pi / kAround
        // of the turn, twice over for the mirrored side.
        Store(out.irradiance[i], sum * (2.0f * kPi / static_cast<float>(kRings * kAround)));
    }
}

// The Earth's tables, worked out by BuildAtmosphereTables.
#include "AtmosphereTables.inl"

}  // namespace

void BuildAtmosphereTables(AtmosphereTables& out)
{
    // Each table reads the ones before it, through an Atmosphere over `out`.
    const Atmosphere air(out);
    BuildTransmittance(out);
    BuildMultiple(air, out);
    BuildIrradiance(air, out);
}

const Atmosphere& EarthAtmosphere()
{
    static const Atmosphere s_Earth(kEarthTables);
    return s_Earth;
}

}  // namespace DekiSky
