// The snow of the Snow component (deki-sky): flakes drifting down through a
// box that repeats round the eye, each swaying on its way. The mesh is made
// once (Falling.cpp); every flake is moved here.
//
// What the Snow gives it:
//
//   position     the flake's place in a unit box
//   normal       x which edge of its square the corner is (0 the top, 1 the
//                bottom), y which side (-1 or 1), z the share of the heaviest
//                snow from which it falls
//   uParams      how hard it snows (0 to 1), how wide the box is, in metres,
//                and how fast the flakes fall, in metres a second
//   uColor       red and green: which way the wind blows (x and z, 0 to 1
//                for -1 to 1); blue: how fast, 1 for 40 m/s
//
// The mesh's object should not turn or scale: the flakes are placed in the
// world and moved back by its position only.

static const float kFastestWind = 40.0;   // Falling.h
static const float kFlake = 0.03;         // metres across, near, for an average flake
static const float kPixelAngle = 0.004;   // and at least this much of the view across, so it never vanishes
static const float kSway = 0.35;          // metres a flake sways to each side
static const float kNearest = 0.4;        // metres: nearer flakes are left out, as they would fill the view

float3 Displace(float3 position, float3 normal)
{
    const float3 origin = float3(uModel[0][3], uModel[1][3], uModel[2][3]);
    // Not falling in this snow: all four corners at one point, no pixels.
    if (normal.z >= uParams.x)
    {
        return uEye - origin;
    }
    const float area = uParams.y;
    const float2 wind = (uColor.rg * 2.0 - 1.0) * (uColor.b * kFastestWind);
    const float3 velocity = float3(wind.x, -uParams.z, wind.y);
    // Falling through a box `area` wide that repeats round the eye, swaying
    // on its own beat as it goes.
    const float beat = position.x * 37.0 + position.z * 11.0;
    const float3 sway = float3(sin(uTime * 1.3 + beat), 0.0, cos(uTime * 0.9 + beat * 1.7)) * kSway;
    const float3 moved = position + (velocity * uTime + sway - uEye) / area;
    const float3 at = uEye + (frac(moved) - 0.5) * area;
    const float3 toEye = uEye - at;
    const float distance = length(toEye);
    if (distance < kNearest)
    {
        return uEye - origin;
    }
    // A small square facing the eye, drawn round (Shade), each flake its own
    // size: most small, a few large clumps.
    const float3 facing = toEye / distance;
    const float3 side = normalize(cross(float3(0.0, 1.0, 0.0), facing) + float3(1e-5, 0.0, 0.0));
    const float3 up = cross(facing, side);
    const float own = frac(beat * 0.618);
    const float size = max(kFlake * (0.5 + 1.5 * own * own), distance * kPixelAngle);
    return at + up * ((0.5 - normal.x) * size) + side * (normal.y * size * 0.5) - origin;
}

float4 Shade(Fragment f)
{
    // White, lit by the light all round: grey in the gloom, bright by day.
    // Round and soft-edged: solid in the middle, fading to nothing at the rim.
    const float3 sky = lerp(uAmbientGround, uAmbient, 0.7);
    const float2 at = f.uv * 2.0 - 1.0;
    const float rim = saturate(1.0 - dot(at, at));
    return float4(saturate(sky * 1.1 + 0.25), rim * rim * (3.0 - 2.0 * rim));
}
