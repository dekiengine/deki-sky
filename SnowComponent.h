#pragma once

#include "DekiSkyAPI.h"

#include "deki-3d/Mesh3D.h"
#include "deki-3d/MeshSourceComponent.h"
#include "deki-rendering/ShaderAsset.h"

#include <deki/assets/AssetRef.h>
#include <deki/providers/Buffer.h>
#include <deki/reflection/Property.h>

#include <cstdint>

namespace DekiSky
{

/// Snow round the camera: flakes drifting down through a box that repeats
/// wherever the camera goes, each swaying on its way. Put it on an object
/// with a Mesh, as the Sky is.
///
/// With a Sky in the scene the Sky's Snow says how hard it snows, and it
/// changes with the weather (Weather Change); the wind carries the flakes
/// the way the Sky's Wind Direction says. While it snows, the Sky lays snow
/// on what faces up.
///
/// The GPU moves every flake: the CPU makes the mesh once. A board drawing
/// in software draws no snow.
DEKI_CATEGORY("3D")
DEKI_DESCRIPTION("Snow falling round the camera, as hard as the Sky's weather says. Put it on an object with a Mesh.")
class DEKI_SKY_API SnowComponent : public Deki3D::MeshSourceComponent
{
public:
    SnowComponent();
    ~SnowComponent() override;

    DEKI_TOOLTIP("How hard it snows, 0 to 1, when the scene has no Sky. With a Sky, its Snow says, and changes with "
                 "the weather.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float snow = 1.0f;

    DEKI_TOOLTIP("How many flakes fall at the heaviest snow. More is denser and costs a little more.")
    DEKI_RANGE(16, 8000)
    DEKI_EXPORT
    int32_t flakes = 2000;

    DEKI_TOOLTIP("How wide the box of snow round the camera is, in metres. A smaller box looks denser for the same "
                 "flakes; flakes leave it at one side and come back at the other.")
    DEKI_RANGE(2, 200)
    DEKI_EXPORT
    float area = 14.0f;

    DEKI_TOOLTIP("How fast the flakes fall, in metres a second. Real snow falls at about 1.")
    DEKI_RANGE(0.1f, 10)
    DEKI_EXPORT
    float fallSpeed = 1.0f;

    DEKI_TOOLTIP("How far the Sky's wind carries the snow sideways: 0 straight down, 1 as fast as the clouds move.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float slant = 0.15f;

    DEKI_TOOLTIP("How much of what is behind a flake it hides, 0 to 1.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float opacity = 0.8f;

    DEKI_TOOLTIP("The shader that moves and draws the flakes: this package's shaders/snow.shader, or your own copy.")
    DEKI_EXPORT
    Deki::AssetRef<DekiRendering::ShaderAsset> shader;

    /// How hard it snows now, 0 to 1: the Sky's, else Snow's own.
    float Heaviness() const;

    const Deki3D::Mesh3D* ProvideMesh() override;
    const Deki3D::Mesh3D* ProvideMeshSeen(const Deki3D::MeshView& view, float pixelsAcross) override;
    const Deki3D::Material3D* ProvideMaterials(uint16_t& outCount) override;
    /// Laid over everything, the sky too.
    bool IsOverlay() const override { return true; }

private:
    Deki3D::Mesh3D m_Mesh;
    Deki3D::Submesh3D m_Part;
    Deki3D::Material3D m_Material;
    Deki::Buffer<Deki3D::VertexPNTC> m_Vertices;
    Deki::Buffer<uint16_t> m_Indices;
    int m_Built = 0;
};

}  // namespace DekiSky
