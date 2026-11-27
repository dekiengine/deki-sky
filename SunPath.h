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
