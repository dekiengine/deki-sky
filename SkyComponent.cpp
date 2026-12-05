#include "SkyComponent.h"

#include "Atmosphere.h"
#include "PaintedSky.h"
#include "SkyGrid.h"
#include "SunPath.h"
#include "TimeOfDayComponent.h"

#include "deki-3d/Math3D.h"
#include "deki-3d/Mesh3DBackend.h"  // NextRevision
#include "deki-3d/Mesh3DSettings.h"
#include "deki-3d/MeshComponent.h"

#include "deki-rendering/RenderingFeatures.h"
#ifdef DEKI_FEATURE_LIGHTS
#include "deki-rendering/Light.h"
#endif
#if defined(DEKI_CAPABILITY_OPENGL) && !defined(DEKI_EDITOR)
#include "deki-rendering/GLApi.h"
#endif

#include <deki/Engine.h>
#include <deki/LogSystem.h>
#include <deki/Object.h>
#include <deki/Scene.h>
#include <deki/Time.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace DekiSky
{
namespace
{
// The dome's corners: the corner table's columns (across -1 to 1) and rows,
// one corner an entry.
constexpr int kCornerColumns = 33;
constexpr int kCornerRows = 25;
constexpr int kDomeColumns = kCornerColumns - 1;
// A Medium sky's table, read a pixel at a time.
constexpr int kTableWidth = 64;
constexpr int kTableWidthShift = 6;
constexpr int kTableHeight = 32;
constexpr int kTableHeightShift = 5;
// Samples along each line of sight in the tables.
constexpr int kSteps = 16;
// How long a frame may spend working out a table, after the first.
constexpr uint64_t kWorkPerFrameUs = 1500;

// The dome's share of the distance to the far plane: inside it wherever the
// eye moves before the dome follows.
constexpr float kDomeShare = 0.9f;
// The disks and stars lie a little inside the dome, in front of it even in
// the middle of its largest flat faces.
constexpr float kInside = 0.95f;
// Half the real disks' widths, in radians.
constexpr float kSunHalfAngle = 0.004654f;
constexpr float kMoonHalfAngle = 0.0045f;
constexpr int kSunCorners = 12;
// The moon's disk: rings of corners, enough to show its phase.
constexpr int kMoonRings = 4;
constexpr int kMoonCorners = 16;
// A painted sky's clouds, in the sky's light alone: this many times as
// bright as the sky overhead, and this much more, as they show.
constexpr float kPaintedCloudLift = 2.2f;
constexpr float kPaintedCloudFloor = 0.05f;
// The colour of moonlight on a painted sky's clouds, as bright as white.
const Deki::Vector3 kPaintedMoonlight(0.72f, 1.0f, 1.85f);
// How often twinkling stars change, in milliseconds.
constexpr uint32_t kTwinkleMs = 120;
// How bright the sun's disk is drawn, through the air.
constexpr float kSunDisk = 8.0f;
// The High shader's exposure, in 16 bits of two corner colour channels:
// log2 of it from kLowestStop to kLowestStop + kStops.
constexpr float kLowestStop = -8.0f;
constexpr float kStops = 32.0f;
// A disk's or a star's corners say so in v, which a dome corner never
// reaches (it holds the sun's elevation): the High shader draws them in
// their own colour.
constexpr float kOwnColour = 10.0f;
// The fastest wind the clouds' shader is told of, in metres a second.
constexpr float kFastestWind = 100.0f;

uint32_t Pack(const Deki::Vector3& c, uint8_t alpha = 255)
{
    const auto one = [](float v)
    { return static_cast<uint32_t>(std::lround(std::min(std::max(v, 0.0f), 1.0f) * 255.0f)); };
    return one(c.x) | one(c.y) << 8 | one(c.z) << 16 | static_cast<uint32_t>(alpha) << 24;
}

/// The object's turn in the world, as a matrix: its rotation, nothing else.
Deki::Mat4 TurnOf(const Deki::Object* object)
{
#ifdef DEKI_TRANSFORM_3D
    return Deki3D::Mul(
        Deki3D::RotateZ(object->GetWorldRotation()),
        Deki3D::Mul(Deki3D::RotateY(object->GetWorldRotationY()), Deki3D::RotateX(object->GetWorldRotationX())));
#else
    return Deki3D::RotateZ(object->GetWorldRotation());
#endif
}

/// A world direction in the object's own space, turned back by `turn`.
Deki::Vector3 Unturn(const Deki::Mat4& turn, const Deki::Vector3& v)
{
    return Deki::Vector3(turn.m[0][0] * v.x + turn.m[0][1] * v.y + turn.m[0][2] * v.z,
                         turn.m[1][0] * v.x + turn.m[1][1] * v.y + turn.m[1][2] * v.z,
                         turn.m[2][0] * v.x + turn.m[2][1] * v.y + turn.m[2][2] * v.z);
}

/// How far from `eye` the far plane of `toClip` is, straight ahead; 0 when
/// it has none (an orthographic view).
float FarPlaneFrom(const Deki::Mat4& toClip, const Deki::Vector3& eye)
{
    // Clip w grows with the distance ahead, so its gradient points ahead;
    // the far plane is where clip z reaches w.
    const Deki::Vector3 wGrows(toClip.m[0][3], toClip.m[1][3], toClip.m[2][3]);
    const Deki::Vector3 zGrows(toClip.m[0][2], toClip.m[1][2], toClip.m[2][2]);
    const float wRate = wGrows.Length();
    if (wRate < 1e-12f)
    {
        return 0.0f;
    }
    const Deki::Vector3 ahead = wGrows / wRate;
    const float wHere = wGrows.Dot(eye) + toClip.m[3][3];
    const float zHere = zGrows.Dot(eye) + toClip.m[3][2];
    const float closing = zGrows.Dot(ahead) - wRate;
    if (std::fabs(closing) < 1e-12f)
    {
        return 0.0f;
    }
    const float distance = (wHere - zHere) / closing;
    return distance > 0.0f ? distance : 0.0f;
}

/// Two directions square to `d` and to each other.
void Across(const Deki::Vector3& d, Deki::Vector3& a, Deki::Vector3& b)
{
    const Deki::Vector3 other =
        std::fabs(d.y) < 0.9f ? Deki::Vector3(0.0f, 1.0f, 0.0f) : Deki::Vector3(1.0f, 0.0f, 0.0f);
    a = Deki::Vector3(d.y * other.z - d.z * other.y, d.z * other.x - d.x * other.z, d.x * other.y - d.y * other.x)
            .Normalized();
    b = Deki::Vector3(d.y * a.z - d.z * a.y, d.z * a.x - d.x * a.z, d.x * a.y - d.y * a.x);
}

/// A number from 0 to 1 that `seed` always gives.
float Hash(uint32_t seed)
{
    seed ^= seed >> 16;
    seed *= 0x7feb352dU;
    seed ^= seed >> 15;
    seed *= 0x846ca68bU;
    seed ^= seed >> 16;
    return static_cast<float>(seed & 0xFFFFFF) / 16777215.0f;
}

const TimeOfDayComponent* FindTime(const Deki::Object* object)
{
    if (!object)
    {
        return nullptr;
    }
    if (const TimeOfDayComponent* time = object->GetComponent<TimeOfDayComponent>())
    {
        return time;
    }
    for (const Deki::Object* child : object->GetChildren())
    {
        if (const TimeOfDayComponent* time = FindTime(child))
        {
            return time;
        }
    }
    return nullptr;
}

/// The Time of Day a Sky follows: its own object's first, else the scene's
/// first.
const TimeOfDayComponent* TimeOf(const Deki::Object* owner)
{
    if (const TimeOfDayComponent* time = FindTime(owner))
    {
        return time;
    }
    const Deki::Scene* scene = owner ? owner->GetOwnerScene() : nullptr;
    if (scene)
    {
        for (const Deki::Object* root : scene->GetObjects())
        {
            if (const TimeOfDayComponent* time = FindTime(root))
            {
                return time;
            }
        }
    }
    return nullptr;
}

template <typename T>
const T* FindInScene(const Deki::Object* anyObject)
{
    const Deki::Scene* scene = anyObject ? anyObject->GetOwnerScene() : nullptr;
    if (!scene)
    {
        return nullptr;
    }
    struct Search
    {
        static const T* In(const Deki::Object* object)
        {
            if (const T* found = object->GetComponent<T>())
            {
                return found;
            }
            for (const Deki::Object* child : object->GetChildren())
            {
                if (const T* found = In(child))
                {
                    return found;
                }
            }
            return nullptr;
        }
    };
    for (const Deki::Object* root : scene->GetObjects())
    {
        if (const T* found = Search::In(root))
        {
            return found;
        }
    }
    return nullptr;
}

/// Whether the meshes are drawn on the GPU, where a shader can draw the sky.
bool OnGpu(const Deki::Object* owner)
{
#ifdef DEKI_CAPABILITY_OPENGL
    const Deki3D::Mesh3DSettings* settings = FindInScene<Deki3D::Mesh3DSettings>(owner);
    return !settings || settings->renderer != Deki3D::Mesh3DRenderer::Software;
#else
    (void)owner;
    return false;
#endif
}

void SetTexture(Deki3D::Texture3D& texture, const uint8_t* pixels, int width, int widthShift, int height,
                int heightShift, Deki::TextureFilter filter)
{
    texture.pixels = pixels;
    texture.format = Deki3D::TexelFormat::RGBA8888;
    texture.width = static_cast<uint16_t>(width);
    texture.height = static_cast<uint16_t>(height);
    texture.widthShift = static_cast<uint8_t>(widthShift);
    texture.heightShift = static_cast<uint8_t>(heightShift);
    texture.filter = filter;
    texture.revision = Deki3D::NextRevision();
}

// How long the wind keeps a way, and how long it takes to turn to the next,
// in seconds of the clouds' clock.
constexpr double kWindHold = 75.0;
constexpr double kWindTurn = 15.0;

// A byte of 0 to 1, as uColor carries it.
uint8_t UnitByte(float v)
{
    return static_cast<uint8_t>(std::lround(std::min(std::max(v, 0.0f), 1.0f) * 255.0f));
}

// The way cirrus streaks lie, a unit x and z, as the cloud shaders work it
// out from uColor's red and green: Wind Direction, to a byte each.
void StreakWay(float windDirection, float& x, float& z)
{
    const float angle = windDirection * kDegrees;
    x = UnitByte(std::sin(angle) * 0.5f + 0.5f) / 255.0f * 2.0f - 1.0f + 1e-4f;
    z = UnitByte(-std::cos(angle) * 0.5f + 0.5f) / 255.0f * 2.0f - 1.0f;
    const float length = std::sqrt(x * x + z * z);
    x /= length;
    z /= length;
}

// `v` brought into 0 to `range`.
double Wrap(double v, double range)
{
    return v - std::floor(v / range) * range;
}

}  // namespace

SkyComponent::SkyComponent()
{
    // This package's sky.shader (its GUID comes from its path in the package).
    highShader.guid = "46d0e9f3-8351-5cef-3595-79fa1a8d3b1b";
    // And its sky-clouds.shader.
    cloudShader.guid = "d1cf1e89-de1f-5925-3672-1fed19361d92";
    // And its sky-clouds-painted.shader, for the Stylized look.
    paintedCloudShader.guid = "926f0f68-16aa-8ba8-f2a3-3b1d4e543dfd";
    m_Mesh.layout = Deki3D::LayoutPNTC();
    m_Mesh.indexBytes = 2;
    m_Mesh.submeshes = m_Parts;
    m_Mesh.submeshCount = 2;
    m_Parts[0].materialIndex = 0;
    m_Parts[1].materialIndex = 1;
    for (Deki3D::Material3D& material : m_Materials)
    {
        material.shading = Deki3D::ShadingModel::Unlit;
        // Seen from inside: every face shows.
        material.doubleSided = true;
        // The sky is what the haze fades to.
        material.hazed = false;
    }
}

SkyComponent::~SkyComponent() = default;

SkyQuality SkyComponent::DrawnQuality() const
{
    // A painted sky's colours change slowly over the dome: its corners are
    // enough.
    if (Painted())
    {
        return SkyQuality::Mobile;
    }
    if (quality != SkyQuality::Auto)
    {
        return quality;
    }
#if defined(DEKI_SKY_QUALITY)
    // A platform names its own, in its platform file: "DEKI_SKY_QUALITY=Mobile".
    return SkyQuality::DEKI_SKY_QUALITY;
#elif defined(DEKI_EDITOR)
    return SkyQuality::High;
#elif defined(DEKI_CAPABILITY_OPENGL)
    // OpenGL ES runs on phones and handhelds, desktop OpenGL on desktops.
    static const bool s_Small = []()
    {
        const std::shared_ptr<DekiGL::GLContext> context = DekiGL::SharedContext();
        return !context || context->IsES();
    }();
    return s_Small ? SkyQuality::Mobile : SkyQuality::High;
#else
    return SkyQuality::Mobile;
#endif
}

SkyComponent::Lighting SkyComponent::Look() const
{
    Lighting lighting;
    const Deki::Scene* scene = GetOwner() ? GetOwner()->GetOwnerScene() : nullptr;
    const TimeOfDayComponent* time = TimeOf(GetOwner());
    if (time)
    {
        lighting.sun = time->SunDirection();
        lighting.moon = time->MoonDirection();
        lighting.starAngle = time->StarAngle();
        lighting.latitude = time->latitude * kDegrees;
        lighting.north = time->north * kDegrees;
        lighting.settings = time->Settings();
        lighting.moonShare = kMoonShare * lighting.settings.moonBrightness;
        return lighting;
    }
    // No clock: the sun is where the scene's directional Light shines from.
    lighting.sun = Deki::Vector3(0.0f, 0.70710678f, -0.70710678f);
#ifdef DEKI_FEATURE_LIGHTS
    static std::vector<const DekiRendering::Light*> s_Found;
    DekiRendering::Light::InScene(scene, s_Found);
    for (const DekiRendering::Light* light : s_Found)
    {
        if (light->type == DekiRendering::LightType::Directional)
        {
            const float yaw = light->yaw * kDegrees;
            const float pitch = light->pitch * kDegrees;
            lighting.sun =
                Deki::Vector3(-std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
            break;
        }
    }
#endif
    lighting.moon = lighting.sun * -1.0f;
    return lighting;
}

void SkyComponent::ChangeWeather()
{
    const double now = static_cast<double>(Deki::Time::GetTimeUs()) / 1e6;
    const float cover = std::min(std::max(clouds, 0.0f), 1.0f);
    const float often = std::min(std::max(lightning, 0.0f), 1.0f);
    const float pours = std::min(std::max(rain, 0.0f), 1.0f);
    const float flurries = std::min(std::max(snow, 0.0f), 1.0f);
    // In the editor outside Play, an edit shows at once.
    const bool gradual = weatherChange > 0.0f && Deki::Engine::IsRuntimeMode();
    if (!m_HasWeather || !gradual)
    {
        m_Shown = Weather{ CloudLayer::StyleLook(cloudStyle), cover, often, pours, flurries };
        m_From = m_Shown;
        m_ToStyle = cloudStyle;
        m_ToCover = cover;
        m_ToLightning = often;
        m_ToRain = pours;
        m_ToSnow = flurries;
        m_HasWeather = true;
        return;
    }
    if (cloudStyle != m_ToStyle || cover != m_ToCover || often != m_ToLightning || pours != m_ToRain ||
        flurries != m_ToSnow)
    {
        // From wherever it has got to.
        m_From = m_Shown;
        m_ToStyle = cloudStyle;
        m_ToCover = cover;
        m_ToLightning = often;
        m_ToRain = pours;
        m_ToSnow = flurries;
        m_WeatherStart = now;
    }
    const float t = static_cast<float>(std::min(std::max((now - m_WeatherStart) / weatherChange, 0.0), 1.0));
    const float eased = t * t * (3.0f - 2.0f * t);
    m_Shown.look = CloudLayer::Mix(m_From.look, CloudLayer::StyleLook(m_ToStyle), eased);
    // Exactly the new weather once there.
    m_Shown.cover = m_From.cover * (1.0f - eased) + m_ToCover * eased;
    m_Shown.lightning = m_From.lightning * (1.0f - eased) + m_ToLightning * eased;
    m_Shown.rain = m_From.rain * (1.0f - eased) + m_ToRain * eased;
    m_Shown.snow = m_From.snow * (1.0f - eased) + m_ToSnow * eased;
    if (t < 1.0f)
    {
        Deki::Time::NoteTimeDrivenFrame();
    }
}

CloudLayer::Look SkyComponent::ShownLook() const
{
    // Thinned towards a clear sky, so a deck opens rather than vanishing.
    return CloudLayer::Thinned(m_HasWeather ? m_Shown.look : CloudLayer::StyleLook(cloudStyle), ShownCover());
}

float SkyComponent::ShownCover() const
{
    return m_HasWeather ? m_Shown.cover : std::min(std::max(clouds, 0.0f), 1.0f);
}

float SkyComponent::ShownLightning() const
{
    return m_HasWeather ? m_Shown.lightning : std::min(std::max(lightning, 0.0f), 1.0f);
}

float SkyComponent::ShownSnow() const
{
    return m_HasWeather ? m_Shown.snow : std::min(std::max(snow, 0.0f), 1.0f);
}

void SkyComponent::WeatherGround()
{
    // Soaked by a moderate rain, covered by a moderate snow.
    const float wetTo = std::min(ShownRain() * 2.0f, 1.0f);
    const float snowTo = std::min(ShownSnow() * 1.5f, 1.0f);
    const double now = static_cast<double>(Deki::Time::GetTimeUs()) / 1e6;
    // In the editor outside Play, and at the start, as the weather says now.
    if (!Deki::Engine::IsRuntimeMode() || m_GroundAt < 0.0)
    {
        m_GroundWet = wetTo;
        m_GroundSnow = snowTo;
        m_GroundAt = now;
        return;
    }
    const float seconds = static_cast<float>(std::min(std::max(now - m_GroundAt, 0.0), 1.0));
    m_GroundAt = now;
    // Seconds to get most of the way: rain wets fast and the ground dries
    // slowly; snow settles in about a minute and melts slower still.
    constexpr float kWetting = 15.0f;
    constexpr float kDrying = 90.0f;
    constexpr float kSettling = 40.0f;
    constexpr float kMelting = 150.0f;
    const auto towards = [seconds](float& value, float to, float up, float down)
    {
        const float rate = to > value ? 1.0f / up : 1.0f / down;
        value += (to - value) * std::min(seconds * rate * 3.0f, 1.0f);
        if (std::fabs(to - value) < 0.002f)
        {
            value = to;
        }
    };
    const float wetBefore = m_GroundWet;
    const float snowBefore = m_GroundSnow;
    towards(m_GroundWet, wetTo, kWetting, kDrying);
    towards(m_GroundSnow, snowTo, kSettling, kMelting);
    if (m_GroundWet != wetBefore || m_GroundSnow != snowBefore)
    {
        Deki::Time::NoteTimeDrivenFrame();
    }
}

const SkyLookSettings& SettingsOf(SkyLook look)
{
    //                                       colour contrast haze  sun   ambient yellow step
    static const SkyLookSettings kLooks[] = {
        { 1.0f, 1.0f, 1.0f, 1.3f, 0.6f, 0.0f, 0.0f },      // Natural
        { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f },      // Realistic
        { 1.45f, 1.18f, 1.6f, 1.25f, 0.62f, 0.0f, 0.0f },  // Anime
        { 1.6f, 1.05f, 3.0f, 1.1f, 0.95f, 0.0f, 0.0f },    // Cartoon
        { 1.25f, 1.1f, 1.2f, 1.2f, 0.7f, 0.0f, 0.0f },     // Vivid
        { 1.0f, 1.08f, 1.8f, 1.05f, 1.05f, 0.12f, 0.7f },  // Stylized
    };
    const size_t index = static_cast<size_t>(look);
    return kLooks[index < sizeof(kLooks) / sizeof(kLooks[0]) ? index : 0];
}

bool SkyComponent::ProvideGrade(Deki3D::Grade3D& out) const
{
    const SkyLookSettings& settings = SettingsOf(look);
    out.saturation = settings.saturation;
    out.contrast = settings.contrast;
    out.yellowing = settings.yellowing;
    out.lightStep = settings.lightStep;
    return !out.Neutral() || out.lightStep > 0.0f;
}

bool SkyComponent::ProvideWeather(Deki3D::Weather3D& out) const
{
    if (m_GroundWet <= 0.0f && m_GroundSnow <= 0.0f)
    {
        return false;
    }
    out.wet = m_GroundWet;
    out.snow = m_GroundSnow;
    return true;
}

float SkyComponent::ShownRain() const
{
    return m_HasWeather ? m_Shown.rain : std::min(std::max(rain, 0.0f), 1.0f);
}

float SkyComponent::CloudShade() const
{
    return CloudLayer::Shade(ShownLook(), ShownCover());
}

float SkyComponent::Flash() const
{
    // Lightning needs cloud to flash in.
    const float often = ShownLightning() * std::min(ShownCover() * 2.0f, 1.0f);
    return CloudLayer::Lightning(static_cast<double>(Deki::Time::GetTimeUs()) / 1e6, often);
}

double SkyComponent::CloudSeconds()
{
    // The clouds keep the day's pace, however the hour is moved on (the
    // clock's Day Length, or a script running the day fast): each frame they
    // move on by the real time, or by the day's time a 60th of it (a
    // 24-minute day's pace) when that is more, so a day run fast sweeps
    // them and their shadows along with the sun. They change shape
    // (m_ShapeClock) by the real time, or by kShapeShare of the day's when
    // that is more: a day run fast shows clouds forming and breaking up as
    // in a time-lapse, a share only, so they do not boil. A long pause (a
    // breakpoint, a hitch) counts as a second; an hour set back, as no time.
    const uint64_t now = Deki::Time::GetTimeUs();
    const double real = m_CloudClockAtUs != 0 ? static_cast<double>(now - m_CloudClockAtUs) / 1e6 : 0.0;
    m_CloudClockAtUs = now;
    constexpr double kUsualPace = 86400.0 / (24.0 * 60.0);  // the day's seconds a real one in a 24-minute day
    double dayTime = 0.0;
    if (const TimeOfDayComponent* time = TimeOf(GetOwner()))
    {
        if (m_CloudHour >= 0.0f)
        {
            float moved = time->hour - m_CloudHour;
            if (moved < -12.0f)
            {
                moved += 24.0f;  // past midnight
            }
            dayTime = std::max(static_cast<double>(moved), 0.0) * 3600.0 / kUsualPace;
        }
        m_CloudHour = time->hour;
    }
    constexpr double kShapeShare = 0.15;
    const double ran = std::min(real, 1.0);
    const double day = std::min(dayTime, 600.0);
    m_CloudClock += std::max(ran, day);
    const double shaped = std::max(ran, day * kShapeShare);
    m_ShapeClock += shaped;
    m_ShapePace = ran > 1e-4 ? static_cast<float>(std::min(shaped / ran, 64.0)) : 1.0f;
    return m_CloudClock;
}

void SkyComponent::MoveWind(double cloudClock)
{
    // As in an open-world game, the wind keeps a way for a while (kWindHold)
    // and then turns to another over some seconds (kWindTurn): any way
    // within Wind Change of Wind Direction, at random, and harder or softer
    // with it. With Wind Change at 180 it can come from any side. (Swaying
    // a little either side of Wind Direction, it looked like a wind that
    // always blew the same way.) A slow wobble keeps it alive between turns.
    const double t = cloudClock;
    const float change = std::min(std::max(windChange, 0.0f), 180.0f) * kDegrees;
    const double turnNumber = std::floor(t / kWindHold);
    const auto pick = [&](double n, uint32_t salt)
    { return Hash((static_cast<uint32_t>(static_cast<int64_t>(n)) * 2654435761u) ^ m_CloudSeed ^ salt); };
    const auto wayOf = [&](double n) { return (pick(n, 0u) * 2.0f - 1.0f) * change; };
    const auto hardOf = [&](double n) { return pick(n, 0x5bd1e995u); };
    float s = static_cast<float>(std::min(std::max((t - turnNumber * kWindHold) / kWindTurn, 0.0), 1.0));
    s = s * s * (3.0f - 2.0f * s);
    const float from = wayOf(turnNumber - 1.0);
    float turn = wayOf(turnNumber) - from;
    if (change > kPi - 1e-3f)
    {
        turn = std::remainder(turn, 2.0f * kPi);  // the shorter way round
    }
    const float wobble = 0.06f * (change / kPi) * static_cast<float>(std::sin(t / 5.3));
    m_WindAngle = windDirection * kDegrees + from + turn * s + wobble;
    const float hard = hardOf(turnNumber - 1.0) + (hardOf(turnNumber) - hardOf(turnNumber - 1.0)) * s;
    m_WindStrength = 1.0f - (change / kPi) * 0.6f * (1.0f - hard);
    // The clouds move along it, as far as it blew since the clock last moved
    // them: a turn changes their path, it does not jump them.
    const double since = m_MovedAt >= 0.0 ? std::max(t - m_MovedAt, 0.0) : 0.0;
    m_MovedAt = t;
    const double along =
        since * cloudSpeed * (0.7 + 0.3 * m_WindStrength) * static_cast<double>(CloudLayer::WindToMap());
    const double movedX = std::sin(m_WindAngle) * along;
    const double movedZ = -std::cos(m_WindAngle) * along;
    m_MovedX += movedX;
    m_MovedZ += movedZ;
    // The same in the cirrus streaks' own place (they lie along Wind
    // Direction), so they drift with the wind without turning with it.
    float streakX = 0.0f;
    float streakZ = 0.0f;
    StreakWay(windDirection, streakX, streakZ);
    m_StreakX = Wrap(m_StreakX + movedX * streakX + movedZ * streakZ, 1.0);
    m_StreakZ = Wrap(m_StreakZ - movedX * streakZ + movedZ * streakX, 1.0);
    // And the air near the ground, for gusts rolling across grass and trees.
    const double ground = since * Deki3D::Wind3D::kGustSpeed * (0.4 + 0.6 * m_WindStrength);
    m_GroundX = Wrap(m_GroundX + std::sin(m_WindAngle) * ground, Deki3D::Wind3D::kRepeat);
    m_GroundZ = Wrap(m_GroundZ - std::cos(m_WindAngle) * ground, Deki3D::Wind3D::kRepeat);
}

bool SkyComponent::ProvideWind(Deki3D::Wind3D& out) const
{
    out.towardX = std::sin(m_WindAngle);
    out.towardZ = -std::cos(m_WindAngle);
    out.strength = m_WindStrength;
    out.movedX = static_cast<float>(m_GroundX);
    out.movedZ = static_cast<float>(m_GroundZ);
    return true;
}

void SkyComponent::PlaceShade(bool shades, const Deki::Vector3& key, double shapeClock)
{
    if (!shades)
    {
        m_Shade = Deki3D::CloudShade3D{};
        return;
    }
    // Made at once the first time and for an edit; while the clouds change
    // shape or the weather changes, made again a few rows a frame into a
    // second map, which takes the first's place when done.
    constexpr int kTexels = CloudLayer::kShadeSide * CloudLayer::kShadeSide;
    // While the shapes change faster than real time (a day run fast), more
    // rows a frame, so the map shown is never far behind the clouds.
    constexpr int kRowsAFrame = 16;
    const int rowsAFrame = std::min(kRowsAFrame * std::max(static_cast<int>(m_ShapePace * 0.5f), 1), 64);
    const float rate = std::min(std::max(cloudChange, 0.0f), 1.0f) * CloudLayer::kFastestChange;
    const float phase = static_cast<float>(std::fmod(shapeClock * rate, static_cast<double>(CloudLayer::kPhaseRange)));
    const CloudLayer::Look look = ShownLook();
    const float cover = ShownCover();
    const bool differs = !(look == m_ShadeLook) || cover != m_ShadeCover;
    const bool changing = rate > 0.0f || (differs && Deki::Engine::IsRuntimeMode() && weatherChange > 0.0f);
    bool made = false;
    if (m_ShadePixels.Empty() || (differs && !changing))
    {
        if (!m_ShadePixels.Allocate(kTexels, Deki::Memory::External))
        {
            m_Shade = Deki3D::CloudShade3D{};
            return;
        }
        m_Clouds.ShadeMap(look, cover, phase, m_ShadePixels.Data());
        m_ShadeLook = look;
        m_ShadeCover = cover;
        m_ShadeRow = 0;
        made = true;
    }
    else if (changing && m_ShadeNext.Allocate(kTexels, Deki::Memory::External))
    {
        if (m_ShadeRow == 0)
        {
            m_ShadePhase = phase;
            m_RowsLook = look;
            m_RowsCover = cover;
        }
        const int rows = std::min(rowsAFrame, CloudLayer::kShadeSide - m_ShadeRow);
        m_Clouds.ShadeRows(m_RowsLook, m_RowsCover, m_ShadePhase, m_ShadeRow, rows, m_ShadeNext.Data());
        m_ShadeRow += rows;
        if (m_ShadeRow >= CloudLayer::kShadeSide)
        {
            std::swap(m_ShadePixels, m_ShadeNext);
            m_ShadeLook = m_RowsLook;
            m_ShadeCover = m_RowsCover;
            m_ShadeRow = 0;
            made = true;
        }
    }
    if (made)
    {
        m_ShadeTexture.pixels = m_ShadePixels.Data();
        m_ShadeTexture.format = Deki3D::TexelFormat::ALPHA8;
        m_ShadeTexture.width = CloudLayer::kShadeSide;
        m_ShadeTexture.height = CloudLayer::kShadeSide;
        m_ShadeTexture.widthShift = CloudLayer::kShadeShift;
        m_ShadeTexture.heightShift = CloudLayer::kShadeShift;
        m_ShadeTexture.filter = Deki::TextureFilter::Bilinear;
        m_ShadeTexture.revision = Deki3D::NextRevision();
    }
    // The clouds overhead along the key light: the ground at x, z is shaded
    // by the cloud at x + key.x / key.y * height, and the wind moves them on.
    const float perMetre = CloudLayer::ShadePerMetre(m_ShadeLook, cloudShadowSize);
    const float skyPerMetre = CloudLayer::SkyPerMetre(m_ShadeLook);
    const float up = std::max(key.y, 0.1f);
    // As far across the map as the clouds overhead moved across theirs.
    const auto repeat = [](double v) { return static_cast<float>(v - std::floor(v)); };
    m_Shade.map = &m_ShadeTexture;
    m_Shade.perMetre = perMetre;
    m_Shade.through = 1.0f - CloudShade();
    m_Shade.offsetX = repeat(key.x / up * CloudLayer::kHeightMetres * skyPerMetre - m_MovedX);
    m_Shade.offsetZ = repeat(key.z / up * CloudLayer::kHeightMetres * skyPerMetre - m_MovedZ);
    if (cloudSpeed > 0.0f || rate > 0.0f || ShownLightning() > 0.0f)
    {
        Deki::Time::NoteTimeDrivenFrame();
    }
}

void SkyComponent::SetUpMesh(SkyQuality drawn, bool cloudy, const Lighting& lighting)
{
    Deki3D::MeshComponent* mesh = GetOwner() ? GetOwner()->GetComponent<Deki3D::MeshComponent>() : nullptr;
    if (!mesh)
    {
        return;
    }
    // The sky makes its own colours: nothing lights or tints them.
    mesh->shading = Deki3D::ShadingModel::Unlit;
    mesh->tintColor = Deki::Color(255, 255, 255);
    mesh->castShadows = false;
    const std::string& wanted =
        drawn == SkyQuality::High ? highShader.guid
                                  : (cloudy ? (PaintedClouds() ? paintedCloudShader.guid : cloudShader.guid) : std::string());
    if (mesh->shader.guid != wanted)
    {
        mesh->shader.guid = wanted;
        mesh->shader.ptr = nullptr;
        mesh->shader.loadAttempted = false;
    }
    // uParams: at High the moon, as long as its light is a share of a full
    // moon's; else the clouds' look, so clear sky reads no light texel.
    const Deki::Vector3 params =
        drawn == SkyQuality::High ? lighting.moon * (lighting.moonShare / kMoonShare) : CloudLayer::LookOf(ShownLook());
    if (mesh->shaderParams != params)
    {
        mesh->shaderParams = params;
    }
    // uColor: which way cirrus streaks lie, Wind Direction (red, green: high
    // up the wind keeps its way, and streaks that turned with the wind
    // swung across the sky), how fast the wind is (blue), and how much of
    // the sky the clouds cover (alpha, 0 for none).
    const float wind = windDirection * kDegrees;
    const auto byte = [](float v) { return UnitByte(v); };
    const Deki::Color colour(byte(std::sin(wind) * 0.5f + 0.5f), byte(-std::cos(wind) * 0.5f + 0.5f),
                             byte(cloudSpeed / kFastestWind),
                             cloudy ? std::max<uint8_t>(byte(CloudLayer::CoverOf(ShownLook(), ShownCover())), 1) : 0);
    if (mesh->shaderColor.r != colour.r || mesh->shaderColor.g != colour.g || mesh->shaderColor.b != colour.b ||
        mesh->shaderColor.a != colour.a)
    {
        mesh->shaderColor = colour;
    }
}

const Deki3D::Mesh3D* SkyComponent::ProvideMesh()
{
    if (!m_Built)
    {
        Prepare(Deki::Vector3(0.0f, 0.0f, 0.0f), 1.0f, 500.0f);
    }
    return m_Built ? &m_Mesh : nullptr;
}

const Deki3D::Mesh3D* SkyComponent::ProvideMeshSeen(const Deki3D::MeshView& view, float pixelsAcross)
{
    (void)pixelsAcross;
    const float far = FarPlaneFrom(view.toClip, view.eye);
    Prepare(view.eye, far > 0.0f ? far * kDomeShare : 1000.0f, view.pixelsAtOne);
    return m_Built ? &m_Mesh : nullptr;
}

bool SkyComponent::ProvideCloudShade(Deki3D::CloudShade3D& out) const
{
    if (!m_Shade.map)
    {
        return false;
    }
    out = m_Shade;
    return true;
}

bool SkyComponent::ProvideHaze(Deki3D::Haze3D& out) const
{
    if (hazeDistance <= 0.0f && fogDistance <= 0.0f)
    {
        return false;
    }
    // Half shows at hazeDistance: e^(-density * distance) = 1/2.
    // Rain and snow fill the air: at their heaviest things are half hidden
    // six times nearer, and the horizon is lost in them.
    constexpr float kMist = 5.0f;
    const float mist = 1.0f + kMist * std::max(ShownRain(), ShownSnow());
    // A look with clear air sees further.
    out.density = hazeDistance > 0.0f ? 0.6931472f / (hazeDistance * SettingsOf(look).haze) * mist : 0.0f;
    if (fogDistance > 0.0f)
    {
        // Thickest from sunrise to the early morning, gone by mid morning.
        float morning = 0.0f;
        if (const TimeOfDayComponent* time = TimeOf(GetOwner()))
        {
            const auto rising = [](float from, float to, float v)
            {
                const float t = std::clamp((v - from) / (to - from), 0.0f, 1.0f);
                return t * t * (3.0f - 2.0f * t);
            };
            morning = rising(4.0f, 6.0f, time->hour) * (1.0f - rising(7.5f, 10.5f, time->hour));
        }
        out.fogDensity = 0.6931472f / fogDistance * mist * (1.0f + (std::max(morningFog, 1.0f) - 1.0f) * morning);
        out.fogFloor = fogFloor;
        out.fogHeight = std::max(fogHeight, 1.0f);
    }
    out.color = m_HazeAway;
    out.sunColor = m_HazeToward;
    out.toward = m_HazeKey;
    return true;
}

const Deki3D::Material3D* SkyComponent::ProvideMaterials(uint16_t& outCount)
{
    outCount = 2;
    return m_Materials;
}

bool SkyComponent::MakeAirTextures()
{
    if (!m_AirPixels.Empty())
    {
        return true;
    }
    constexpr int kTw = AtmosphereTables::kTransmittanceWidth;
    constexpr int kTh = AtmosphereTables::kTransmittanceHeight;
    constexpr int kMw = AtmosphereTables::kMultipleWidth;
    constexpr int kMh = AtmosphereTables::kMultipleHeight;
    // The shader reads the multiple scattering table this many times
    // brighter, to use more of each byte.
    constexpr float kMultipleScale = 8.0f;
    if (!m_AirPixels.Allocate(static_cast<size_t>(kTw * kTh + kMw * kMh) * 4, Deki::Memory::External))
    {
        return false;
    }
    const AtmosphereTables& tables = EarthAtmosphere().Tables();
    uint8_t* out = m_AirPixels.Data();
    const auto put = [&](const float* rgb, float scale)
    {
        for (int c = 0; c < 3; ++c)
        {
            *out++ = static_cast<uint8_t>(std::lround(std::min(std::max(rgb[c] * scale, 0.0f), 1.0f) * 255.0f));
        }
        *out++ = 255;
    };
    for (int row = 0; row < kTh; ++row)
    {
        for (int column = 0; column < kTw; ++column)
        {
            put(tables.transmittance[row][column], 1.0f);
        }
    }
    for (int row = 0; row < kMh; ++row)
    {
        for (int column = 0; column < kMw; ++column)
        {
            put(tables.multiple[row][column], kMultipleScale);
        }
    }
    SetTexture(m_Transmittance, m_AirPixels.Data(), kTw, 6, kTh, 5, Deki::TextureFilter::Bilinear);
    SetTexture(m_Multiple, m_AirPixels.Data() + kTw * kTh * 4, kMw, 5, kMh, 5, Deki::TextureFilter::Bilinear);
    return true;
}

void SkyComponent::MakeStars()
{
    const int32_t count = std::min(std::max(stars, 0), 4000);
    if (static_cast<int32_t>(m_Stars.Count()) == count)
    {
        return;
    }
    m_Stars.Reset();
    if (count == 0 || !m_Stars.Allocate(static_cast<size_t>(count), Deki::Memory::External))
    {
        return;
    }
    // A third of them lie along the Milky Way: a band round the sky, tilted
    // 63 degrees to the celestial equator, of faint stars close together.
    constexpr float kInBand = 0.35f;
    constexpr float kBandWidth = 0.3f;
    const float bandTilt = 62.9f * kDegrees;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t seed = static_cast<uint32_t>(i) * 8u;
        Star& star = m_Stars[static_cast<size_t>(i)];
        const float round = Hash(seed) * 2.0f * kPi;
        const bool inBand = Hash(seed + 4) < kInBand;
        if (inBand)
        {
            // Close to the band's middle most of all.
            const float off = (Hash(seed + 1) + Hash(seed + 5) - 1.0f) * kBandWidth;
            const Deki::Vector3 along(std::cos(off) * std::cos(round), std::cos(off) * std::sin(round), std::sin(off));
            star.place = Deki::Vector3(along.x, along.y * std::cos(bandTilt) - along.z * std::sin(bandTilt),
                                       along.y * std::sin(bandTilt) + along.z * std::cos(bandTilt));
        }
        else
        {
            // Even over the sphere.
            const float high = Hash(seed + 1) * 2.0f - 1.0f;
            const float level = std::sqrt(std::max(1.0f - high * high, 0.0f));
            star.place = Deki::Vector3(level * std::cos(round), level * std::sin(round), high);
        }
        // Mostly faint, a few bright, as the stars are: each step fainter
        // has several times as many.
        const float b = Hash(seed + 2);
        star.brightness = (0.1f + 0.9f * b * b * b * b * b) * (inBand ? 0.7f : 1.0f);
        // From blue-white to a warm yellow.
        const float warm = Hash(seed + 3);
        star.tint = Deki::Vector3(0.80f, 0.86f, 1.0f) * (1.0f - warm) + Deki::Vector3(1.0f, 0.90f, 0.72f) * warm;
        star.rate = 3.0f + 4.0f * Hash(seed + 6);
    }
}

void SkyComponent::SetUpMaterials(SkyQuality drawn, bool cloudy)
{
    // Medium's dome reads its table; High's shader the air's tables; the
    // clouds' shader, on the dome and on the disks and stars, the clouds.
    m_Materials[0].texture = drawn == SkyQuality::Medium ? &m_TableTexture : nullptr;
    for (Deki3D::Material3D& material : m_Materials)
    {
        for (const Deki3D::Texture3D*& texture : material.shaderTextures)
        {
            texture = nullptr;
        }
        if (cloudy)
        {
            material.shaderTextures[2] = &m_CloudTexture;
            material.shaderTextures[3] = &m_CloudLightTexture;
        }
    }
    if (drawn == SkyQuality::High)
    {
        m_Materials[0].shaderTextures[0] = &m_Transmittance;
        m_Materials[0].shaderTextures[1] = &m_Multiple;
    }
}

void SkyComponent::Prepare(const Deki::Vector3& eye, float radius, float pixelsAtOne)
{
    const Atmosphere& air = EarthAtmosphere();
    const Lighting lighting = Look();
    const Daylight light = DaylightAt(air, lighting.sun, lighting.moon, lighting.settings);
    const PaintedSky painted(lighting.sun, lighting.moon, lighting.settings.moonBrightness);
    // The key light the grid turns with: the sun, or the moon once the sun
    // is well down and the moon gives any light.
    const bool moonKey = lighting.sun.y < -0.2f && lighting.moonShare > 1e-6f;
    const Deki::Vector3 key = moonKey ? lighting.moon : lighting.sun;

    // High needs the GPU and the shader; without either it draws as Mobile.
    SkyQuality drawn = DrawnQuality();
    const char* why = nullptr;
    if (drawn == SkyQuality::High)
    {
        why = !OnGpu(GetOwner())   ? "the meshes are drawn in software"
              : !highShader.Get()  ? "its High Shader did not load"
              : !MakeAirTextures() ? "there is no memory for its tables"
                                   : nullptr;
        if (why)
        {
            drawn = SkyQuality::Mobile;
        }
    }
    const double cloudClock = CloudSeconds();
    MoveWind(cloudClock);
    // Clouds are drawn by a shader: High's own, or the clouds' shader.
    ChangeWeather();
    WeatherGround();
    // Cloud Seed -1: a seed of this run's own, picked once.
    if (cloudSeed < 0 && m_RunSeed == 0)
    {
        m_RunSeed = static_cast<uint32_t>(Deki::Time::GetTimeUs() % 999983u) + 1u;
    }
    const uint32_t seed = cloudSeed < 0 ? m_RunSeed : static_cast<uint32_t>(cloudSeed);
    const bool cloudy =
        ShownCover() > 0.0f && OnGpu(GetOwner()) &&
        (drawn == SkyQuality::High || (PaintedClouds() ? paintedCloudShader : cloudShader).Get() != nullptr) &&
        m_Clouds.Make(seed);
    if (cloudy && seed != m_CloudSeed)
    {
        // Another sky: its picture and its shade made again.
        m_CloudSeed = seed;
        m_CloudTexture.pixels = nullptr;
        m_ShadeCover = -1.0f;
    }
    if (drawn != m_BuiltQuality)
    {
        [[maybe_unused]] static const char* const kNames[] = { "Auto", "Mobile", "Medium", "High" };
        if (why)
        {
            DEKI_LOG_WARNING("Sky: drawing at Mobile, not High: %s", why);
        }
        else
        {
            DEKI_LOG_INFO("Sky: drawing at %s%s", kNames[static_cast<int>(drawn)], cloudy ? ", with clouds" : "");
        }
    }
    SetUpMesh(drawn, cloudy, lighting);

    // The tables and the clouds: the first of each at once, later ones a few
    // rows a frame, all within one budget.
    Deki::Vector3 toward;
    Deki::Vector3 side;
    SunFrame(key, toward, side);
    const auto inFrame = [&](const Deki::Vector3& v) { return Deki::Vector3(v.Dot(toward), v.y, v.Dot(side)); };
    SkyTable::Moment moment;
    moment.sun = inFrame(lighting.sun);
    moment.moon = inFrame(lighting.moon);
    moment.moonShare = lighting.moonShare;
    moment.exposure = light.exposure;
    const uint64_t start = Deki::Time::GetTimeUs();
    const auto inBudget = [&]() { return Deki::Time::GetTimeUs() - start < kWorkPerFrameUs; };
    const auto work = [&](SkyTable& table)
    {
        table.Aim(moment);
        if (!table.HasFront())
        {
            return table.Work(air, kSteps, 0);
        }
        bool swapped = false;
        while (table.Busy() && !swapped && inBudget())
        {
            swapped = table.Work(air, kSteps, 1);
        }
        return swapped;
    };
    bool changed = false;
    if (!Painted() && m_Corners.Resize(kCornerColumns, kCornerRows))
    {
        changed |= work(m_Corners);
    }
    if (drawn == SkyQuality::Medium && m_Table.Resize(kTableWidth, kTableHeight))
    {
        if (work(m_Table))
        {
            SetTexture(m_TableTexture, m_Table.Pixels(), kTableWidth, kTableWidthShift, kTableHeight, kTableHeightShift,
                       Deki::TextureFilter::Bilinear);
        }
    }
    if (cloudy)
    {
        if (!m_CloudTexture.pixels)
        {
            // Mipmapped: towards the horizon a pixel covers many texels.
            SetTexture(m_CloudTexture, m_Clouds.Pixels(), CloudLayer::kSide, CloudLayer::kShift, CloudLayer::kSide,
                       CloudLayer::kShift, Deki::TextureFilter::Trilinear);
        }
        // The key light's beam at the clouds, for each colour a share of a
        // high sun's there: the eye takes daylight as white, so clouds under
        // a high sun are white and a low sun's are orange.
        constexpr float kWhiteSun = 0.8660254f;  // the sun 60 degrees up
        const float layer = Atmosphere::kViewHeight + CloudLayer::kHeightMetres / 1000.0f;
        const Deki::Vector3 beam = air.Transmittance(layer, key.y);
        const Deki::Vector3 white = air.Transmittance(layer, kWhiteSun);
        CloudLayer::Light lit;
        lit.toward = key;
        lit.beam =
            Deki::Vector3(beam.x / white.x, beam.y / white.y, beam.z / white.z) * (moonKey ? lighting.moonShare : 1.0f);
        lit.sky = air.SkyIrradiance(lighting.sun.y) + air.SkyIrradiance(lighting.moon.y) * lighting.moonShare;
        // The glow just over the horizon under the key light, which lights
        // the clouds' sides turned to it after sunset.
        const Deki::Vector3 level(key.x, 0.0f, key.z);
        const Deki::Vector3 under = level.Length() > 1e-4f
                                        ? level.Normalized() * 0.995f + Deki::Vector3(0.0f, 0.0998f, 0.0f)
                                        : Deki::Vector3(0, 1, 0);
        lit.glow = SkyRadiance(air, under, lighting.sun, lighting.moon, lighting.moonShare, 8);
        lit.exposure = light.exposure;
        lit.cover = ShownCover();
        lit.look = ShownLook();
        if (Painted())
        {
            // A painted night is as dark as it is painted, however far the
            // eye has adjusted to it: lit as brightly as that, the clouds
            // were white on a black sky. They show a few times as bright as
            // the sky overhead: white by day, a dark blue-grey at night with
            // the moon on their edges. Moonlight looks blue to an eye
            // adjusted to the dark, as the painted night is.
            lit.beam = lit.beam + (kPaintedMoonlight * Luminance(lit.beam) - lit.beam) * light.night;
            lit.sky = lit.sky + (kPaintedMoonlight * Luminance(lit.sky) - lit.sky) * light.night;
            const Deki::Vector3 overhead = painted.At(Deki::Vector3(0.0f, 1.0f, 0.0f));
            const float shown = std::min(Luminance(overhead) * kPaintedCloudLift + kPaintedCloudFloor, 1.0f);
            const float linear = shown <= 0.04045f ? shown / 12.92f : std::pow((shown + 0.055f) / 1.055f, 2.4f);
            lit.exposure = std::min(lit.exposure, CloudLayer::ExposureToShow(lit, linear));
        }
        lit.flash = Flash();
        m_DeckColour = ToDisplay(CloudLayer::DeckRadiance(lit), lit.exposure);
        m_DeckCloses = CloudLayer::CoverOf(lit.look, lit.cover) * std::min(lit.look.deck, 1.0f);
        lit.change = std::min(std::max(cloudChange, 0.0f), 1.0f);
        // Where the wind has taken them, on the clouds' clock, and how far
        // they have changed, on the real one: the shaders read these, as the
        // shade does.
        const auto repeat = [](double v) { return static_cast<float>(v - std::floor(v)); };
        lit.driftX = repeat(m_MovedX);
        lit.driftZ = repeat(m_MovedZ);
        lit.fineX = repeat(m_MovedX * 0.85 * CloudLayer::kDetail);
        lit.fineZ = repeat(m_MovedZ * 0.85 * CloudLayer::kDetail);
        lit.streakX = static_cast<float>(m_StreakX);
        lit.streakZ = static_cast<float>(m_StreakZ);
        lit.phase = static_cast<float>(std::fmod(m_ShapeClock * lit.change * CloudLayer::kFastestChange,
                                                 static_cast<double>(CloudLayer::kPhaseRange)) /
                                       CloudLayer::kPhaseRange);
        uint8_t texels[CloudLayer::kLightTexels * 4];
        CloudLayer::LightTexels(lit, texels);
        if (!m_CloudLightTexture.pixels || !std::equal(texels, texels + sizeof(texels), m_CloudLight))
        {
            std::copy(texels, texels + sizeof(texels), m_CloudLight);
            SetTexture(m_CloudLightTexture, m_CloudLight, CloudLayer::kLightTexels, CloudLayer::kLightShift, 1, 0,
                       Deki::TextureFilter::Point);
        }
    }
    PlaceShade(cloudy && cloudShadows, key, m_ShapeClock);
    SetUpMaterials(drawn, cloudy);
    // A sky still being worked out comes in over the next frames, so a view
    // that draws only on a change keeps drawing until it is shown.
    if ((!Painted() && m_Corners.Busy()) || (drawn == SkyQuality::Medium && m_Table.Busy()))
    {
        Deki::Time::NoteTimeDrivenFrame();
    }
    if (!Painted() && !m_Corners.HasFront())
    {
        return;
    }
    // The haze takes the sky's colour just over the horizon, behind the key
    // light and towards it.
    const float horizon = UpOf(2.0f * kDegrees);
    if (Painted())
    {
        m_HazeAway = painted.At(GridDirection(1.0f, horizon, toward, side));
        m_HazeToward = painted.At(GridDirection(0.0f, horizon, toward, side));
    }
    else
    {
        m_HazeAway = m_Corners.Sample(1.0f, horizon);
        m_HazeToward = m_Corners.Sample(0.0f, horizon);
    }
    // Under a closed deck the distance fades into the clouds' grey, not the
    // clear sky's colours.
    const float closes = cloudy ? m_DeckCloses : 0.0f;
    m_HazeAway = m_HazeAway + (m_DeckColour - m_HazeAway) * closes;
    m_HazeToward = m_HazeToward + (m_DeckColour - m_HazeToward) * closes;
    m_HazeKey = key;

    const Deki::Mat4 turn = GetOwner() ? TurnOf(GetOwner()) : Deki::Mat4::Identity();
    bool turned = false;
    for (int c = 0; c < 3 && !turned; ++c)
    {
        for (int r = 0; r < 3; ++r)
        {
            turned |= turn.m[c][r] != m_BuiltTurn.m[c][r];
        }
    }
    // At night the stars twinkle: the mesh is built again a few times a
    // second.
    const uint32_t now = Deki::Time::GetTime();
    const bool twinkles = light.night > 0.0f && stars > 0;
    if (twinkles)
    {
        Deki::Time::NoteTimeDrivenFrame();
    }
    constexpr float kSameWay = 1.0f - 1e-7f;
    const bool rebuild =
        !m_Built || changed || turned || drawn != m_BuiltQuality || Painted() != m_BuiltPainted ||
        (eye - m_BuiltEye).Length() > radius * 0.002f || std::fabs(radius - m_BuiltRadius) > m_BuiltRadius * 0.02f ||
        std::fabs(pixelsAtOne - m_BuiltPixels) > m_BuiltPixels * 0.1f || lighting.sun.Dot(m_BuiltSun) < kSameWay ||
        lighting.moon.Dot(m_BuiltMoon) < kSameWay || key.Dot(m_BuiltKey) < kSameWay ||
        std::fabs(lighting.moonShare - m_BuiltMoonShare) > m_BuiltMoonShare * 0.01f ||
        std::fabs(light.night - m_BuiltNight) > 0.003f ||
        (light.night > 0.0f && std::fabs(lighting.starAngle - m_BuiltStarAngle) > 0.0005f) ||
        (twinkles && now - m_BuiltAtMs > kTwinkleMs) ||
        (drawn == SkyQuality::High && std::fabs(light.exposure - m_BuiltExposure) > m_BuiltExposure * 0.002f) ||
        sunSize != m_BuiltSunSize || moonSize != m_BuiltMoonSize || stars != m_BuiltStars;
    if (!rebuild)
    {
        return;
    }
    m_BuiltTurn = turn;
    m_BuiltAtMs = now;
    Build(eye, radius, pixelsAtOne, lighting, light, key, drawn);
}

void SkyComponent::Build(const Deki::Vector3& eye, float radius, float pixelsAtOne, const Lighting& lighting,
                         const Daylight& light, const Deki::Vector3& key, SkyQuality drawn)
{
    MakeStars();
    const Atmosphere& air = EarthAtmosphere();
    const bool sunUp = lighting.sun.y > -0.02f && sunSize > 0.0f;
    const bool moonUp = lighting.moon.y > -0.02f && moonSize > 0.0f;
    const size_t starCount = light.night > 0.0f ? m_Stars.Count() : 0;

    constexpr size_t kDomeVertices = static_cast<size_t>(kDomeColumns + 1) * kCornerRows;
    constexpr size_t kDomeIndices = static_cast<size_t>(kDomeColumns) * (kCornerRows - 1) * 6;
    constexpr size_t kSunVertices = kSunCorners + 1;
    constexpr size_t kSunIndices = kSunCorners * 3;
    constexpr size_t kMoonVertices = 1 + static_cast<size_t>(kMoonRings) * kMoonCorners;
    constexpr size_t kMoonIndices = static_cast<size_t>(kMoonCorners) * 3 + (kMoonRings - 1) * kMoonCorners * 6;
    const size_t vertexCount = kDomeVertices + kSunVertices + kMoonVertices + starCount * 4;
    const size_t indexCount = kDomeIndices + kSunIndices + kMoonIndices + starCount * 6;
    if (m_Vertices.Count() < vertexCount && !m_Vertices.Allocate(vertexCount, Deki::Memory::External))
    {
        m_Built = false;
        return;
    }
    if (m_Indices.Count() < indexCount && !m_Indices.Allocate(indexCount, Deki::Memory::External))
    {
        m_Built = false;
        return;
    }
    const Deki::Mat4& turn = m_BuiltTurn;
    Deki3D::VertexPNTC* vertex = m_Vertices.Data();
    uint16_t* index = m_Indices.Data();
    uint16_t next = 0;

    // The grid turns with the key light, as the tables do.
    Deki::Vector3 toward;
    Deki::Vector3 side;
    SunFrame(key, toward, side);
    const PaintedSky painted(lighting.sun, lighting.moon, lighting.settings.moonBrightness);
    const auto skyAt = [&](const Deki::Vector3& direction)
    {
        float across = 0.0f;
        float up = 0.0f;
        if (Painted())
        {
            return painted.At(direction);
        }
        GridPlace(direction, toward, side, across, up);
        return m_Corners.Sample(across, up);
    };
    const auto put = [&](const Deki::Vector3& direction, float distance, float u, float v, uint32_t colour)
    {
        const Deki::Vector3 own = Unturn(turn, direction);
        vertex->position = eye + own * distance;
        vertex->normal = own;
        vertex->u = u;
        vertex->v = v;
        vertex->color = colour;
        ++vertex;
        return next++;
    };

    // The dome. Mobile: each corner the sky's colour there. Medium: where
    // the corner is in the table. High: the sun and how bright the sky is,
    // the same at every corner, for the shader.
    const float sunAzimuth = std::atan2(lighting.sun.x, -lighting.sun.z);
    const float sunElevation = std::asin(std::min(std::max(lighting.sun.y, -1.0f), 1.0f));
    const float stop = std::min(std::max((std::log2(light.exposure) - kLowestStop) / kStops, 0.0f), 1.0f);
    const uint32_t code = static_cast<uint32_t>(std::lround(stop * 65535.0f));
    const uint32_t highColour =
        (code >> 8) | (code & 0xFF) << 8 | static_cast<uint32_t>(std::lround(light.night * 255.0f)) << 16 | 0xFF000000u;
    for (int row = 0; row < kCornerRows; ++row)
    {
        const float up = static_cast<float>(row) / static_cast<float>(kCornerRows - 1);
        for (int column = 0; column <= kDomeColumns; ++column)
        {
            const float across = static_cast<float>(column) / static_cast<float>(kDomeColumns) * 2.0f - 1.0f;
            const Deki::Vector3 direction = GridDirection(across, up, toward, side);
            if (drawn == SkyQuality::High)
            {
                put(direction, radius, sunAzimuth, sunElevation, highColour);
            }
            else if (drawn == SkyQuality::Medium)
            {
                const float u = ((across * 0.5f + 0.5f) * (kTableWidth - 1) + 0.5f) / kTableWidth;
                const float v = (up * (kTableHeight - 1) + 0.5f) / kTableHeight;
                put(direction, radius, u, v, 0xFFFFFFFFu);
            }
            else if (Painted())
            {
                put(direction, radius, 0.0f, 0.0f, Pack(painted.At(direction)));
            }
            else
            {
                put(direction, radius, 0.0f, 0.0f, m_Corners.At(column, row));
            }
        }
    }
    for (int row = 0; row + 1 < kCornerRows; ++row)
    {
        for (int column = 0; column < kDomeColumns; ++column)
        {
            const uint16_t a = static_cast<uint16_t>(row * (kDomeColumns + 1) + column);
            const uint16_t b = static_cast<uint16_t>(a + 1);
            const uint16_t c = static_cast<uint16_t>(a + kDomeColumns + 1);
            const uint16_t d = static_cast<uint16_t>(c + 1);
            *index++ = a;
            *index++ = c;
            *index++ = b;
            *index++ = b;
            *index++ = c;
            *index++ = d;
        }
    }
    m_Parts[0].firstIndex = 0;
    m_Parts[0].indexCount = static_cast<uint32_t>(kDomeIndices);

    const float inside = radius * kInside;
    const uint32_t firstSmall = static_cast<uint32_t>(index - m_Indices.Data());

    // The sun: a fan, its middle brighter than its edge, laid over the sky
    // behind it.
    if (sunUp)
    {
        const Deki::Vector3 through = air.Transmittance(Atmosphere::kViewHeight, lighting.sun.y);
        const Deki::Vector3 behind = skyAt(lighting.sun);
        Deki::Vector3 a;
        Deki::Vector3 b;
        Across(lighting.sun, a, b);
        const float spread = std::tan(kSunHalfAngle * sunSize);
        // Painted, it is one flat colour to its edge.
        const uint32_t middle =
            Painted() ? Pack(PaintedSunOf(lighting.sun)) : Pack(behind + ToDisplay(through, kSunDisk));
        const uint16_t centre = put(lighting.sun, inside, 0.0f, kOwnColour, middle);
        const uint32_t edge = Painted() ? middle : Pack(behind + ToDisplay(through * 0.7f, kSunDisk));
        for (int k = 0; k < kSunCorners; ++k)
        {
            const float angle = static_cast<float>(k) * 2.0f * kPi / static_cast<float>(kSunCorners);
            put((lighting.sun + (a * std::cos(angle) + b * std::sin(angle)) * spread).Normalized(), inside, 0.0f,
                kOwnColour, edge);
        }
        for (int k = 0; k < kSunCorners; ++k)
        {
            *index++ = centre;
            *index++ = static_cast<uint16_t>(centre + 1 + k);
            *index++ = static_cast<uint16_t>(centre + 1 + (k + 1) % kSunCorners);
        }
    }

    // The moon: a disk of rings, each corner lit as the moon's surface there
    // is by the sun (Lommel-Seeliger, which keeps a full moon evenly bright),
    // so it shows its phase, its dark part a faint earthshine.
    if (moonUp)
    {
        const float through = Luminance(air.Transmittance(Atmosphere::kViewHeight, lighting.moon.y)) /
                              Luminance(air.Transmittance(Atmosphere::kViewHeight, 1.0f));
        // Pale by day, bright at night, dimmer low down.
        const float shows = (0.25f + 0.65f * light.night) * through;
        const Deki::Vector3 tint(0.92f, 0.93f, 0.97f);
        const Deki::Vector3 behind = skyAt(lighting.moon);
        Deki::Vector3 a;
        Deki::Vector3 b;
        Across(lighting.moon, a, b);
        const float spread = std::tan(kMoonHalfAngle * moonSize);
        const auto surface = [&](float x, float y)
        {
            const float facing = std::sqrt(std::max(1.0f - x * x - y * y, 0.0f));
            const Deki::Vector3 normal = a * x + b * y - lighting.moon * facing;
            const float lit = std::max(normal.Dot(lighting.sun), 0.0f);
            const float shine = lit > 0.0f ? std::min(2.0f * lit / (lit + facing + 1e-4f), 1.2f) : 0.0f;
            const float earthshine = 0.04f * light.night;
            return Pack(behind + tint * (shows * std::max(shine, earthshine)));
        };
        const uint16_t centre = put(lighting.moon, inside, 0.0f, kOwnColour, surface(0.0f, 0.0f));
        for (int ring = 1; ring <= kMoonRings; ++ring)
        {
            const float r = static_cast<float>(ring) / static_cast<float>(kMoonRings);
            for (int k = 0; k < kMoonCorners; ++k)
            {
                const float angle = static_cast<float>(k) * 2.0f * kPi / static_cast<float>(kMoonCorners);
                const float x = r * std::cos(angle);
                const float y = r * std::sin(angle);
                put((lighting.moon + (a * x + b * y) * spread).Normalized(), inside, 0.0f, kOwnColour, surface(x, y));
            }
        }
        for (int k = 0; k < kMoonCorners; ++k)
        {
            *index++ = centre;
            *index++ = static_cast<uint16_t>(centre + 1 + k);
            *index++ = static_cast<uint16_t>(centre + 1 + (k + 1) % kMoonCorners);
        }
        for (int ring = 1; ring < kMoonRings; ++ring)
        {
            const uint16_t inner = static_cast<uint16_t>(centre + 1 + (ring - 1) * kMoonCorners);
            const uint16_t outer = static_cast<uint16_t>(inner + kMoonCorners);
            for (int k = 0; k < kMoonCorners; ++k)
            {
                const uint16_t k1 = static_cast<uint16_t>((k + 1) % kMoonCorners);
                *index++ = static_cast<uint16_t>(inner + k);
                *index++ = static_cast<uint16_t>(outer + k);
                *index++ = static_cast<uint16_t>(outer + k1);
                *index++ = static_cast<uint16_t>(inner + k);
                *index++ = static_cast<uint16_t>(outer + k1);
                *index++ = static_cast<uint16_t>(inner + k1);
            }
        }
    }

    // The stars, on the celestial sphere turned for the time, each a square
    // a pixel or two across facing the eye. They twinkle, more near the
    // horizon, where their light crosses more air. Each is kept as a
    // direction, so turning the sphere is a few products a star and no
    // angle is worked out: PlaceInSky and DirectionOf, for a direction.
    const float pixel = pixelsAtOne > 0.0f ? 1.0f / pixelsAtOne : 0.002f;
    const float seconds = static_cast<float>(m_BuiltAtMs % 100000u) / 1000.0f;
    const float cosTurn = std::cos(lighting.starAngle);
    const float sinTurn = std::sin(lighting.starAngle);
    const float cosLatitude = std::cos(lighting.latitude);
    const float sinLatitude = std::sin(lighting.latitude);
    const Deki::Vector3 north = NorthOf(lighting.north);
    const Deki::Vector3 east(-north.z, 0.0f, north.x);
    for (size_t i = 0; i < starCount; ++i)
    {
        const Star& star = m_Stars[i];
        const float atHour = cosTurn * star.place.x + sinTurn * star.place.y;
        const float up = cosLatitude * atHour + sinLatitude * star.place.z;
        if (up <= 0.0f)
        {
            continue;
        }
        const float toNorth = cosLatitude * star.place.z - sinLatitude * atHour;
        const float toEast = cosTurn * star.place.y - sinTurn * star.place.x;
        const Deki::Vector3 toStar(north.x * toNorth + east.x * toEast, up, north.z * toNorth + east.z * toEast);
        // Dimmer low down, about as the air dims them.
        const float through = up / (up + 0.1f);
        const float twinkle = 1.0f - (0.15f + 0.35f * (1.0f - up)) *
                                         (0.5f + 0.5f * std::sin(seconds * star.rate + static_cast<float>(i)));
        const Deki::Vector3 shine = star.tint * (star.brightness * light.night * through * twinkle);
        if (Luminance(shine) < 0.02f)
        {
            continue;
        }
        Deki::Vector3 a;
        Deki::Vector3 b;
        Across(toStar, a, b);
        const float half = (0.55f + 0.5f * star.brightness) * pixel;
        const uint32_t colour = Pack(skyAt(toStar) + shine);
        const uint16_t first = next;
        // So small that the corners are as good as unit length.
        put(toStar + (a + b) * half, inside, 0.0f, kOwnColour, colour);
        put(toStar + (a - b) * half, inside, 0.0f, kOwnColour, colour);
        put(toStar - (a + b) * half, inside, 0.0f, kOwnColour, colour);
        put(toStar - (a - b) * half, inside, 0.0f, kOwnColour, colour);
        *index++ = first;
        *index++ = static_cast<uint16_t>(first + 1);
        *index++ = static_cast<uint16_t>(first + 2);
        *index++ = first;
        *index++ = static_cast<uint16_t>(first + 2);
        *index++ = static_cast<uint16_t>(first + 3);
    }
    m_Parts[1].firstIndex = firstSmall;
    m_Parts[1].indexCount = static_cast<uint32_t>(index - m_Indices.Data()) - firstSmall;

    m_Mesh.vertices = m_Vertices.Data();
    m_Mesh.vertexCount = next;
    m_Mesh.indices = m_Indices.Data();
    m_Mesh.indexCount = static_cast<uint32_t>(index - m_Indices.Data());
    m_Mesh.boundsMin = eye - Deki::Vector3(radius, radius, radius);
    m_Mesh.boundsMax = eye + Deki::Vector3(radius, radius, radius);
    // Changes as often as the eye moves: sent again each draw rather than
    // kept, so nothing piles up on the GPU.
    m_Mesh.revision = 0;

    m_Built = true;
    m_BuiltEye = eye;
    m_BuiltRadius = radius;
    m_BuiltPixels = pixelsAtOne;
    m_BuiltSun = lighting.sun;
    m_BuiltMoon = lighting.moon;
    m_BuiltKey = key;
    m_BuiltMoonShare = lighting.moonShare;
    m_BuiltNight = light.night;
    m_BuiltStarAngle = lighting.starAngle;
    m_BuiltSunSize = sunSize;
    m_BuiltMoonSize = moonSize;
    m_BuiltStars = stars;
    m_BuiltExposure = light.exposure;
    m_BuiltQuality = drawn;
    m_BuiltPainted = Painted();
}

}  // namespace DekiSky
