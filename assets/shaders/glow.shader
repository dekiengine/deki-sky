// A soft round light (deki-sky): its colour in the middle, clear at its rim.
// For a lamp's pool of light on the ground: put it on a flat Mesh whose UVs
// run 0 to 1 across it, with a Night Glow so it shows only in the dark.
//
// What the Mesh gives it:
//
//   uColor       the light's colour
//   uParams      x: how far out the light reaches, as a share of the mesh's
//                half width (0 takes 1); y: how sharply it falls off (0
//                takes 1.5)
//
// How much of it shows is the alpha of the Mesh's tint, which a Night Glow
// sets.

float4 Shade(Fragment f)
{
    const float reach = uParams.x > 0.0 ? uParams.x : 1.0;
    const float fall = uParams.y > 0.0 ? uParams.y : 1.5;
    const float away = length(f.uv - 0.5) * 2.0;
    return float4(uColor.rgb, pow(saturate(1.0 - away / reach), fall));
}
