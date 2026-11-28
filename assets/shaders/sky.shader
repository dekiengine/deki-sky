// The High sky of the Sky component (deki-sky): the light through the air
// worked out for every pixel, as Hillaire 2020 does ("A Scalable and
// Production Ready Sky and Atmosphere Rendering Technique"): along the line
// of sight, the light each bit of air and haze scatters towards the eye, the
// sun's light reaching it read from the transmittance table and the light
// scattered more than once from the multiple scattering table. Atmosphere.cpp
// works out the same on the CPU; keep the two alike.
//
// What the Sky gives it:
//
//   f.normal     which way the pixel looks, in the world
//   f.uv         where the sun is: x its azimuth, atan2(x, -z), y its
//                elevation, in radians. A v above 4: one of the disks or a
//                star, which comes in its own colour.
//   f.albedo     red and green: how bright the sky is drawn, log2 of it from
//                -8 to 24 in 16 bits; blue: how much the stars show
//   uParams      towards the moon, as long as its light is a share of a full
//                moon's (0 at new moon)
//   uColor       the wind and the clouds, as sky-clouds.shader reads them
//   uTexture1    the transmittance table, 64 x 32
//   uTexture2    the multiple scattering table, 32 x 32, 8 times brighter
//   uTexture3    the cloud layer, as sky-clouds.shader reads it
//   uTexture4    the billows, as sky-clouds.shader reads them
//
// Lengths are in kilometres; the sun gives 1 outside the air.

static const float kGround = 6360.0;
static const float kTop = 6460.0;
static const float kViewHeight = 0.2;
static const float kGroundAlbedo = 0.3;
static const float3 kRayleigh = float3(5.802e-3, 13.558e-3, 33.1e-3);
static const float kMieScattering = 3.996e-3;
static const float kMieExtinction = 4.440e-3;
static const float3 kOzone = float3(0.650e-3, 1.881e-3, 0.085e-3);
static const float kMieG = 0.8;
static const float kMoonShare = 0.004;   // Daylight.h
static const float kNoTwilight = -0.31;  // Daylight.h
static const float kMultipleScale = 8.0;
static const float kPi = 3.14159265;
static const int kSteps = 24;
static const float kTileMetres = 10000.0;  // CloudLayer::kTileMetres
static const float kHeightMetres = 1500.0; // CloudLayer::kHeightMetres
static const float kFastestWind = 100.0;   // SkyComponent.cpp
static const float kBillowRepeats = 4.0;   // sky-clouds.shader
static const float kWear = 0.8;            // sky-clouds.shader

// A place 0 to 1 in a table of `size` entries, from its first entry to its
// last, as the texel it is in.
float2 TableTexel(float2 at, float2 size)
{
    return (at * (size - 1.0) + 0.5) / size;
}

// What is left of the light leaving radius `r` at `cosZenith` to up there,
// by the top of the air; nothing where the ground is in the way.
float3 Transmittance(float r, float cosZenith)
{
    const float lean = r * r * (cosZenith * cosZenith - 1.0);
    if (cosZenith < 0.0 && lean + kGround * kGround >= 0.0)
    {
        return float3(0.0, 0.0, 0.0);
    }
    const float top = sqrt(kTop * kTop - kGround * kGround);
    const float rho = sqrt(max(r * r - kGround * kGround, 0.0));
    const float d = max(-r * cosZenith + sqrt(max(lean + kTop * kTop, 0.0)), 0.0);
    const float dMin = kTop - r;
    const float dMax = rho + top;
    const float2 at = float2((d - dMin) / (dMax - dMin), rho / top);
    return uTexture1.SampleLevel(uTexture1Sampler, TableTexel(at, float2(64.0, 32.0)), 0.0).rgb;
}

// Light scattered more than once at `height` with a light at `cosLight`.
float3 Multiple(float height, float cosLight)
{
    const float2 at = float2(cosLight * 0.5 + 0.5, height / (kTop - kGround));
    return uTexture2.SampleLevel(uTexture2Sampler, TableTexel(saturate(at), float2(32.0, 32.0)), 0.0).rgb /
           kMultipleScale;
}

float RayleighPhase(float c)
{
    return 3.0 / (16.0 * kPi) * (1.0 + c * c);
}

float MiePhase(float c)
{
    const float g2 = kMieG * kMieG;
    const float k = 3.0 / (8.0 * kPi) * (1.0 - g2) / (2.0 + g2);
    const float d = 1.0 + g2 - 2.0 * kMieG * c;
    return k * (1.0 + c * c) / (d * sqrt(d));
}

// The light reaching the eye from `view`, the sun towards `sun` and the moon
// towards `moon`, the moon's light `moonShare` of the sun's.
float3 Sky(float3 view, float3 sun, float3 moon, float moonShare)
{
    const float r0 = kGround + kViewHeight;
    // To the ground, or to the top of the air.
    const float lean = r0 * r0 * (view.y * view.y - 1.0);
    const bool ground = view.y < 0.0 && lean + kGround * kGround >= 0.0;
    const float length = ground ? -r0 * view.y - sqrt(lean + kGround * kGround)
                                : -r0 * view.y + sqrt(max(lean + kTop * kTop, 0.0));
    const float sunShare = sun.y > kNoTwilight ? 1.0 : 0.0;
    const float moonShown = moon.y > kNoTwilight ? moonShare : 0.0;
    const float c = dot(view, sun);
    const float m = dot(view, moon);
    const float sunPhaseR = RayleighPhase(c) * sunShare;
    const float sunPhaseM = MiePhase(c) * sunShare;
    const float moonPhaseR = RayleighPhase(m) * moonShown;
    const float moonPhaseM = MiePhase(m) * moonShown;

    float3 through = float3(1.0, 1.0, 1.0);
    float3 light = float3(0.0, 0.0, 0.0);
    float before = 0.0;
    for (int i = 0; i < kSteps; i++)
    {
        // Closer together near the eye, where the air is thickest.
        const float a = float(i + 1) / float(kSteps);
        const float after = length * a * a;
        const float step = after - before;
        const float3 p = float3(0.0, r0, 0.0) + view * (before + step * 0.3);
        before = after;

        const float r = sqrt(dot(p, p));
        const float3 up = p / r;
        const float height = r - kGround;
        const float rayleigh = exp(-max(height, 0.0) / 8.0);
        const float mie = exp(-max(height, 0.0) / 1.2);
        const float ozone = max(0.0, 1.0 - abs(height - 25.0) / 15.0);
        const float3 scatterR = kRayleigh * rayleigh;
        const float scatterM = kMieScattering * mie;
        const float3 extinction = scatterR + kMieExtinction * mie + kOzone * ozone;
        const float3 scatter = scatterR + scatterM;

        const float cosSun = dot(up, sun);
        const float cosMoon = dot(up, moon);
        float3 source = float3(0.0, 0.0, 0.0);
        if (sunShare > 0.0)
        {
            source += (scatterR * sunPhaseR + scatterM * sunPhaseM) * Transmittance(r, cosSun) +
                      scatter * Multiple(height, cosSun) * sunShare;
        }
        if (moonShown > 0.0)
        {
            source += (scatterR * moonPhaseR + scatterM * moonPhaseM) * Transmittance(r, cosMoon) +
                      scatter * Multiple(height, cosMoon) * moonShown;
        }
        const float3 stepThrough = exp(-extinction * step);
        light += through * (source - source * stepThrough) / extinction;
        through *= stepThrough;
    }
    if (ground)
    {
        // The ground the line of sight ends on, lit through the air.
        const float3 p = float3(0.0, r0, 0.0) + view * length;
        const float3 up = normalize(p);
        const float cosSun = dot(up, sun);
        const float cosMoon = dot(up, moon);
        const float lit = max(cosSun, 0.0) * sunShare;
        const float moonLit = max(cosMoon, 0.0) * moonShown;
        light += through * (Transmittance(kGround, cosSun) * lit + Transmittance(kGround, cosMoon) * moonLit) *
                 (kGroundAlbedo / kPi);
    }
    return light;
}

float3 Srgb(float3 c)
{
    const float3 low = c * 12.92;
    const float3 high = 1.055 * pow(max(c, 0.0), 1.0 / 2.4) - 0.055;
    return float3(c.x <= 0.0031308 ? low.x : high.x, c.y <= 0.0031308 ? low.y : high.y,
                  c.z <= 0.0031308 ? low.z : high.z);
}

// Daylight.cpp's ToDisplay: the brightness tone mapped keeping the hue,
// the brightest channel eased under 1 past a knee as the colour leans to
// white, then sRGB.
static const float kKnee = 0.8;

float3 ToDisplay(float3 light)
{
    const float brightness = max(dot(light, float3(0.2126, 0.7152, 0.0722)), 1e-9);
    float3 mapped = light * ((1.0 - exp(-brightness)) / brightness);
    const float peak = max(mapped.x, max(mapped.y, mapped.z));
    if (peak > kKnee)
    {
        const float over = peak - kKnee;
        const float eased = kKnee + (1.0 - kKnee) * (1.0 - exp(-over / (1.0 - kKnee)));
        const float white = 0.75 * over / (over + (1.0 - kKnee));
        mapped = mapped * ((1.0 - white) * eased / peak) + white * eased;
    }
    return Srgb(mapped);
}

// The clouds seen along `view`, as sky-clouds.shader works them out.
float4 CloudsAt(float3 view, float3 key)
{
    if (uColor.a < 0.5 || view.y <= 0.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    const float2 wind = (uColor.rg * 2.0 - 1.0) * (uColor.b * kFastestWind / kTileMetres);
    const float2 at = view.xz / (view.y + 0.1) * (kHeightMetres / kTileMetres);
    float4 cloud = uTexture3.Sample(uTexture3Sampler, at - wind * uTime);
    const float4 billow = uTexture4.Sample(uTexture4Sampler, (at - wind * (uTime * 0.8)) * kBillowRepeats);
    const float wear = kWear * (1.0 - billow.a);
    float cover = saturate((cloud.a - wear) / (1.0 - wear));
    cover = cover * cover * (3.0 - 2.0 * cover);
    cover *= saturate(view.y * 5.0);
    cloud.rgb *= 0.9 + 0.2 * billow.a;
    float near = saturate(dot(view, key));
    near *= near;
    near *= near;
    near *= near;
    near *= near;
    cloud.rgb *= 1.0 + near * (1.0 - cover) * 2.0;
    return float4(cloud.rgb, cover);
}

float4 Shade(Fragment f)
{
    const float3 view = normalize(f.normal);
    const float moonLight = length(uParams);
    const float3 moon = moonLight > 0.0 ? uParams / moonLight : float3(0.0, -1.0, 0.0);
    if (f.uv.y > 4.0)
    {
        // A disk or a star: in its own colour, behind the clouds. The Sky
        // does not say where the sun is on these corners, so the clouds'
        // glow is left out here.
        const float4 over = CloudsAt(view, float3(0.0, -1.0, 0.0));
        return float4(lerp(f.albedo.rgb, min(over.rgb, 1.0), over.a), 1.0);
    }
    const float3 sun = float3(cos(f.uv.y) * sin(f.uv.x), sin(f.uv.y), -cos(f.uv.y) * cos(f.uv.x));
    const float stop = (round(f.albedo.r * 255.0) * 256.0 + round(f.albedo.g * 255.0)) / 65535.0;
    const float exposure = exp2(stop * 32.0 - 8.0);
    // By day the moon's light is lost in the sun's (Daylight.cpp).
    const float moonShare = sun.y < 0.1 ? kMoonShare * moonLight : 0.0;
    float3 shown = ToDisplay(Sky(view, sun, moon, moonShare) * exposure);
    // The clouds, glowing round the sun, or the moon once the sun is down
    // (SkyComponent.cpp's key light).
    const float4 cloud = CloudsAt(view, sun.y < -0.2 && moonLight > 0.0 ? moon : sun);
    shown = lerp(shown, min(cloud.rgb, 1.0), cloud.a);
    // Half a step of noise, so the slow gradients of a dark sky show no bands.
    const float noise = frac(sin(dot(f.pixel, float2(12.9898, 78.233))) * 43758.5453);
    shown += (noise - 0.5) / 255.0;
    return float4(shown, 1.0);
}
