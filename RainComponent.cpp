#include "RainComponent.h"

#include "Falling.h"
#include "SkyComponent.h"

#include <deki/Time.h>

#include <algorithm>

namespace DekiSky
{

RainComponent::RainComponent()
{
    // This package's rain.shader (its GUID comes from its path in the package).
    shader.guid = "294202ff-9ec3-b950-6e73-15659cf13de9";
    m_Mesh.layout = Deki3D::LayoutPNTC();
    m_Mesh.indexBytes = 2;
    m_Mesh.submeshes = &m_Part;
    m_Mesh.submeshCount = 1;
    m_Part.materialIndex = 0;
    m_Material.shading = Deki3D::ShadingModel::Unlit;
    // A streak shows from either side; it is too near for haze.
    m_Material.doubleSided = true;
    m_Material.hazed = false;
}

RainComponent::~RainComponent() = default;

float RainComponent::Heaviness() const
{
    const SkyComponent* sky = Falling::FirstInScene<SkyComponent>(GetOwner());
    const float heaviness = sky ? sky->ShownRain() : rain;
    return std::min(std::max(heaviness, 0.0f), 1.0f);
}

const Deki3D::Mesh3D* RainComponent::ProvideMesh()
{
    const float heaviness = Heaviness();
    if (heaviness <= 0.0f || !Falling::OnGpu(GetOwner()))
    {
        return nullptr;
    }
    const int count = std::min(std::max(drops, 1), Falling::kMost);
    if (m_Built != count)
    {
        if (!Falling::Build(count, m_Vertices, m_Indices, m_Mesh, m_Part))
        {
            return nullptr;
        }
        m_Built = count;
    }
    // uParams: how hard it rains, the box, how fast the drops fall.
    Falling::SetUpMesh(GetOwner(), shader.guid,
                       Deki::Vector3(heaviness, std::max(area, 1.0f), std::max(fallSpeed, 0.1f)), slant);
    // Falling drops need the next frame drawn.
    Deki::Time::NoteTimeDrivenFrame();
    return &m_Mesh;
}

const Deki3D::Mesh3D* RainComponent::ProvideMeshSeen(const Deki3D::MeshView& view, float pixelsAcross)
{
    (void)pixelsAcross;
    const Deki3D::Mesh3D* mesh = ProvideMesh();
    if (mesh)
    {
        // The box round the eye, where the shader puts the drops.
        const float half = std::max(area, 1.0f) * 0.5f + 2.0f;
        m_Mesh.boundsMin = view.eye - Deki::Vector3(half, half, half);
        m_Mesh.boundsMax = view.eye + Deki::Vector3(half, half, half);
    }
    return mesh;
}

const Deki3D::Material3D* RainComponent::ProvideMaterials(uint16_t& outCount)
{
    m_Material.opacity = std::min(std::max(opacity, 0.01f), 0.99f);
    outCount = 1;
    return &m_Material;
}

}  // namespace DekiSky
