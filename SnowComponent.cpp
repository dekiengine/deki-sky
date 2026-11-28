#include "SnowComponent.h"

#include "Falling.h"
#include "SkyComponent.h"

#include <deki/Time.h>

#include <algorithm>

namespace DekiSky
{

SnowComponent::SnowComponent()
{
    // This package's snow.shader (its GUID comes from its path in the package).
    shader.guid = "d3c55ee2-f13a-f02c-f858-0f5094582792";
    m_Mesh.layout = Deki3D::LayoutPNTC();
    m_Mesh.indexBytes = 2;
    m_Mesh.submeshes = &m_Part;
    m_Mesh.submeshCount = 1;
    m_Part.materialIndex = 0;
    m_Material.shading = Deki3D::ShadingModel::Unlit;
    // A flake shows from either side; it is too near for haze.
    m_Material.doubleSided = true;
    m_Material.hazed = false;
}

SnowComponent::~SnowComponent() = default;

float SnowComponent::Heaviness() const
{
    const SkyComponent* sky = Falling::FirstInScene<SkyComponent>(GetOwner());
    const float heaviness = sky ? sky->ShownSnow() : snow;
    return std::min(std::max(heaviness, 0.0f), 1.0f);
}

const Deki3D::Mesh3D* SnowComponent::ProvideMesh()
{
    const float heaviness = Heaviness();
    if (heaviness <= 0.0f || !Falling::OnGpu(GetOwner()))
    {
        return nullptr;
    }
    const int count = std::min(std::max(flakes, 1), Falling::kMost);
    if (m_Built != count)
    {
        if (!Falling::Build(count, m_Vertices, m_Indices, m_Mesh, m_Part))
        {
            return nullptr;
        }
        m_Built = count;
    }
    // uParams: how hard it snows, the box, how fast the flakes fall.
    Falling::SetUpMesh(GetOwner(), shader.guid,
                       Deki::Vector3(heaviness, std::max(area, 1.0f), std::max(fallSpeed, 0.1f)), slant);
    // Falling flakes need the next frame drawn.
    Deki::Time::NoteTimeDrivenFrame();
    return &m_Mesh;
}

const Deki3D::Mesh3D* SnowComponent::ProvideMeshSeen(const Deki3D::MeshView& view, float pixelsAcross)
{
    (void)pixelsAcross;
    const Deki3D::Mesh3D* mesh = ProvideMesh();
    if (mesh)
    {
        // The box round the eye, where the shader puts the flakes.
        const float half = std::max(area, 1.0f) * 0.5f + 2.0f;
        m_Mesh.boundsMin = view.eye - Deki::Vector3(half, half, half);
        m_Mesh.boundsMax = view.eye + Deki::Vector3(half, half, half);
    }
    return mesh;
}

const Deki3D::Material3D* SnowComponent::ProvideMaterials(uint16_t& outCount)
{
    m_Material.opacity = std::min(std::max(opacity, 0.01f), 0.99f);
    outCount = 1;
    return &m_Material;
}

}  // namespace DekiSky
