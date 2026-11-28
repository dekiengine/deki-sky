// The clouds of the Sky component (deki-sky), for a Mobile or a Medium sky:
// the sky's own colour, laid under the cloud layer. The CPU lights the
// clouds into an image (CloudLayer.h); a pixel finds where its line of sight
// meets the layer, reads the image once and lays it over the sky.
//
// What the Sky gives it:
//
//   f.normal     which way the pixel looks, in the world
//   f.albedo     the sky's colour: Mobile's from the dome's corners,
//                Medium's from its table; the disks' and stars' their own
//   uParams      towards the sun or, at night, the moon: thin cloud near it
//                glows
//   uColor       red and green: which way the wind blows (x and z, 0 to 1
//                for -1 to 1); blue: how fast, 1 for 50 m/s; alpha: clouds
//   uTexture3    the cloud layer: colour (rgb), cover (a), repeating every
//                10 km of sky

static const float kTileMetres = 10000.0;  // CloudLayer::kTileMetres
static const float kHeightMetres = 1500.0; // CloudLayer::kHeightMetres
static const float kFastestWind = 50.0;    // SkyComponent.cpp

// The clouds seen along `view`: their colour (rgb) and how much they cover
// (a), with `key` the sun or the moon.
float4 CloudsAt(float3 view, float3 key)
{
    if (uColor.a < 0.5 || view.y <= 0.0)
    {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    // Where the line of sight meets the layer, in repeats of the image. The
    // 0.1 keeps it finite at the horizon, where the layer bunches up as the
    // Earth curves away.
    const float2 drift = (uColor.rg * 2.0 - 1.0) * (uColor.b * kFastestWind / kTileMetres) * uTime;
    const float2 at = view.xz / (view.y + 0.1) * (kHeightMetres / kTileMetres) - drift;
    float4 cloud = uTexture3.Sample(uTexture3Sampler, at);
    // Thinning into the haze towards the horizon.
    cloud.a *= saturate(view.y * 5.0);
    // Thin cloud near the sun or the moon glows with the light it lets
    // through forwards.
    float near = saturate(dot(view, key));
    near *= near;
    near *= near;
    near *= near;
    near *= near;
    cloud.rgb *= 1.0 + near * (1.0 - cloud.a) * 2.0;
    return cloud;
}

float4 Shade(Fragment f)
{
    const float3 view = normalize(f.normal);
    const float4 cloud = CloudsAt(view, normalize(uParams));
    return float4(lerp(f.albedo.rgb, min(cloud.rgb, 1.0), cloud.a), 1.0);
}
