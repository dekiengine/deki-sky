#pragma once

// Where the sun, the moon and the stars are in the sky at a time of day, on a
// day of the year, seen from a latitude. The usual approximations of
// astronomy books (a circular orbit, solar time): a few tenths of a degree
// off, which no one sees in a game.
//
// The world is Y up. North is -Z turned by the north angle round Y, east is
// to its right: +X when north is -Z.

#include <deki/Vector.h>

#include <cmath>

namespace DekiSky
{

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kDegrees = kPi / 180.0f;

/// A place in the sky: how high (0 the horizon, pi/2 straight up) and which
/// way, from north towards east, in radians.
struct SkyPlace
{
    float elevation = 0.0f;
    float azimuth = 0.0f;
};

/// How far north of the celestial equator the sun is on day `dayOfYear` (1
/// the first of January), in radians: +23.44 degrees in late June, -23.44 in
/// late December.
inline float SunDeclination(float dayOfYear)
{
    return -23.44f * kDegrees * std::cos(2.0f * kPi * (dayOfYear + 10.0f) / 365.0f);
}

/// The hour angle of the sun at `hour` (solar time, 12 noon), in radians:
/// how far the sky has turned since noon.
inline float SunHourAngle(float hour)
{
    return (hour - 12.0f) * 15.0f * kDegrees;
}

/// Where something on the celestial sphere is seen from `latitude`: its hour
/// angle (0 when it is highest, growing through the afternoon) and its
/// declination, all in radians.
inline SkyPlace PlaceInSky(float hourAngle, float declination, float latitude)
{
    const float sinLat = std::sin(latitude);
    const float cosLat = std::cos(latitude);
    const float sinDec = std::sin(declination);
    const float cosDec = std::cos(declination);
    const float cosHour = std::cos(hourAngle);
    SkyPlace place;
    place.elevation = std::asin(std::fmin(std::fmax(sinLat * sinDec + cosLat * cosDec * cosHour, -1.0f), 1.0f));
    place.azimuth = std::atan2(-cosDec * std::sin(hourAngle), sinDec * cosLat - cosDec * sinLat * cosHour);
    if (place.azimuth < 0.0f)
    {
        place.azimuth += 2.0f * kPi;
    }
    return place;
}

/// Which way north is in the world, `northAngle` radians round Y from -Z.
inline Deki::Vector3 NorthOf(float northAngle)
{
    return Deki::Vector3(std::sin(northAngle), 0.0f, -std::cos(northAngle));
}

/// The direction towards `place`, a unit vector in the world.
inline Deki::Vector3 DirectionOf(const SkyPlace& place, float northAngle)
{
    const Deki::Vector3 north = NorthOf(northAngle);
    const Deki::Vector3 east(-north.z, 0.0f, north.x);
    const float level = std::cos(place.elevation);
    return north * (level * std::cos(place.azimuth)) + east * (level * std::sin(place.azimuth)) +
           Deki::Vector3(0.0f, std::sin(place.elevation), 0.0f);
}

/// The sun at `hour` on `dayOfYear`, seen from `latitude` (radians, north
/// positive).
inline SkyPlace SunPlace(float hour, float dayOfYear, float latitude)
{
    return PlaceInSky(SunHourAngle(hour), SunDeclination(dayOfYear), latitude);
}

/// Days from one new moon to the next.
inline constexpr float kSynodicMonth = 29.530588f;
/// Days the moon takes to cross the ecliptic going the same way again.
inline constexpr float kDraconicMonth = 27.212221f;
/// How far the Earth's axis is tilted from its orbit, and the moon's orbit
/// from the Earth's.
inline constexpr float kObliquity = 23.44f * kDegrees;
inline constexpr float kMoonTilt = 5.145f * kDegrees;

/// Where the sun is along the ecliptic on `dayOfYear` (its longitude, 0 at
/// the March equinox), in radians.
inline float SunLongitude(float dayOfYear)
{
    return 2.0f * kPi * (dayOfYear - 80.0f) / 365.25f;
}

/// A place given along and off the ecliptic as right ascension and
/// declination, all in radians.
inline void ToEquatorial(float longitude, float latitude, float& ascension, float& declination)
{
    const float sinDeclination =
        std::sin(latitude) * std::cos(kObliquity) + std::cos(latitude) * std::sin(kObliquity) * std::sin(longitude);
    declination = std::asin(std::fmin(std::fmax(sinDeclination, -1.0f), 1.0f));
    ascension = std::atan2(std::sin(longitude) * std::cos(kObliquity) - std::tan(latitude) * std::sin(kObliquity),
                           std::cos(longitude));
}

/// The moon `age` days after new moon, at `hour` on `dayOfYear`, seen from
/// `latitude`: east of the sun by its age's share of a turn, a little above
/// or below the ecliptic, so it rises about 50 minutes later each day.
inline SkyPlace MoonPlace(float hour, float dayOfYear, float age, float latitude)
{
    const float days = dayOfYear + hour / 24.0f;
    const float sunLongitude = SunLongitude(days);
    const float moonLongitude = sunLongitude + 2.0f * kPi * age / kSynodicMonth;
    const float moonLatitude = kMoonTilt * std::sin(2.0f * kPi * days / kDraconicMonth);
    float sunAscension = 0.0f;
    float sunDeclination = 0.0f;
    float moonAscension = 0.0f;
    float moonDeclination = 0.0f;
    ToEquatorial(sunLongitude, 0.0f, sunAscension, sunDeclination);
    ToEquatorial(moonLongitude, moonLatitude, moonAscension, moonDeclination);
    // The moon's hour angle is the sun's, less how far east of it the moon is.
    return PlaceInSky(SunHourAngle(hour) - (moonAscension - sunAscension), moonDeclination, latitude);
}

/// How bright the moon is, 1 when full, from the cosine of the angle
/// between it and the sun in the sky. The phase law (Allen's): a half moon
/// gives about a tenth of a full one's light, not half.
inline float MoonBrightness(float cosSunToMoon)
{
    const float phase = 180.0f - std::acos(std::fmin(std::fmax(cosSunToMoon, -1.0f), 1.0f)) / kDegrees;
    const float p2 = phase * phase;
    return std::pow(10.0f, -0.4f * (0.026f * phase + 4.0e-9f * p2 * p2));
}

/// How far the stars have turned at `hour` on `dayOfYear`: the local
/// sidereal time, in radians. A star at right ascension `a` has the hour
/// angle StarTurn(...) - a.
inline float StarTurn(float hour, float dayOfYear)
{
    // The sun's right ascension grows a full turn a year from the March
    // equinox, near day 80.
    const float sunAscension = 2.0f * kPi * (dayOfYear - 80.0f) / 365.25f;
    return SunHourAngle(hour) + sunAscension;
}

}  // namespace DekiSky
