// The clouds of the Sky component (deki-sky), for a Mobile or a Medium sky:
// the sky's own colour, with the clouds laid over it. The cloud map is made
// once on the CPU (CloudLayer.h) and lit here, three reads of it a pixel.
//
// What the Sky gives it:
//
//   f.normal     which way the pixel looks, in the world
//   f.albedo     the sky's colour: Mobile's from the dome's corners,
//                Medium's from its table; the disks' and stars' their own
//   uColor       red and green: which way the wind blows (x and z, 0 to 1
//                for -1 to 1); blue: how fast, 1 for 100 m/s; alpha: clouds
//   uTexture3    the cloud map: the shape's rank (r), blurred a little (g)
//                and more (b), repeating
//   uTexture4    the clouds' light, 4 x 1 (CloudLayer::LightTexels)

static const float kDomeLift = 0.2;       // CloudLayer::kDomeLift
static const float kDomeScale = 0.28;     // CloudLayer::kDomeScale
static const float kCloudMetres = 1500.0; // CloudLayer::kHeightMetres
static const float kLightRange = 16.0;    // CloudLayer::kLightRange
static const float kFastestWind = 100.0;  // SkyComponent.cpp
static const float kLightReach = 0.03;    // how far towards the light the map is read again
static const float kSilver = 0.6;         // how strongly cloud scatters light onwards (the silver lining)
static const float kPowder = 0.6;         // how dark the edges turned to the light are
static const float kDetail = 6.0;         // how much finer the map is read to wear the edges

float3 Srgb(float3 c)
{
    const float3 low = c * 12.92;
    const float3 high = 1.055 * pow(max(c, 0.0), 1.0 / 2.4) - 0.055;
    return float3(c.x <= 0.0031308 ? low.x : high.x, c.y <= 0.0031308 ? low.y : high.y,
                  c.z <= 0.0031308 ? low.z : high.z);
}

// Daylight.cpp's ToDisplay, as sky.shader has it: the brightness tone
// mapped keeping the hue, the brightest channel eased under 1 past a knee as
// the colour leans to white, then sRGB.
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

// One of the clouds' light texels (CloudLayer::LightTexels).
float4 CloudLight(float texel)
{
    return uTexture4.Sample(uTexture4Sampler, float2((texel + 0.5) / 4.0, 0.5));
}

// A light texel's light, as the sky is drawn before tone mapping.
float3 CloudLightColour(float texel)
{
    const float3 root = CloudLight(texel).rgb;
    return root * root * kLightRange;
}

// The clouds seen along `view`: their light, as the sky is drawn before tone
// mapping (rgb), and how much they cover (a). The map is laid on the dome by
// direction (CloudLayer.h) and drifts with the wind; a finer read of it
// wears the edges. The style (the fourth light texel and the others'
// alpha) says which shape, how large, how closed and how dark. Each pixel is lit
// towards the sun's (or the moon's) place on the dome, from one more read of
// the map that way: the light that gets through the cloud on its way
// (Beer's law, and a share that gets deeper by scattering many times),
// brighter looking towards the light (Henyey-Greenstein: the silver lining)
// and the edges turned to it darker (the powder effect). Looking away from
// the light the eye sees the side it lights, so the light goes less deep.
// The sky and the ground light the rest, a little less where it is thick.
float4 CloudsAt(float3 view)
{
    if (uColor.a < 0.5 || view.y <= 0.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    const float4 beamTexel = CloudLight(0.0);
    const float4 skyTexel = CloudLight(1.0);
    const float4 keyTexel = CloudLight(2.0);
    const float4 style = CloudLight(3.0);
    const float3 key = normalize(keyTexel.rgb * 2.0 - 1.0);
    const float from = 1.0 - keyTexel.a;
    const float span = max(keyTexel.a, 0.02);
    const float absorb = beamTexel.a * 8.0;
    const float wearMost = skyTexel.a;
    const float wisps = style.r;
    const float deck = style.g;
    const float opaque = style.b * 8.0;
    const float2 blows = uColor.rg * 2.0 - 1.0;
    const float2 wind = blows * (uColor.b * kFastestWind / kCloudMetres * kDomeScale / (1.0 + kDomeLift));
    // Larger clouds: the map read coarser.
    const float2 still = view.xz / (view.y + kDomeLift) * (kDomeScale / (style.a * 2.0));
    const float2 here = still - wind * uTime;
    const float4 map = uTexture3.Sample(uTexture3Sampler, here);
    // Cirrus streaks lie along the wind.
    const float2 along = normalize(blows + float2(1e-4, 0.0));
    const float2 streaked = float2(dot(here, along), dot(here, float2(-along.y, along.x)));
    const float shape = wisps > 0.0 ? lerp(map.r, uTexture3.Sample(uTexture3Sampler, streaked).a, wisps) : map.r;
    float density = saturate((shape - from) / span);
    if (wearMost > 0.0)
    {
        // The finer read drifts a little slower, so the edges it wears change.
        const float fine = uTexture3.Sample(uTexture3Sampler, (still - wind * (uTime * 0.85)) * kDetail + 0.37).r;
        const float wear = wearMost * (1.0 - fine);
        density = saturate((density - wear) / (1.0 - wear));
    }
    // Towards the key light's place on the dome.
    const float2 way = key.xz / max(key.y + kDomeLift, 0.05) - view.xz / (view.y + kDomeLift);
    const float2 reach = way * (kLightReach / max(length(way), 1e-4));
    const float ahead = uTexture3.Sample(uTexture3Sampler, here + reach).g;
    // A low light crosses more of the cloud on its way: only the edges
    // and sides turned to it catch it, the rest stays grey.
    const float slant = 1.0 / sqrt(max(key.y, 0.1));
    const float depth = absorb * slant * (density * 0.5 + saturate((ahead - from) / span) + deck);
    const float cosAngle = dot(view, key);
    // Low in the sky, looking away from the light, the eye sees the sides
    // it lights; overhead it sees the bases, whichever way.
    const float front = 0.3 + 0.7 * saturate(view.y * 2.5);
    const float seen = depth * (front + (1.0 - front) * saturate(cosAngle * 0.5 + 0.5));
    const float through = max(exp(-seen), 0.3 * exp(-seen * 0.25));
    const float powder = 1.0 - exp(-2.0 * (depth + 0.3));
    const float lit = through * (1.0 - kPowder * 0.5 * (1.0 - cosAngle) * (1.0 - powder));
    const float phase =
        0.5 + 0.5 * (1.0 - kSilver * kSilver) / pow(1.0 + kSilver * kSilver - 2.0 * kSilver * cosAngle, 1.5);
    const float thick = saturate((map.b - from) / span);
    // Thick cloud gets less of the sky's light; a closed deck more so.
    const float shade = 1.0 - (0.2 + 0.3 * deck) * thick;
    const float3 light = CloudLightColour(0.0) * (lit * phase) + CloudLightColour(1.0) * shade;
    // Thin cloud lets the sky through, a deck closes over it, and it thins
    // into the haze towards the horizon.
    return float4(light, (1.0 - exp(-(density + deck) * opaque)) * saturate(view.y * 6.0));
}

float4 Shade(Fragment f)
{
    const float3 view = normalize(f.normal);
    const float4 cloud = CloudsAt(view);
    return float4(lerp(f.albedo.rgb, ToDisplay(cloud.rgb), cloud.a), 1.0);
}
