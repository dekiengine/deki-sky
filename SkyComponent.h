#pragma once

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

    DEKI_TOOLTIP("How the sky is drawn. Mobile colours the corners of a dome and costs almost nothing to draw, for a "
                 "handheld. Medium reads a table of the sky for each pixel. High works the light through the air out "
                 "for each pixel on the GPU. Auto takes the platform's DEKI_SKY_QUALITY define, else High on a "
                 "desktop and Mobile on OpenGL ES and boards without a GPU.")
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
    int32_t stars = 400;

    DEKI_TOOLTIP("The shader the High sky draws with: this package's sky.shader, or one of your own made from it.")
    DEKI_EXPORT
    Deki::AssetRef<DekiRendering::ShaderAsset> highShader;

    /// The quality this build draws with: Quality, or what Auto picks here.
    SkyQuality DrawnQuality() const;

    const Deki3D::Mesh3D* ProvideMesh() override;
    /// The dome round the eye, just inside the camera's far plane.
    const Deki3D::Mesh3D* ProvideMeshSeen(const Deki3D::MeshView& view, float pixelsAcross) override;
    const Deki3D::Material3D* ProvideMaterials(uint16_t& outCount) override;
    /// Drawn after the scene's other meshes, so they hide its pixels before
    /// they are worked out.
    bool IsBackdrop() const override { return true; }

private:
    /// What the sky is drawn for this frame.
    struct Lighting
    {
        Deki::Vector3 sun;   // towards the sun, in the world
        Deki::Vector3 moon;  // towards the moon
        float starAngle = 0.0f;
        float latitude = 0.7f;  // radians
        float north = 0.0f;
        DaylightSettings settings;
    };

    /// The sun, the moon and the knobs: a Time of Day's, else the scene's
    /// directional Light as the sun.
    Lighting Look() const;
    /// Sets up the Mesh beside it to draw the sky as `drawn` asks.
    void SetUpMesh(SkyQuality drawn);
    /// Works out the tables, and builds the mesh again when the sky or the eye
    /// moved enough to see.
    void Prepare(const Deki::Vector3& eye, float radius, float pixelsAtOne);
    /// Builds the mesh round `eye` (the object's own space), `radius` away.
    void Build(const Deki::Vector3& eye, float radius, float pixelsAtOne, const Lighting& lighting,
               const Daylight& light, SkyQuality drawn);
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

    struct Star
    {
        float ascension, declination, brightness;
        uint32_t tint;  // 0xAABBGGRR
    };
    Deki::Buffer<Star> m_Stars;

    // What the mesh was last built for.
    bool m_Built = false;
    Deki::Vector3 m_BuiltEye;
    float m_BuiltRadius = 0.0f;
    float m_BuiltPixels = 0.0f;
    Deki::Vector3 m_BuiltSun;
    float m_BuiltNight = -1.0f;
    float m_BuiltStarAngle = 0.0f;
    float m_BuiltSunSize = -1.0f;
    float m_BuiltMoonSize = -1.0f;
    int32_t m_BuiltStars = -1;
    float m_BuiltExposure = 0.0f;
    Deki::Mat4 m_BuiltTurn;
    SkyQuality m_BuiltQuality = SkyQuality::Auto;
};

}  // namespace DekiSky
