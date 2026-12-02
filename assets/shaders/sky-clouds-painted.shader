// The clouds of the Sky component's Stylized look (deki-sky): the painted
// sky's own colour, with flat-shaded clouds laid over it. Each cloud has two
// tones, lit and in shade, with a short step between, a crisp outline and a
// bright rim where it thins towards the sun, as painted clouds have. The
// cloud map is the one sky-clouds.shader reads (CloudLayer.h): one read of it
// where the sky is clear, two where there is cloud.
//
// What the Sky gives it is what it gives sky-clouds.shader:
//
//   f.normal     which way the pixel looks, in the world
//   f.albedo     the sky's colour, from the dome's corners; the disks' and
//                stars' their own
//   uParams      the clouds' look: how much finer the map is read, how
//                wispy they are, how closed a deck (CloudLayer::LookOf)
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
static const float kLightReach = 0.04;    // how far towards the light the map is read again
static const float kChange = 0.2;         // CloudLayer::kChange: how much the clouds grow and shrink
static const float kOutline = 0.12;       // how thick cloud starts to show
static const float kOutlineSoft = 0.11;   // how soft its outline is: fluffy, not inked
static const float kStepSoft = 0.14;      // how soft the step from lit to shade is: a painted blend

float3 Srgb(float3 c)
{
    const float3 low = c * 12.92;
    const float3 high = 1.055 * pow(max(c, 0.0), 1.0 / 2.4) - 0.055;
    return float3(c.x <= 0.0031308 ? low.x : high.x, c.y <= 0.0031308 ? low.y : high.y,
                  c.z <= 0.0031308 ? low.z : high.z);
}

// Daylight.cpp's ToDisplay, as sky-clouds.shader has it.
static const float kKnee = 0.9;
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

// CloudLayer::ChangeAt, as sky-clouds.shader has it.
float ChangeAt(float2 at, float phase)
{
    const float a = sin(6.2831853 * (3.0 * at.x + at.y) + phase);
    const float b = sin(6.2831853 * (2.0 * at.y - at.x) - phase * 0.77);
    const float c = sin(6.2831853 * (2.0 * at.x - 3.0 * at.y) + phase * 0.61 + 1.7);
    return (a + b + c) * (1.0 / 3.0);
}

// The clouds seen along `view`, `look` how large (x), how wispy (y) and how
// closed a deck (z): their colour as shown (rgb) and how much they cover (a).
float4 PaintedCloudsAt(float3 view, float3 look)
{
    if (uColor.a <= 0.0 || view.y <= 0.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    const float2 blows = uColor.rg * 2.0 - 1.0;
    const float2 still = view.xz * (kDomeScale * look.x / (view.y + kDomeLift));
    const float2 here = still - CloudDrift(5.0);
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
    if (shape + kChange <= from && deck <= 0.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    shape += kChange * ChangeAt(here, CloudPhase());
    const float span = max(uColor.a, 0.02);
    const float density = saturate((shape - from) / span) + deck;
    const float shows = smoothstep(kOutline - kOutlineSoft, kOutline + kOutlineSoft, density);
    if (shows <= 0.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }

    // How much cloud lies between this pixel and the key light: the map read
    // again a little way towards the light's place on the dome.
    const float3 key = normalize(CloudLight(2.0).rgb * 2.0 - 1.0);
    const float2 way = key.xz / max(key.y + kDomeLift, 0.05) - view.xz / (view.y + kDomeLift);
    const float2 reach = way * (kLightReach / max(length(way), 1e-4));
    const float ahead = saturate((uTexture3.SampleGrad(uTexture3Sampler, here + reach, hereX, hereY).g - from) / span);
    const float thick = saturate((map.b - from) / span);
    // A low light leaves more of the cloud in shade.
    const float slant = 1.0 - 0.4 * saturate(key.y * 2.0);
    const float shadow = ahead * (0.4 + 0.25 * slant) + thick * 0.3 + deck * 0.5;
    const float inShade = smoothstep(0.58 - kStepSoft, 0.58 + kStepSoft, shadow);

    // The two tones: lit by the key light and the sky, and in shade the same
    // a little darker and bluer.
    const float4 beamTexel = CloudLight(0.0);
    const float4 skyTexel = CloudLight(1.0);
    const float3 beam = beamTexel.rgb * beamTexel.rgb * kLightRange;
    const float3 sky = skyTexel.rgb * skyTexel.rgb * kLightRange;
    const float3 lit = ToDisplay(beam * 1.1 + sky);
    const float3 shade = lit * float3(0.80, 0.83, 0.89);
    float3 colour = lerp(lit, shade, inShade);
    // The rim: where a cloud thins looking towards the light, its edge
    // shines.
    const float towards = saturate(dot(view, key));
    const float edge = 1.0 - smoothstep(kOutline, kOutline + 0.25, density);
    colour = lerp(colour, saturate(lit * 1.25), edge * towards * towards * 0.8);
    // Towards the horizon it thins into the haze.
    return float4(colour, shows * saturate(view.y * 6.0));
}

float4 Shade(Fragment f)
{
    const float4 cloud = PaintedCloudsAt(f.normal, uParams);
    if (cloud.a <= 0.0)
    {
        return float4(f.albedo.rgb, 1.0);
    }
    // No brighter than a few times the sky round them: by day that is white,
    // at night a dark grey, as a painted night has them.
    const float3 kLuma = float3(0.2126, 0.7152, 0.0722);
    const float most = dot(f.albedo.rgb, kLuma) * 2.2 + 0.05;
    const float3 colour = cloud.rgb * min(most / max(dot(cloud.rgb, kLuma), 1e-4), 1.0);
    return float4(lerp(f.albedo.rgb, colour, cloud.a), 1.0);
}
