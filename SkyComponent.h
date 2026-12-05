#pragma once

#include "CloudLayer.h"
#include "Daylight.h"
#include "DekiSkyAPI.h"
#include "SkyTable.h"

#include "deki-3d/Mesh3D.h"
#include "deki-3d/MeshSourceComponent.h"

#include "deki-rendering/ShaderAsset.h"

#include <deki/Vector.h>
#include <deki/assets/AssetRef.h>
#include <deki/providers/Buffer.h>
#include <deki/reflection/Property.h>

#include <cstdint>

namespace DekiSky
{

class TimeOfDayComponent;

/// How the sky is drawn.
enum class SkyQuality : uint8_t
{
    Auto = 0,    // the platform's DEKI_SKY_QUALITY, else High on a desktop and in the editor, Mobile elsewhere
    Mobile = 1,  // the sky's colours at the corners of a dome, worked out on the CPU: almost free to draw
    Medium = 2,  // a table of the sky worked out on the CPU, read once a pixel
    High = 3,    // the light through the air worked out for every pixel, on the GPU
};

/// The look of the day: how strong the colours are, how deep the shadows,
/// how much the air hides.
enum class SkyLook : uint8_t
{
    Natural = 0,    // a brighter sun and deeper shadows than the air alone gives; costs nothing to draw
    Realistic = 1,  // as the light and the air make it, nothing added: pale at a distance, soft shadows
    Anime = 2,      // strong colours, a deep blue sky, clear air, bright light and deep shadows
    Cartoon = 3,    // the strongest colours, hardly any haze, light all round with soft shadows
    Vivid = 4,      // Natural with stronger colours and clearer air
    Stylized = 5,   // a painted sky, a crisp sun, flat-shaded clouds, light and shade apart as painted, warm greens
};

/// What a look does to the picture and the light.
struct SkyLookSettings
{
    float saturation;  // Grade3D's
    float contrast;
    float haze;     // times as far as Haze Distance things are half hidden
    float sun;      // times the Time of Day's Sun Strength
    float ambient;  // times its Ambient Strength
    float yellowing;  // Grade3D's: how far greens turn towards yellow
    float lightStep;  // Grade3D's: 0 light falls off with the angle, 1 a soft step between lit and shade
};

/// `look`'s settings.
DEKI_SKY_API const SkyLookSettings& SettingsOf(SkyLook look);

DEKI_CATEGORY("3D")
DEKI_DISPLAY_NAME("Sky")
DEKI_DESCRIPTION("Draws the sky behind everything: the air lit by the sun and the moon, their disks and the stars. "
                 "The Mesh on the same object draws it. A Time of Day moves the sun; without one the sky follows "
                 "the scene's directional Light.")
class DEKI_SKY_API SkyComponent : public Deki3D::MeshSourceComponent
{
public:
    SkyComponent();
    ~SkyComponent() override;

    DEKI_TOOLTIP(
        "The look of the whole picture. Natural: a brighter sun and deeper shadows than the air alone "
        "gives. Realistic: nothing added, pale at a distance. Vivid: Natural with stronger colours and "
        "clearer air. Anime: strong colours, a deep sky, clear air and deep shadows. Cartoon: the strongest "
        "colours, hardly any haze and light all round. Stylized: a painted sky instead of the air's, a crisp sun "
        "and flat-shaded clouds, drawn as Mobile whatever the Quality; lit sides and shaded sides apart with a "
        "soft step between, as painted, and greens turned warm. The Time of Day's light follows it. "
        "Natural and Realistic cost nothing; the others colour every pixel on the GPU, about a twentieth of "
        "a frame on a small one.")
    DEKI_EXPORT
    SkyLook look = SkyLook::Natural;

    DEKI_TOOLTIP("How the sky is drawn. Mobile colours the corners of a dome and costs almost nothing to draw, for a "
                 "handheld. Medium reads a table of the sky for each pixel. High works the light through the air out "
                 "for each pixel on the GPU. Clouds add three image reads a pixel. Auto takes the platform's "
                 "DEKI_SKY_QUALITY define, else High on a desktop and Mobile on OpenGL ES and boards without a GPU.")
    DEKI_EXPORT
    SkyQuality quality = SkyQuality::Auto;

    DEKI_TOOLTIP("How big the sun's disk is, times its real size.")
    DEKI_RANGE(0, 10)
    DEKI_EXPORT
    float sunSize = 2.0f;

    DEKI_TOOLTIP("How big the moon's disk is, times its real size.")
    DEKI_RANGE(0, 10)
    DEKI_EXPORT
    float moonSize = 2.5f;

    DEKI_TOOLTIP("How many stars come out at night.")
    DEKI_RANGE(0, 4000)
    DEKI_EXPORT
    int32_t stars = 1000;

    DEKI_TOOLTIP("How far away, in metres, things are half hidden by the air, fading into the sky's colour at the "
                 "horizon, bluer by day, warmer towards a low sun, darker at night. 0 for none. Drawn on the GPU.")
    DEKI_RANGE(0, 100000)
    DEKI_EXPORT
    float hazeDistance = 1000.0f;

    DEKI_TOOLTIP("Low fog lying over the ground, in the haze's colour: how far away, in metres, things are half "
                 "hidden by it where it is thickest, at Fog Floor and below. Rain and snow thicken it. 0 for none. "
                 "Drawn on the GPU.")
    DEKI_RANGE(0, 100000)
    DEKI_EXPORT
    float fogDistance = 0.0f;

    DEKI_TOOLTIP("The height in the world, in metres, where the fog is thickest: the water's, for a fog lying on a "
                 "lake.")
    DEKI_EXPORT
    float fogFloor = 0.0f;

    DEKI_TOOLTIP("How far above Fog Floor, in metres, the fog thins to a third: low for a fog that lies in the "
                 "hollows, high for one that fills the valley.")
    DEKI_RANGE(1, 10000)
    DEKI_EXPORT
    float fogHeight = 20.0f;

    DEKI_TOOLTIP("How many times thicker the fog is round sunrise, as it lies after a cool night, thinning by mid "
                 "morning. 1: the same all day. Needs a Time of Day.")
    DEKI_RANGE(1, 10)
    DEKI_EXPORT
    float morningFog = 2.0f;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("How much of the sky the clouds cover: 0 a clear sky, 1 overcast. They are lit by the sun and the "
                 "moon, orange and pink at sunset, and pass in front of them. 0 draws no clouds and costs nothing.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float clouds = 0.35f;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("What kind of clouds: Cumulus, fair-weather heaps with clear sky between; Broken, wider, flatter, "
                 "greyer clumps; Overcast, a closed grey deck, lighter where the sun is behind it; Cirrus, thin high "
                 "wisps streaked along the wind; Storm, a dark, low thundercloud deck that lets little light through; "
                 "Snow, a soft, pale grey deck, as before and while it snows; Rain, a closed, flat grey deck, darker "
                 "than Overcast, for steady rain with no thunder. Clouds sets how much of the sky they cover.")
    DEKI_EXPORT
    CloudStyle cloudStyle = CloudStyle::Cumulus;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("With the Stylized look, the clouds flat-shaded, as painted. Off, they are lit as the other looks "
                 "light them: soft, round and shaded, over the painted sky. Both cost the same to draw.")
    DEKI_VISIBLE_WHEN(look, Stylized)
    DEKI_EXPORT
    bool paintedClouds = true;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("The clouds cast soft shadows on the ground, drifting with the wind: the sun's light is held back "
                 "under them. Off, the Time of Day dims the sun by how much they cover instead.")
    DEKI_EXPORT
    bool cloudShadows = true;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("About how wide a cloud's shadow is on the ground, in metres. Real clouds cast shadows hundreds of "
                 "metres wide; a small game world looks best with shadows a fraction of what the camera sees.")
    DEKI_RANGE(1, 10000)
    DEKI_VISIBLE_WHEN(cloudShadows, 1)
    DEKI_EXPORT
    float cloudShadowSize = 40.0f;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("How fast the wind moves the clouds and their shadows, in metres a second. Real clouds drift at 5 to "
                 "15.")
    DEKI_RANGE(0, 100)
    DEKI_EXPORT
    float cloudSpeed = 10.0f;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("Which clouds: each number gives a different sky, and their shadows with it. -1 picks a new one "
                 "each time the game starts.")
    DEKI_RANGE(-1, 1000000)
    DEKI_EXPORT
    int32_t cloudSeed = 0;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("How fast the clouds form, grow and break up as they drift, and their shadows with them: 0 keeps "
                 "their shapes, 1 changes them in about half a minute.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float cloudChange = 0.5f;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("How often lightning flashes in the clouds, lighting them and the scene: 0 never, 1 about every two "
                 "seconds. Only where there are clouds; a Storm sky suits it best.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float lightning = 0.0f;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("How hard it rains, 0 to 1, where the scene has a Rain: it falls as hard as this says, and changes "
                 "with the weather.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float rain = 0.0f;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("How hard it snows, 0 to 1, where the scene has a Snow: it falls as hard as this says, changes with "
                 "the weather, and settles white on what faces up. The Snow cloud style suits it.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float snow = 0.0f;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("How many seconds the sky takes to turn to a new Cloud Style, Clouds, Lightning, Rain or Snow while "
                 "the game runs: set them from a script and a clear day clouds over into a storm. 0 changes at once. "
                 "In the editor outside Play, changes show at once.")
    DEKI_RANGE(0, 600)
    DEKI_EXPORT
    float weatherChange = 20.0f;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("Which way the wind blows, in degrees round the vertical axis: 0 towards -Z, 90 towards +X. It "
                 "moves the clouds and their shadows, and grass and trees bend with it.")
    DEKI_RANGE(-180, 180)
    DEKI_EXPORT
    float windDirection = 30.0f;

    DEKI_GROUP("Clouds")
    DEKI_TOOLTIP("How far, in degrees, the wind may turn from Wind Direction. Every minute or so it turns to a new "
                 "way within this, at random, and blows harder or softer: 180 from any side, 0 a steady wind. The "
                 "clouds, their shadows, the grass and the trees follow it.")
    DEKI_RANGE(0, 180)
    DEKI_EXPORT
    float windChange = 180.0f;

    DEKI_GROUP("Shaders")
    DEKI_TOOLTIP("The shader the High sky draws with: this package's sky.shader, or one of your own made from it.")
    DEKI_EXPORT
    Deki::AssetRef<DekiRendering::ShaderAsset> highShader;

    DEKI_GROUP("Shaders")
    DEKI_TOOLTIP("The shader a Mobile or Medium sky with clouds draws with: this package's sky-clouds.shader, or "
                 "one of your own made from it.")
    DEKI_EXPORT
    Deki::AssetRef<DekiRendering::ShaderAsset> cloudShader;

    DEKI_GROUP("Shaders")
    DEKI_TOOLTIP("The shader the Stylized look's clouds draw with: this package's sky-clouds-painted.shader, or one "
                 "of your own made from it.")
    DEKI_EXPORT
    Deki::AssetRef<DekiRendering::ShaderAsset> paintedCloudShader;

    /// The quality this build draws with: Quality, or what Auto picks here;
    /// Mobile for the Stylized look.
    SkyQuality DrawnQuality() const;
    /// The Stylized look: a painted sky (PaintedSky.h), not the air's.
    bool Painted() const { return look == SkyLook::Stylized; }
    /// The clouds drawn flat-shaded, as painted (sky-clouds-painted.shader).
    bool PaintedClouds() const { return Painted() && paintedClouds; }

    const Deki3D::Mesh3D* ProvideMesh() override;
    /// The dome round the eye, just inside the camera's far plane.
    const Deki3D::Mesh3D* ProvideMeshSeen(const Deki3D::MeshView& view, float pixelsAcross) override;
    const Deki3D::Material3D* ProvideMaterials(uint16_t& outCount) override;
    /// Drawn after the scene's other meshes, so they hide its pixels before
    /// they are worked out.
    bool IsBackdrop() const override { return true; }
    /// The air's haze, in the sky's colours at the horizon.
    bool ProvideHaze(Deki3D::Haze3D& out) const override;
    bool ProvideCloudShade(Deki3D::CloudShade3D& out) const override;

    /// The clouds as the sky shows them now, part way to a new weather
    /// (Weather Change): their look, their cover and how often lightning
    /// flashes.
    CloudLayer::Look ShownLook() const;
    float ShownCover() const;
    float ShownLightning() const;
    float ShownRain() const;
    float ShownSnow() const;
    /// How wet the ground is and how much snow lies on it, 0 to 1: they
    /// follow the rain and the snow, wetting in tens of seconds, drying and
    /// melting slower.
    float GroundWet() const { return m_GroundWet; }
    float GroundSnow() const { return m_GroundSnow; }
    /// The ground's wetness and snow, for deki-3d's lit meshes.
    bool ProvideWeather(Deki3D::Weather3D& out) const override;
    /// The wind now (Wind Direction, turned and rising and falling by Wind
    /// Change over the clouds' clock), for grass and trees.
    bool ProvideWind(Deki3D::Wind3D& out) const override;
    bool ProvideGrade(Deki3D::Grade3D& out) const override;
    /// How much of the sun the clouds shown hold back, on average
    /// (CloudLayer::Shade).
    float CloudShade() const;
    /// How bright lightning is now, 0 to 1 (CloudLayer::Lightning).
    float Flash() const;

private:
    /// What the sky is drawn for this frame.
    struct Lighting
    {
        Deki::Vector3 sun;             // towards the sun, in the world
        Deki::Vector3 moon;            // towards the moon
        float moonShare = kMoonShare;  // the moon's light for its phase, a share of the sun's
        float starAngle = 0.0f;
        float latitude = 0.7f;  // radians
        float north = 0.0f;
        DaylightSettings settings;
    };

    /// Moves the clouds shown towards the Sky's Cloud Style, Clouds and
    /// Lightning, over Weather Change seconds while the game runs.
    void ChangeWeather();
    /// Wets and dries the ground, and gathers and melts its snow, by the
    /// rain and snow shown.
    void WeatherGround();

    /// Makes the shade the clouds cast when they change, and lays it under
    /// the clouds this frame, along `key` (towards the key light); none
    /// unless `shades`.
    void PlaceShade(bool shades, const Deki::Vector3& key, double shapeClock);
    /// The clouds' clock, in seconds: real time, or the Time of Day's own
    /// at a 24-minute day's pace when that runs faster. Moves on by the
    /// time since its last call, and m_ShapeClock by the real time, or by a
    /// share of the day's when that is more.
    double CloudSeconds();
    /// The wind at the clouds' clock `cloudClock`, and the clouds moved
    /// along it since the clock last moved them.
    void MoveWind(double cloudClock);

    /// The sun, the moon and the knobs: a Time of Day's, else the scene's
    /// directional Light as the sun.
    Lighting Look() const;
    /// Sets up the Mesh beside it to draw the sky as `drawn` asks, with
    /// clouds when `cloudy`; its shader reads the clouds' look or, at High,
    /// the moon.
    void SetUpMesh(SkyQuality drawn, bool cloudy, const Lighting& lighting);
    /// Points the materials at the textures `drawn` reads.
    void SetUpMaterials(SkyQuality drawn, bool cloudy);
    /// Works out the tables, and builds the mesh again when the sky or the eye
    /// moved enough to see.
    void Prepare(const Deki::Vector3& eye, float radius, float pixelsAtOne);
    /// Builds the mesh round `eye` (the object's own space), `radius` away.
    void Build(const Deki::Vector3& eye, float radius, float pixelsAtOne, const Lighting& lighting,
               const Daylight& light, const Deki::Vector3& key, SkyQuality drawn);
    /// The tables a High sky's shader reads, made once.
    bool MakeAirTextures();
    /// Where the stars are on the celestial sphere and how bright, made once.
    void MakeStars();

    Deki3D::Mesh3D m_Mesh;
    Deki3D::Material3D m_Materials[2];
    Deki3D::Submesh3D m_Parts[2];
    Deki::Buffer<Deki3D::VertexPNTC> m_Vertices;
    Deki::Buffer<uint16_t> m_Indices;

    SkyTable m_Corners;  // the dome's corners, and what the disks and stars are laid over
    SkyTable m_Table;    // a Medium sky's table, read a pixel at a time
    Deki3D::Texture3D m_TableTexture;
    Deki::Buffer<uint8_t> m_AirPixels;  // the transmittance table, then the multiple scattering table
    Deki3D::Texture3D m_Transmittance;
    Deki3D::Texture3D m_Multiple;
    CloudLayer m_Clouds;
    Deki3D::Texture3D m_CloudTexture;
    // The shade the clouds cast (CloudLayer::ShadeMap), made for that style
    // and cover, and where it lies this frame.
    Deki::Buffer<uint8_t> m_ShadePixels;
    Deki3D::Texture3D m_ShadeTexture;
    CloudLayer::Look m_ShadeLook;
    float m_ShadeCover = -1.0f;
    // The shade being made a few rows a frame while the clouds change, and
    // how far they had changed when it was begun.
    Deki::Buffer<uint8_t> m_ShadeNext;
    int m_ShadeRow = 0;
    float m_ShadePhase = 0.0f;
    CloudLayer::Look m_RowsLook;
    float m_RowsCover = 0.0f;
    // The weather shown, where it started from and what it is going to.
    struct Weather
    {
        CloudLayer::Look look;
        float cover = 0.0f;
        float lightning = 0.0f;
        float rain = 0.0f;
        float snow = 0.0f;
    };
    Weather m_Shown;
    Weather m_From;
    CloudStyle m_ToStyle = CloudStyle::Cumulus;
    float m_ToCover = -1.0f;
    float m_ToLightning = -1.0f;
    float m_ToRain = -1.0f;
    float m_ToSnow = -1.0f;
    // The colour of the clouds' underside, as drawn, and how much of the
    // horizon they close: what rain and snow fade the distance into.
    Deki::Vector3 m_DeckColour = Deki::Vector3(0.7f, 0.72f, 0.75f);
    float m_DeckCloses = 0.0f;
    float m_GroundWet = 0.0f;
    float m_GroundSnow = 0.0f;
    double m_GroundAt = -1.0;
    double m_WeatherStart = 0.0;
    double m_CloudClock = 0.0;
    // The clock the clouds change shape by: real time, or kShapeShare of the
    // clouds' clock when the day runs faster; and how many times faster than
    // real time it ran last frame, so their shadows are made in fewer frames
    // and keep up.
    double m_ShapeClock = 0.0;
    float m_ShapePace = 1.0f;
    // The clouds' map was made for this seed; Cloud Seed -1's pick for this run.
    uint32_t m_CloudSeed = 0;
    uint32_t m_RunSeed = 0;
    uint64_t m_CloudClockAtUs = 0;
    float m_CloudHour = -1.0f;
    // The wind now, round the vertical axis (radians, 0 towards -Z) and how
    // hard (0 to 1); how far it has moved the clouds, in repeats of their
    // map (x and z); and the clouds' clock when it last moved them.
    float m_WindAngle = 0.0f;
    float m_WindStrength = 1.0f;
    double m_MovedX = 0.0;
    double m_MovedZ = 0.0;
    double m_MovedAt = -1.0;  // the Time of Day's hour when the clouds' clock last moved
    // The same in the cirrus streaks' own place, 0 to 1 (CloudLayer::Light's
    // streakX and streakZ), and how far the air near the ground has moved,
    // in metres (Wind3D's movedX and movedZ).
    double m_StreakX = 0.0;
    double m_StreakZ = 0.0;
    double m_GroundX = 0.0;
    double m_GroundZ = 0.0;
    bool m_HasWeather = false;
    Deki3D::CloudShade3D m_Shade;
    uint8_t m_CloudLight[CloudLayer::kLightTexels * 4] = {};
    Deki3D::Texture3D m_CloudLightTexture;

    struct Star
    {
        // Where it is on the celestial sphere, as a direction: x towards
        // right ascension 0 on the equator, y towards 6 hours, z towards the
        // north pole.
        Deki::Vector3 place;
        Deki::Vector3 tint;
        float brightness;
        float rate;  // how fast it twinkles, in radians a second
    };
    Deki::Buffer<Star> m_Stars;

    // What the mesh was last built for.
    bool m_Built = false;
    Deki::Vector3 m_BuiltEye;
    float m_BuiltRadius = 0.0f;
    float m_BuiltPixels = 0.0f;
    // The haze's colours, from the sky at the horizon away from and towards
    // the key light, and the way to it, as last worked out.
    Deki::Vector3 m_HazeAway = Deki::Vector3(0.7f, 0.8f, 0.9f);
    Deki::Vector3 m_HazeToward = Deki::Vector3(0.9f, 0.85f, 0.8f);
    Deki::Vector3 m_HazeKey = Deki::Vector3(0.0f, 1.0f, 0.0f);

    Deki::Vector3 m_BuiltSun;
    Deki::Vector3 m_BuiltMoon;
    Deki::Vector3 m_BuiltKey;
    float m_BuiltMoonShare = -1.0f;
    uint32_t m_BuiltAtMs = 0;
    float m_BuiltNight = -1.0f;
    float m_BuiltStarAngle = 0.0f;
    float m_BuiltSunSize = -1.0f;
    float m_BuiltMoonSize = -1.0f;
    int32_t m_BuiltStars = -1;
    float m_BuiltExposure = 0.0f;
    Deki::Mat4 m_BuiltTurn;
    SkyQuality m_BuiltQuality = SkyQuality::Auto;
    bool m_BuiltPainted = false;
};

}  // namespace DekiSky
