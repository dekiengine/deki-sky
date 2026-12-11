# Changelog

Notable changes to `deki-sky`. Engine and editor changes are in the
[engine changelog](https://github.com/dekiengine/deki-engine/blob/master/CHANGELOG.md).

## Unreleased

### Changed
- Code moved off C idioms, with no change in behaviour: `[[maybe_unused]]` in
  place of `(void)x`, `()` in place of `(void)` in parameter lists, `a != b`
  in place of `!(a == b)`, `std::size` in place of `sizeof` division.

## 0.50.0

### Changed
- **Clouds are heaps**: the clouds' map is made of domes, a few large
  ones with smaller ones on them and smaller ones again on those, with
  clear sky between. It was soft noise cut at a level, which gave flat
  blots with threads between them. The kept map is made again once
  (`F:/clouds-<seed>-512-2.bin`).
- **Clouds have a lit side and a shaded base**: a heap's side turned to
  the sun is white, the side turned from it and its middle grey-blue, and
  low in the sky its top is lit and its base in shade. They were close
  to one white all over. Their edges are firmer and wear into round
  puffs. It costs what it did: three reads of the map where there is
  cloud, one where the sky is clear.
- **A painted night's clouds are as dark as the night**: under the
  Stylized look with Painted Clouds off they were lit as the eye's
  adjusting made them, white on a nearly black sky. They are a dark
  blue-grey now, with the moon's light on the edges turned to it.
- **The stars**: 1000 by default (400 before), most of them faint and a
  few bright, a third along the Milky Way. Each is kept as a direction,
  so turning them for the hour works out no angle: three times as many
  cost about what 400 did.

### Added
- **A glow round the moon** in the Stylized look's painted sky, wide and
  faint with a brighter middle, by the moon's phase; the painted night is
  a little lighter towards the horizon.
- **`CloudLayer::ExposureToShow`**, **`TilingDomes`** and the
  **`PaintedSky`** class (it replaces `PaintedSkyAt`): what does not
  depend on where one looks is worked out once.
- **Night Glow**, a component: shows its object's Mesh only in the dark.
  It fades in through the dusk and out at dawn by the scene's Time of
  Day (At Night and By Day, each 0 to 1), and by day a mesh at 0 is not
  drawn at all. For a lamp's pool of light, a window lit at night,
  fireflies. It works in the editor as the hour is dragged.
- **`shaders/glow.shader`**: a soft round glow in the Mesh's Shader Color,
  full in the middle of the mesh's uvs and clear at their edge (Shader
  Params X is how far it reaches, Y how fast it falls off). On a flat
  cone with a Night Glow it is the light a lamp throws on the ground.
- **`NightAt`** and Time of Day's **`Night()`**: how far into the night
  it is, 0 by day, rising through the dusk to 1 with the sun 14 degrees
  under the horizon. `Daylight::night` is the same number.
- **Night Light** (Time of Day): how many times the light of the night is
  drawn, on top of what the eye's adjusting gives it. A moonlit valley in
  the shadow of its mountains was 3 to 6% as bright as by day; 3 or 4 make
  it a night to walk and see by. It comes in with the dusk and changes
  nothing by day.
- **Fog**: Fog Distance, Fog Floor, Fog Height and Morning Fog lay a low
  fog over the ground in the haze's colour, thickest at its floor and
  round sunrise. Rain and snow thicken it.
- **The Stylized look warms greens and steps the light**: lit and shaded
  sides read apart with a soft step between, as painted.
- **Painted Clouds**, a setting of the Stylized look (on by default, as
  before): off, the clouds are lit as the other looks light them, soft,
  round and shaded, over the painted sky. Both cost the same to draw.
- **The clouds' map is kept**: made once, it is kept in the game's own
  files (`F:/clouds-<seed>-...bin`) and read back at the next start: on
  the RG40XX H 2 ms instead of half a second of every start.
- **Wind Change**: as in an open-world game, the wind keeps a way for
  about a minute and then turns to another over 15 seconds, at random
  within this many degrees of Wind Direction (180, the default: from any
  side), and blows harder or softer with it. The clouds and their shadows
  move along it, and grass and trees bend with it (deki-3d's `Wind3D`,
  which also carries how far the air near the ground has moved, for the
  gusts across them).

### Fixed
- **Cloud shadows no longer jump while the day runs fast**, and the
  clouds still form and fade with it: they change shape at a share of a
  fast day's pace (15%: about 11 times real time on the walk camera's L2)
  and drift at the day's pace as before. Their shadows are made more rows
  a frame as the shapes change faster, up to 64, so each map is finished
  before the clouds have moved on. Changing at the whole day's pace (72
  times) each new map showed another pattern: the shadows jumped every few
  frames, and once or twice more after the day slowed again.
- **Cirrus no longer swings across the sky**: its streaks lie along Wind
  Direction, as high up the wind keeps its way, and drift with the wind
  from a place of their own (the clouds' light texel 8; the light image is
  16 texels wide now). Laid along the wind, they turned about the far
  middle of the clouds' map as it turned, and jumped each time the drift
  started again across the map.
- **Cloud Seed**: each number gives a different sky (0 the clouds as they
  were), and the clouds' shadows with it; -1 picks a new one each time the
  game starts.
- **Clouds keep the day's pace**: the clouds and their shadows drift and
  change on one clock: real time, or the day's own at a 24-minute day's
  pace when the hour moves faster (Day Length, or a script running the day
  fast), so a time-lapse day sweeps them along with the sun. Their
  drift reaches the shaders in the clouds' light texels, so the sky and the
  shade on the ground no longer drift apart.
- **Look**: the Sky sets the look of the whole picture. Natural (the
  default): a brighter sun and deeper shadows than the air alone gives.
  Realistic: nothing added. Vivid: Natural with stronger colours and
  clearer air. Anime: strong colours, a deep sky, clear air, bright light
  and deep shadows. Cartoon: the strongest colours, hardly any haze, light
  all round. Each is how bright the sun is against the sky's light, which
  the Time of Day follows, how far the haze lets the eye see, and, for the
  last three, a colour grade every mesh is drawn through (deki-3d's
  `Grade3D`): about 0.95 M GPU cycles a frame on the RG40XX H, where the
  first two cost nothing.
- **Stylized, a look**: a painted sky instead of the air's: colours picked
  by hand for night, dusk, sunset, golden hour and day, a pale band at the
  horizon under a deep blue, and a soft glow round the sun; the sun a flat
  disk; the clouds two flat tones, lit and in shade, with a crisp outline
  and a bright rim towards the sun (`sky-clouds-painted.shader`, the Sky's
  Painted Cloud Shader). It always draws as Mobile, so it costs least.
  Its light is a painted game's too: much more light in the shade (1.3
  times the Ambient Strength) and a slightly softer sun, so faces turned
  from the sun keep their colour instead of going dark grey.
- **Rain, a cloud style**: a closed, flat grey deck, darker than Overcast
  and lighter than a Storm, for steady rain with no thunder in it.

### Fixed
- **A day run fast keeps its sky**: with the time of day changing every
  frame the sky's colours and the haze stood still until it stopped, as each
  frame started the sky's table over before it was done. One being worked
  out is now finished and shown first, and the newest started after it.

### Changed
- **Overcast costs what a storm does**: a deck more closed than open (0.5
  and up, Overcast's included) takes the short light a storm's deck had:
  the sky's light, less where thick, with no beam through it. Every pixel
  of such a sky has cloud, so the full light was paid over all of it: 11.1 M
  GPU cycles a frame to 9.3 M on the RG40XX H, the one sky that fell under
  60 frames a second. Half closed it still thins into the haze at the
  horizon; all but closed it reaches it, as before.

### Added
- **Light from the sky and the ground.** Time of Day lights the ambient
  Light by sky and ground: the sky's colour on what faces up, and on what
  faces down the light thrown back by the ground, in its new Ground Color.
- **Clouds dim the light.** Time of Day reads the scene's Sky: its clouds
  hold back the sun and the moon, and turn the sky's light grey. An
  overcast day is about as bright in the shade as a clear one, and its sun
  casts no shadows.
- **Cloud shadows**: soft shadows the clouds cast on the ground, drifting
  with the wind (Cloud Shadows, on by default, and Cloud Shadow Size). The
  Sky gives deki-3d a small map of them (128 x 128, made again a few rows a
  frame while the clouds change); each pixel reads it once. Off, the sun is
  dimmed all over instead.
- **Clouds change shape**: they form, grow and break up as they drift, and
  their shadows with them (Cloud Change).
- **Weather that changes**: set Cloud Style, Clouds or Lightning while the
  game runs and the sky turns to the new weather over Weather Change
  seconds, its light and shadows with it: a clear day into a thunderstorm.
- **Storm** cloud style, a dark, low thundercloud deck, and **Lightning**:
  flashes that light the clouds and, through the Time of Day, the scene.
- **Snow** cloud style and **Snow**: round, soft flakes drifting down round
  the camera, as hard as the Sky's Snow says, changing with the weather.
- **Wet ground and lying snow**: the Sky gives deki-3d how wet the ground is
  and how much snow lies on it, wetting and drying, settling and melting
  over time; lit meshes take it. The Time of Day's ground light brightens
  under snow.
- **Rain and snow hide the horizon**: they thicken the haze (things are
  half hidden up to six times nearer), the distance fades into the clouds'
  grey under a closed deck, and a closed deck reaches the horizon.
- **Rain**: streaks falling round the camera, as hard as the Sky's Rain
  says (it changes with the weather), slanted by its wind and lit by the
  scene's ambient light. A deki-3d overlay moved on the GPU
  (`shaders/rain.shader`).
- **Sky.** The sky from how air and haze scatter sunlight (Hillaire 2020),
  with the sun's and the moon's disks and stars that turn with the night. It
  is drawn behind the scene's other meshes, just inside the far plane, round
  the camera.
- **Three qualities.** Mobile colours the corners of a dome on the CPU, for a
  small handheld GPU; Medium reads a table of the sky once a pixel; High works
  the light out for every pixel on the GPU (`shaders/sky.shader`). Auto picks
  one for the platform, or takes its `DEKI_SKY_QUALITY` define.
- **Time of Day.** The hour, the length of a day, the day of the year, the
  latitude and which way north is move the sun and the moon. It lights the
  scene to match: the sun's Light by day and the moon's at night, warmer and
  weaker near the horizon, and the ambient Light in the sky's colour. The eye
  adjusts in the dark, up to Night Brightness.
- **A real moon**, as an option: its phases over 29.5 days, rising about 50
  minutes later each day, its light by the phase law, its disk lit as the
  sun lights it with earthshine on the dark part. The sky's tables now cover
  the whole way round, so the moon's glow is where the moon is.
- **Cloud styles**: Cumulus, Broken, Overcast (a closed grey deck) and
  Cirrus (thin wisps streaked along the wind), at the same cost.
- **Clouds**: a field of heaped cumulus over the sky dome, smaller and
  flatter towards the horizon, with cauliflower edges that change as they
  drift with the wind. Lit for each pixel towards the sun or the moon, in
  the sky's own light: white at noon, grey with gold edges at sunset, dark
  against the glow at dusk, grey by moonlight, with a silver lining
  towards the light. Three reads of one 512 x 512 map a pixel, at every
  quality (`shaders/sky-clouds.shader` for Mobile and Medium).
- **Haze**: far meshes fade into the sky's colour at the horizon (deki-3d's
  `Haze3D`), on the GPU, one blend a pixel.
- **Twinkling stars**, more near the horizon.
- **A softer bright sky**: past 80% the brightest channel eases under full and
  the colour leans to white, so a noon horizon is a pale blue, not cyan.
- **Japanese, Chinese and Korean** for the Inspector.
- **Built-in tables** of the Earth's air, worked out ahead of time, so a game
  spends no time and no RAM on them.
