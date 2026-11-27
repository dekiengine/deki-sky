# Changelog

Notable changes to `deki-sky`. Engine and editor changes are in the
[engine changelog](https://github.com/dekiengine/deki-engine/blob/master/CHANGELOG.md).

## Unreleased

### Added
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
- **Built-in tables** of the Earth's air, worked out ahead of time, so a game
  spends no time and no RAM on them.
