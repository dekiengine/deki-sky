# deki-sky

> **Experimental.** New and unreleased. Settings may change.

A sky and a time of day for the Deki engine. The sky is worked out from how
air and haze scatter sunlight, so it is blue at noon, orange and pink at
sunset, and dark blue under the moon at night. The Time of Day moves the sun
and lights the scene to match.

Part of [Deki Engine](https://github.com/dekiengine/deki-engine). Needs
[deki-3d](https://github.com/dekiengine/deki-3d), which draws the sky, and
[deki-rendering](https://github.com/dekiengine/deki-rendering) for the lights.

## Using it

1. Add an object with a **Mesh** and a **Sky**. The sky is drawn behind
   everything, just inside the camera's far plane, wherever the camera goes.
2. Add a **Time of Day** anywhere in the scene, a directional **Light** for the
   sun and an ambient **Light** for the sky's light.
3. Set the **Hour**. Press Play and the clock runs.

Without a Time of Day the sky follows the scene's directional Light, so you can
also point the sun by hand.

The Sky sets up the Mesh beside it: unlit, untinted, casting no shadows, and
with the High shader when it draws at High.

## Time of Day

| Setting | What it does |
|---|---|
| Hour | The time, 0 to 24. |
| Day Length | Real minutes a whole day takes while the game runs. 0 stops the clock. |
| Day Of Year | 1 to 365. Days are longer in summer. |
| Latitude | Degrees north of the equator; south is below 0. |
| North | Which way north is, in degrees round the vertical axis (0 is -Z). |
| Sun Light | The directional Light that is the sun by day and the moon by night. Empty takes the scene's first. |
| Ambient Light | The ambient Light that is the sky's light. Empty takes the scene's first. |
| Sun Strength, Ambient Strength | The two lights' intensity with the sun high. |
| Ground Color | The ground's colour: the light it throws back lights what faces down. |
| Night Brightness | How far the eye adjusts in the dark: at most this many times brighter. 1 keeps the night as dark as it is. |
| Night Light | How many times the light of the night is drawn, on top of that. 1 is the night as it is; 3 or 4 a night to walk and see by. The day is not changed. |
| Moon | Full: always full, opposite the sun. Real: its phases over 29.5 days. |
| Moon Age | With Real: the moon's age today at noon, in days since new moon (14.8 full). It grows with the clock. |

The sun's light gets weaker and warmer as it sinks, and the ambient light
takes the sky's colour. After sunset the same Light becomes the moon, so
shadows carry on at night.

The ambient Light lights by sky and ground: the sky's colour on what faces
up, and on what faces down the light the ground throws back, in Ground
Color. The scene's Sky's clouds hold back the sun and turn the sky's light
grey: an overcast day is about as bright in the shade as a clear one, a
storm much darker, and lightning lights the scene in flashes. The Time of
Day and the Sky never need each other; the Time of Day reads the Sky when
the scene has one.

With a Real moon it rises about 50 minutes later each day, a little above
or below the sun's path, and gives light by its phase: a half moon about a
tenth of a full one (the phase law). Around new moon the nights are dark and
the stars bright. Its disk shows its phase as the sun lights it, with a faint
earthshine on the dark part.

Code can ask a Time of Day for `SunDirection()` and `MoonDirection()`.

### Night Glow

Add a **Night Glow** to an object with a **Mesh** and the mesh shows only in
the dark: it fades in through the dusk (from the sun 4 degrees under the
horizon to 14) and out at dawn, by the scene's Time of Day. For a lamp's
pool of light, a window lit at night, fireflies. Without a Time of Day in
the scene it stays as By Day says.

| Setting | What it does |
|---|---|
| At Night | How much of the Mesh shows at night, 0 to 1. |
| By Day | How much of the Mesh shows by day, 0 to 1. At 0 it is not drawn at all by day. |

It sets the Mesh's Tint alpha, which deki-3d draws as how much of the mesh
shows. For the light a lamp throws on the ground, give a flat cone a little
above the ground the Unlit shading, no shadows and `shaders/glow.shader`:
a soft round glow in the Mesh's **Shader Color**, full in the middle of the
mesh's uvs and clear at their edge. Its **Shader Params** X is how far out
the glow reaches (1 when 0: to the edge), Y how fast it falls off (1.5 when
0). A game reads `TimeOfDayComponent::Night()` (0 by day, 1 at night) for
anything else that changes with the dark.

## Sky

| Setting | What it does |
|---|---|
| Look | The look of the whole picture: Natural (a brighter sun, deeper shadows), Realistic (nothing added), Vivid (Natural with stronger colours), Anime (strong colours, clear air, deep shadows), Cartoon (the strongest colours, hardly any haze, light all round) or Stylized (a painted sky, a flat sun and flat-shaded clouds, always drawn as Mobile). Natural and Realistic cost nothing to draw; the others colour every pixel. |
| Quality | Mobile, Medium, High or Auto (below). |
| Sun Size, Moon Size | The disks, times their real size. |
| Stars | How many stars come out at night (1000 by default). Most are faint and a few bright, a third of them lie along the Milky Way, and they turn with the night and twinkle, more near the horizon. |
| Haze Distance | How far away, in metres, things are half hidden by the air. 0 for none. |
| Clouds | How much of the sky the clouds cover, 0 to 1. 0 draws none and costs nothing. |
| Cloud Style | Cumulus, Broken, Overcast, Cirrus, Storm, Snow or Rain (a flat grey deck for steady rain with no thunder). |
| Painted Clouds | With the Stylized look, flat-shaded clouds, as painted (on by default). Off, they are lit as the other looks light them: soft, round and shaded. Both cost the same. |
| Cloud Speed, Wind Direction | How fast and which way the wind moves them and their shadows. |
| Wind Change | How far, in degrees, the wind may turn from Wind Direction: every minute or so it turns to a new way within this, at random, and blows harder or softer. 180 from any side, 0 a steady wind. The clouds, their shadows, the grass and the trees follow it; cirrus streaks keep lying along Wind Direction. |
| Cloud Change | How fast they form, grow and break up as they drift. 0 keeps their shapes. |
| Cloud Shadows, Cloud Shadow Size | Soft shadows the clouds cast on the ground, and about how wide one is, in metres. |
| Lightning | How often lightning flashes in the clouds, lighting them and the scene. |
| Rain | How hard it rains where the scene has a Rain (below). |
| Snow | How hard it snows where the scene has a Snow (below). |
| Weather Change | Seconds the sky takes to turn to a new Cloud Style, Clouds, Lightning, Rain or Snow while the game runs. |
| High Shader, Cloud Shader | The shaders it draws with: `shaders/sky.shader` (High) and `shaders/sky-clouds.shader` (Mobile and Medium with clouds), or your own copies. |

### Haze

Far meshes fade into the sky's colour at the horizon: blue by day, warmer
towards a low sun, dark at night, so mountains melt into the sky behind them.
The Sky gives deki-3d the haze; the GPU works it out at each corner of a mesh
and lays it over each pixel with one blend, custom shaders included.

### Clouds

A field of clouds laid over the sky dome, drifting with the wind, in one of
five styles: Cumulus (fair-weather heaps with clear sky between), Broken
(wider, flatter, greyer clumps), Overcast (a closed grey deck, lighter where
the sun is behind it), Cirrus (thin high wisps, streaked along the wind) and
Storm (a dark, low thundercloud deck that lets little light through).
They shrink and flatten towards the horizon, as clouds do, without the
streaks a flat layer smears there.

Their shape is made once: heaps of domes, a few large ones with smaller
ones on them and beside them and smaller ones again on those, as a cumulus
is a pile of rounded towers with clear sky between. It is stored as each
place's rank, so the cover is only a threshold. A finer read of the same map
wears the edges into round puffs and drifts a little slower than the clouds,
so the edges change as they go.

Each pixel is lit from one more read of the map, towards the sun's (or the
moon's) place on the dome: the side of a heap turned that way is in the
beam, the side turned from it and its middle are in its own shade, as a
hill's slopes are lit, with the silver lining looking towards the light. Low
in the sky a heap is seen from the side, so its top is bright and its base
grey. The sky and the ground light the rest, less under a heap. The light
is the sky's own and is tone mapped with it, so clouds are white at noon,
grey with gold and orange edges at sunset, dark against the glow at dusk
and grey by moonlight. Thin cloud lets the sky through. They pass in front
of the sun, the moon and the stars.

Under the Stylized look's painted sky the night is as dark as it is painted,
so its clouds are drawn to match: dark blue-grey, with the moon's light on
the edges turned to it, and the sky glows softly round the moon.

### Weather

Set Cloud Style, Clouds, Lightning, Rain and Snow from a script and the sky turns to
the new weather over Weather Change seconds: a clear day clouds over, darkens
and breaks into a thunderstorm, and clears again. The clouds' look, their
light, their shadows and the Time of Day's light all blend together. In the
editor outside Play an edit shows at once.

```cpp
sky->cloudStyle = DekiSky::CloudStyle::Storm;
sky->clouds = 0.85f;
sky->lightning = 1.0f;
sky->rain = 1.0f;  // the next Weather Change seconds bring the storm in
```

Lightning flashes inside the clouds, lighting them and, through the Time of
Day, the whole scene, a flicker or two at a time.

### Rain

Add an object with a **Mesh** and a **Rain**. Thin streaks fall through a box
round the camera that repeats wherever it goes, so the drops stay where they
are in the world as it moves. The Sky's Rain says how hard it rains and
changes with the weather; its Wind Direction slants the rain (Slant). The
drops are lit by the scene's ambient light: dark under a storm, bright in
its lightning. The GPU moves every drop, drawn over everything, the sky
too; the CPU makes the mesh once. On the RG40XX H 1500 drops keep a storm
at 60 fps. A board drawing in software draws no rain.

| Setting | What it does |
|---|---|
| Rain | How hard it rains when the scene has no Sky. |
| Drops | How many drops fall at the heaviest rain. |
| Area | How wide the box of rain round the camera is, in metres. |
| Fall Speed | Metres a second; real rain falls at about 9. |
| Slant | How far the Sky's wind blows it sideways. |
| Opacity | How much of what is behind a drop it hides. |

### Snow

Add an object with a **Mesh** and a **Snow**: flakes drifting down round the
camera, each its own size, round and soft, swaying as they fall, as hard as
the Sky's Snow says. Its settings are Rain's (Flakes for Drops); flakes fall
at about 1 m/s.

### Wet ground and lying snow

While it rains the ground gets wet, in about 15 seconds, and dries over a
minute and a half once it stops; while it snows, snow settles over about a
minute and melts slower still. The Sky gives deki-3d how wet the ground is
and how much snow lies, and every lit mesh on the GPU takes it, the terrain
included, without knowing about the Sky: wet surfaces are darker with a
sheen of the sky at a grazing angle, and snow whitens what faces up, the
flatter the sooner, its edge following the ground's grain. On the RG40XX H
a storm over wet ground and a snowfall both stay at 60 fps. The Time of Day sees the snow too: the ground throws back more
light.

### Cloud shadows

The clouds cast soft shadows on the ground that drift with the wind and
change with the clouds. The Sky gives deki-3d a small map of them (128 x
128), laid flat over the world, and each lit pixel reads it once; deki-3d
holds back the directional lights by it, so any mesh, the terrain's
included, is shaded without knowing about the Sky. Real clouds cast shadows
hundreds of metres wide; Cloud Shadow Size scales them to the game's world.
With Cloud Shadows off the Time of Day dims the sun all over instead.

### Quality

| Quality | How | Cost |
|---|---|---|
| Mobile | The sky's colour at the corners of a dome, worked out on the CPU. The GPU only blends corner colours. | Made for a one-core GPU. On the Anbernic RG40XX H (Mali-G31, 640x480) it adds about 0.1 million GPU cycles a frame, about 0.15 ms; the terrain scene stays at 60 fps. |
| Medium | A 64 x 32 table of the sky, worked out on the CPU, read once a pixel. | The same on the RG40XX H: within its measuring noise of Mobile. |
| High | The light through the air worked out for every pixel on the GPU, from two small tables. | A desktop GPU's work. On the RG40XX H it adds about 39 million cycles a frame, 60 ms: 18 fps. |

**Auto** takes the platform's `DEKI_SKY_QUALITY` define when it has one
(`"defines": ["DEKI_SKY_QUALITY=Mobile"]` in a platform file), else High in the
editor and on desktop OpenGL, and Mobile on OpenGL ES and boards without a GPU.

Every level draws the sun and the moon as small disks and the stars as tiny
squares, so they look the same everywhere. When the sky changes (the sun
moves, the eye adjusts) the CPU works out the new sky a few rows a frame,
about 1.5 ms at most, and shows it when it is done.

Clouds and haze cost the same at every level. On the RG40XX H, in the
terrain scene at sunset with a third of the sky covered, the haze adds about
0.14 million GPU cycles a frame and the clouds about 1 million (under 2 ms
together); the scene stays at 60 fps. Most of the clouds' cost is the work a
pixel of clear sky still does to find it is clear: only pixels with cloud
are lit. Clouds at 0 cost nothing.

A board drawing in software draws Mobile, with flat colour on each triangle.

## How it works

The model is Hillaire's (EGSR 2020, "A Scalable and Production Ready Sky and
Atmosphere Rendering Technique"): air scatters blue light the most (Rayleigh),
haze glows round the sun (Mie), ozone takes a little orange out, and light
scattered more than once comes from a small table. Lengths are the Earth's.

Two tables are built from that maths ahead of time and live in the package
(`AtmosphereTables.inl`): how much light is left after crossing the air
from any height at any angle, and the light scattered more than once. They
cost a game no start-up time and no RAM. After changing the maths, write them
again by running the tests with `DEKI_SKY_WRITE_TABLES` set to the file.

The sky is drawn after the scene's other meshes (deki-3d draws a mesh source
that says it is a backdrop last in its batch), so a GPU skips the sky's pixels
the ground and trees hide. Nothing in it throws pixels away, so a tiled GPU
keeps hiding pixels it does not need.

## Tests

`tests/` holds the sun's and the moon's paths, the air, the day's light, the
sky's tables, the painted night and the clouds. The editor builds them as
`DekiSkyTests`.
