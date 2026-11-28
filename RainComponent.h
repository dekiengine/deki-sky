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

/// Rain round the camera: thin streaks falling through a box that repeats
/// wherever the camera goes, so the drops stay where they are in the world
/// as it moves. Put it on an object with a Mesh, as the Sky is.
///
/// With a Sky in the scene the Sky's Rain says how hard it rains, and it
/// changes with the weather (Weather Change); the wind slants it the way the
/// Sky's Wind Direction says. The drops are lit by the scene's ambient
/// light, so they are dark under a storm and flash with its lightning.
///
/// The GPU moves every drop: the CPU makes the mesh once. A board drawing in
/// software draws no rain.
DEKI_CATEGORY("3D")
DEKI_DESCRIPTION("Rain falling round the camera, as hard as the Sky's weather says. Put it on an object with a Mesh.")
class DEKI_SKY_API RainComponent : public Deki3D::MeshSourceComponent
{
public:
    RainComponent();
    ~RainComponent() override;

    DEKI_TOOLTIP("How hard it rains, 0 to 1, when the scene has no Sky. With a Sky, its Rain says, and changes with "
                 "the weather.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float rain = 1.0f;

    DEKI_TOOLTIP("How many drops fall at the heaviest rain. More is denser and costs a little more.")
    DEKI_RANGE(16, 8000)
    DEKI_EXPORT
    int32_t drops = 1500;

    DEKI_TOOLTIP("How wide the box of rain round the camera is, in metres. A smaller box looks denser for the same "
                 "drops; drops leave it at one side and come back at the other.")
    DEKI_RANGE(2, 200)
    DEKI_EXPORT
    float area = 16.0f;

    DEKI_TOOLTIP("How fast the drops fall, in metres a second. Real rain falls at about 9.")
    DEKI_RANGE(0.5f, 50)
    DEKI_EXPORT
    float fallSpeed = 9.0f;

    DEKI_TOOLTIP("How far the Sky's wind blows the rain sideways: 0 straight down, 1 as fast as the clouds move.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float slant = 0.3f;

    DEKI_TOOLTIP("How much of what is behind a drop it hides, 0 to 1.")
    DEKI_SLIDER(0, 1)
    DEKI_EXPORT
    float opacity = 0.35f;

    DEKI_TOOLTIP("The shader that moves and draws the drops: this package's shaders/rain.shader, or your own copy.")
    DEKI_EXPORT
    Deki::AssetRef<DekiRendering::ShaderAsset> shader;

    /// How hard it rains now, 0 to 1: the Sky's, else Rain's own.
    float Heaviness() const;

    const Deki3D::Mesh3D* ProvideMesh() override;
    const Deki3D::Mesh3D* ProvideMeshSeen(const Deki3D::MeshView& view, float pixelsAcross) override;
    const Deki3D::Material3D* ProvideMaterials(uint16_t& outCount) override;
    /// Laid over everything, the sky too.
    bool IsOverlay() const override { return true; }

private:
    /// Makes the drops' mesh for `count` drops: four corners each, at a
    /// place in the unit box and with the share of the heaviest rain from
    /// which it falls.
    bool Build(int count);
    /// Points the Mesh beside it at the shader and gives it the rain's
    /// numbers: uParams how hard, how wide the box, how fast; uColor the wind.
    void SetUpMesh(float heaviness);

    Deki3D::Mesh3D m_Mesh;
    Deki3D::Submesh3D m_Part;
    Deki3D::Material3D m_Material;
    Deki::Buffer<Deki3D::VertexPNTC> m_Vertices;
    Deki::Buffer<uint16_t> m_Indices;
    int m_Built = 0;
};

}  // namespace DekiSky
