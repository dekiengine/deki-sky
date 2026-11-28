// The rain of the Rain component (deki-sky): thin streaks falling through a
// box that repeats round the eye. The mesh is made once (Falling.cpp);
// every drop is moved here.
//
// What the Rain gives it:
//
//   position     the drop's place in a unit box
//   normal       x which end of its streak the corner is (0 the head, 1 the
//                tail), y which side (-1 or 1), z the share of the heaviest
//                rain from which the drop falls
//   uParams      how hard it rains (0 to 1), how wide the box is, in metres,
//                and how fast the drops fall, in metres a second
//   uColor       red and green: which way the wind blows (x and z, 0 to 1
//                for -1 to 1); blue: how fast, 1 for 40 m/s
//
// The mesh's object should not turn or scale: the drops are placed in the
// world and moved back by its position only.

static const float kFastestWind = 40.0;     // Falling.h
static const float kStreakSeconds = 0.035;  // how long a streak is, in its fall: what the eye blurs
static const float kDropWidth = 0.006;      // metres across, near
static const float kPixelAngle = 0.0025;    // and at least this much of the view across, so it never vanishes
static const float kNearest = 0.6;          // metres: nearer drops are left out, as they would fill the view

float3 Displace(float3 position, float3 normal)
{
    const float3 origin = float3(uModel[0][3], uModel[1][3], uModel[2][3]);
    // Not falling at this rain: all four corners at one point, no pixels.
    if (normal.z >= uParams.x)
    {
        return uEye - origin;
    }
    const float area = uParams.y;
    const float2 wind = (uColor.rg * 2.0 - 1.0) * (uColor.b * kFastestWind);
    const float3 velocity = float3(wind.x, -uParams.z, wind.y);
    // Falling through a box `area` wide that repeats round the eye: where it
    // is in the box now, relative to the eye.
    const float3 moved = position + (velocity * uTime - uEye) / area;
    const float3 at = uEye + (frac(moved) - 0.5) * area;
    const float3 toEye = uEye - at;
    const float distance = length(toEye);
    if (distance < kNearest)
    {
        return uEye - origin;
    }
    // A streak along its fall, facing the eye.
    const float speed = length(velocity);
    const float3 along = velocity / max(speed, 1e-4);
    const float3 side = normalize(cross(along, toEye / distance) + float3(1e-5, 0.0, 0.0));
    const float width = max(kDropWidth, distance * kPixelAngle);
    return at + along * (normal.x * speed * kStreakSeconds) + side * (normal.y * width * 0.5) - origin;
}

float4 Shade(Fragment f)
{
    // Drops catch the light all round, a little brighter than the air: dark
    // under a storm, bright in its lightning.
    const float3 sky = lerp(uAmbientGround, uAmbient, 0.7);
    // Faint at its ends and edges, as a falling drop blurs.
    const float along = sin(f.uv.y * 3.14159265);
    const float across = 1.0 - abs(f.uv.x * 2.0 - 1.0);
    return float4(saturate(sky * 0.85 + 0.12), along * saturate(across * 2.0));
}
