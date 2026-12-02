// The clouds of the Sky component (deki-sky), for a Mobile or a Medium sky:
// the sky's own colour, with the clouds laid over it. The cloud map is made
// once on the CPU (CloudLayer.h) and lit here: one read of it where the
// sky is clear, three where there is cloud.
//
// What the Sky gives it:
//
//   f.normal     which way the pixel looks, in the world
//   f.albedo     the sky's colour: Mobile's from the dome's corners,
//                Medium's from its table; the disks' and stars' their own
//   uParams      the clouds' look: how much finer the map is read, how
//                wispy they are, how closed a deck (CloudLayer::LookOf); read
//                here so clear sky reads no light texel
//   uColor       red and green: which way the wind blows (x and z, 0 to 1
//                for -1 to 1); blue: how fast, 1 for 100 m/s; alpha: how
//                much of the sky the clouds cover, 0 for none
//   uTexture3    the cloud map: the shape's rank (r), blurred a little (g)
//                and more (b), repeating
//   uTexture4    the clouds' light, 16 x 1 (CloudLayer::LightTexels), and
//                how far they have drifted and changed, on the day's pace

static const float kDomeLift = 0.2;       // CloudLayer::kDomeLift
static const float kDomeScale = 0.28;     // CloudLayer::kDomeScale
static const float kLightRange = 16.0;    // CloudLayer::kLightRange
static const float kLightReach = 0.03;    // how far towards the light the map is read again
static const float kSilver = 0.6;         // how strongly cloud scatters light onwards (the silver lining)
static const float kSilverFit = 1.55 * kSilver - 0.55 * kSilver * kSilver * kSilver;  // Schlick's k for it
static const float kPowder = 0.6;         // how dark the edges turned to the light are
static const float kChange = 0.2;         // CloudLayer::kChange: how much the clouds grow and shrink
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
static const float kKnee = 0.9;     // Daylight.cpp's ToDisplay: keep the two alike
static const float kWhitest = 0.3;

float3 ToDisplay(float3 light)
{
    const float brightness = max(dot(light, float3(0.2126, 0.7152, 0.0722)), 1e-9);
    float3 mapped = light * ((1.0 - exp(-brightness)) / brightness);
    const float peak = max(mapped.x, max(mapped.y, mapped.z));
    if (peak > kKnee)
    {
        const float over = peak - kKnee;
        const float eased = kKnee + (1.0 - kKnee) * (1.0 - exp(-over / (1.0 - kKnee)));
        const float white = kWhitest * over / (over + (1.0 - kKnee));
        mapped = mapped * ((1.0 - white) * eased / peak) + white * eased;
    }
    return Srgb(mapped);
}

// One of the clouds' light texels (CloudLayer::LightTexels).
float4 CloudLight(float texel)
{
    return uTexture4.Sample(uTexture4Sampler, float2((texel + 0.5) / 16.0, 0.5));
}

// A pair of places 0 to 1 kept in a light texel's 16 bits each
// (CloudLayer::LightTexels): texel 5 how far the wind has moved the clouds,
// 6 the finer read; on the clouds' clock, which keeps the day's pace.
float2 CloudDrift(float texel)
{
    const float4 t = CloudLight(texel);
    return float2(t.r * 65280.0 + t.g * 255.0, t.b * 65280.0 + t.a * 255.0) / 65535.0;
}

// How far the clouds have changed: ChangeAt's phase (texel 7).
float CloudPhase()
{
    const float4 t = CloudLight(7.0);
    return (t.r * 65280.0 + t.g * 255.0) / 65535.0 * 628.31853;  // CloudLayer::kPhaseRange
}

// How the clouds grow (up to 1) and shrink (down to -1) at map place `at`
// as time goes on (`phase`): three slow waves across the map, each its own
// way, repeating with it (CloudLayer::ChangeAt: keep the two alike).
float ChangeAt(float2 at, float phase)
{
    const float a = sin(6.2831853 * (3.0 * at.x + at.y) + phase);
    const float b = sin(6.2831853 * (2.0 * at.y - at.x) - phase * 0.77);
    const float c = sin(6.2831853 * (2.0 * at.x - 3.0 * at.y) + phase * 0.61 + 1.7);
    return (a + b + c) * (1.0 / 3.0);
}

// The clouds seen along `view`, `look` how large (x: how much finer the map
// is read), how wispy (y) and how closed a deck (z): their light, as the sky
// is drawn before tone mapping (rgb), and how much they cover (a). The map is laid on the dome by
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
float4 CloudsAt(float3 view, float3 look)
{
    if (uColor.a <= 0.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    // Clear sky is most of the sky: until a pixel is known to have cloud it
    // does as little as it can. Where the map is read: the dome's place for
    // this direction, larger clouds read coarser, moved on by the wind.
    const float2 blows = uColor.rg * 2.0 - 1.0;
    const float2 still = view.xz * (kDomeScale * look.x / (max(view.y, 0.0) + kDomeLift));
    const float2 here = still - CloudDrift(5.0);
    // How far apart neighbouring pixels read it, before any branch: the
    // reads after one take their detail from these.
    const float2 hereX = ddx(here);
    const float2 hereY = ddy(here);
    const float4 map = uTexture3.SampleGrad(uTexture3Sampler, here, hereX, hereY);
    const float wisps = look.y;
    const float deck = look.z;
    float shape = map.r;
    if (wisps > 0.0)
    {
        // Cirrus streaks lie along Wind Direction (red, green), as high up
        // the wind keeps its way; they drift as far as the rest, as their
        // own light texel (8) says in their place, so a turning wind turns
        // their path and nothing swings.
        const float2 along = normalize(blows + float2(1e-4, 0.0));
        const float2 side = float2(-along.y, along.x);
        const float2 streaked = float2(dot(still, along), dot(still, side)) - CloudDrift(8.0);
        const float wisp = uTexture3.SampleGrad(uTexture3Sampler, streaked, float2(dot(hereX, along), dot(hereX, side)),
                                                float2(dot(hereY, along), dot(hereY, side))).a;
        shape = lerp(shape, wisp, wisps);
    }
    const float from = 1.0 - uColor.a;
    // Clear sky, unless a deck closes it, or under the horizon: no more. Far
    // enough from cloud, whatever the clouds' change does here.
    if ((shape + kChange <= from && deck <= 0.0) || view.y <= 0.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    const float span = max(uColor.a, 0.02);
    if (deck >= 0.5)
    {
        // A deck more closed than open, an overcast's or a storm's: hardly
        // any beam gets through it (a few hundredths at most) and its
        // changing shape hardly shows, so it is the sky's light, less where
        // thick, as the full light below works it out, for much less. Every
        // pixel of such a sky has cloud, so the full light would be paid
        // over all of it.
        const float thickest = saturate((map.b - from) / span);
        const float4 skyLight = CloudLight(1.0);
        const float3 grey = skyLight.rgb * skyLight.rgb * (kLightRange * (1.0 - (0.2 + 0.3 * deck) * thickest));
        const float covered = saturate((shape - from) / span) + deck;
        // Half closed it thins into the haze towards the horizon, as open
        // cloud does; all but closed, a storm's, it reaches the horizon.
        const float low = saturate(view.y * 6.0);
        const float thinned = low + (1.0 - low) * saturate((deck - 0.5) * 2.2222);
        return float4(grey, (1.0 - exp(-covered * CloudLight(3.0).b * 8.0)) * thinned);
    }
    // The clouds form, grow and break up as time goes on, as fast as the
    // fifth light texel's alpha says.
    shape += kChange * ChangeAt(here, CloudPhase());
    if (shape <= from && deck <= 0.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    float density = saturate((shape - from) / span);
    const float4 beamTexel = CloudLight(0.0);
    const float4 skyTexel = CloudLight(1.0);
    const float wearMost = skyTexel.a;
    if (wearMost > 0.0)
    {
        // The finer read drifts a little slower, so the edges it wears change.
        const float fine = uTexture3.SampleGrad(uTexture3Sampler, still * kDetail - CloudDrift(6.0) + 0.37,
                                                hereX * kDetail, hereY * kDetail).r;
        const float wear = wearMost * (1.0 - fine);
        density = saturate((density - wear) / (1.0 - wear));
    }
    const float3 key = normalize(CloudLight(2.0).rgb * 2.0 - 1.0);
    // Towards the key light's place on the dome.
    const float2 way = key.xz / max(key.y + kDomeLift, 0.05) - view.xz / (view.y + kDomeLift);
    const float2 reach = way * (kLightReach / max(length(way), 1e-4));
    const float ahead = uTexture3.SampleGrad(uTexture3Sampler, here + reach, hereX, hereY).g;
    // A low light crosses more of the cloud on its way: only the edges
    // and sides turned to it catch it, the rest stays grey.
    const float slant = 1.0 / sqrt(max(key.y, 0.1));
    const float depth = beamTexel.a * 8.0 * slant * (density * 0.5 + saturate((ahead - from) / span) + deck);
    const float cosAngle = dot(view, key);
    // Low in the sky, looking away from the light, the eye sees the sides
    // it lights; overhead it sees the bases, whichever way.
    const float front = 0.3 + 0.7 * saturate(view.y * 2.5);
    const float seen = depth * (front + (1.0 - front) * saturate(cosAngle * 0.5 + 0.5));
    // One exp for both: e^-seen is the quarter's fourth power.
    const float quarter = exp(-seen * 0.25);
    const float through = max(quarter * quarter * quarter * quarter, 0.3 * quarter);
    const float powder = 1.0 - exp(-2.0 * (depth + 0.3));
    const float lit = through * (1.0 - kPowder * 0.5 * (1.0 - cosAngle) * (1.0 - powder));
    // Schlick's fit of Henyey-Greenstein, without its pow.
    const float onwards = 1.0 - kSilverFit * cosAngle;
    const float phase = 0.5 + 0.5 * (1.0 - kSilverFit * kSilverFit) / (onwards * onwards);
    const float thick = saturate((map.b - from) / span);
    // Thick cloud gets less of the sky's light; a closed deck more so.
    const float shade = 1.0 - (0.2 + 0.3 * deck) * thick;
    const float3 light = beamTexel.rgb * beamTexel.rgb * (kLightRange * lit * phase) +
                         skyTexel.rgb * skyTexel.rgb * (kLightRange * shade);
    // Thin cloud lets the sky through, a deck closes over it, and it thins
    // into the haze towards the horizon.
    return float4(light, (1.0 - exp(-(density + deck) * CloudLight(3.0).b * 8.0)) * saturate(view.y * 6.0));
}

float4 Shade(Fragment f)
{
    // Already unit length: the mesh use divides by its length.
    const float3 view = f.normal;
    const float4 cloud = CloudsAt(view, uParams);
    if (cloud.a <= 0.0)
    {
        return float4(f.albedo.rgb, 1.0);
    }
    return float4(lerp(f.albedo.rgb, ToDisplay(cloud.rgb), cloud.a), 1.0);
}
