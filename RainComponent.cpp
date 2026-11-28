#include "RainComponent.h"

#include "SkyComponent.h"
#include "SunPath.h"  // kDegrees

#include "deki-3d/Mesh3DBackend.h"  // NextRevision
#include "deki-3d/Mesh3DSettings.h"
#include "deki-3d/MeshComponent.h"

#include <deki/Object.h>
#include <deki/Scene.h>
#include <deki/Time.h>

#include <algorithm>
#include <cmath>

namespace DekiSky
{
namespace
{
// The fastest wind the rain shader is told of, in metres a second.
constexpr float kFastestRainWind = 40.0f;

/// The first T in `anyObject`'s scene.
template <typename T>
const T* FirstInScene(const Deki::Object* anyObject)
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

/// Whether meshes are drawn on the GPU: in software see-through materials
/// draw solid, so there is no rain.
bool RainsOnGpu(const Deki::Object* owner)
{
#ifdef DEKI_CAPABILITY_OPENGL
    const Deki3D::Mesh3DSettings* settings = FirstInScene<Deki3D::Mesh3DSettings>(owner);
    return !settings || settings->renderer != Deki3D::Mesh3DRenderer::Software;
#else
    (void)owner;
    return false;
#endif
}

/// A number from 0 to 1 for `n`, the same each time.
float Spread(uint32_t n)
{
    n ^= n >> 16;
    n *= 0x7FEB352Du;
    n ^= n >> 15;
    n *= 0x846CA68Bu;
    n ^= n >> 16;
    return static_cast<float>(n & 0xFFFFFF) / 16777216.0f;
}
}  // namespace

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
    const SkyComponent* sky = FirstInScene<SkyComponent>(GetOwner());
    const float heaviness = sky ? sky->ShownRain() : rain;
    return std::min(std::max(heaviness, 0.0f), 1.0f);
}

bool RainComponent::Build(int count)
{
    // 16-bit indices: four corners a drop.
    count = std::min(std::max(count, 1), 16383);
    if (!m_Vertices.Allocate(static_cast<size_t>(count) * 4, Deki::Memory::External) ||
        !m_Indices.Allocate(static_cast<size_t>(count) * 6, Deki::Memory::External))
    {
        return false;
    }
    Deki3D::VertexPNTC* vertex = m_Vertices.Data();
    uint16_t* index = m_Indices.Data();
    for (int drop = 0; drop < count; ++drop)
    {
        // Its place in the unit box, and from what share of the heaviest
        // rain it falls: evenly spread, so lighter rain is evenly thinner.
        const Deki::Vector3 place(Spread(drop * 3u + 1u), Spread(drop * 3u + 2u), Spread(drop * 3u + 3u));
        const float share = (static_cast<float>(drop) + 0.5f) / static_cast<float>(count);
        const uint16_t first = static_cast<uint16_t>(drop * 4);
        for (int corner = 0; corner < 4; ++corner)
        {
            // normal: which end (0 the head, 1 the tail), which side, the share.
            vertex->position = place;
            vertex->normal = Deki::Vector3(corner < 2 ? 0.0f : 1.0f, (corner & 1) ? 1.0f : -1.0f, share);
            vertex->u = 0.0f;
            vertex->v = 0.0f;
            vertex->color = 0xFFFFFFFFu;
            ++vertex;
        }
        *index++ = first;
        *index++ = static_cast<uint16_t>(first + 1);
        *index++ = static_cast<uint16_t>(first + 3);
        *index++ = first;
        *index++ = static_cast<uint16_t>(first + 3);
        *index++ = static_cast<uint16_t>(first + 2);
    }
    m_Mesh.vertices = m_Vertices.Data();
    m_Mesh.vertexCount = static_cast<uint32_t>(count) * 4;
    m_Mesh.indices = m_Indices.Data();
    m_Mesh.indexCount = static_cast<uint32_t>(count) * 6;
    m_Part.firstIndex = 0;
    m_Part.indexCount = m_Mesh.indexCount;
    m_Mesh.revision = Deki3D::NextRevision();
    m_Built = count;
    return true;
}

void RainComponent::SetUpMesh(float heaviness)
{
    Deki3D::MeshComponent* mesh = GetOwner() ? GetOwner()->GetComponent<Deki3D::MeshComponent>() : nullptr;
    if (!mesh)
    {
        return;
    }
    mesh->shading = Deki3D::ShadingModel::Unlit;
    mesh->castShadows = false;
    if (mesh->shader.guid != shader.guid)
    {
        mesh->shader.guid = shader.guid;
        mesh->shader.ptr = nullptr;
        mesh->shader.loadAttempted = false;
    }
    // uParams: how hard it rains, the box, how fast the drops fall.
    const Deki::Vector3 params(heaviness, std::max(area, 1.0f), std::max(fallSpeed, 0.1f));
    if (mesh->shaderParams != params)
    {
        mesh->shaderParams = params;
    }
    // uColor: which way the wind blows (red, green, x and z) and how fast
    // (blue, 1 for kFastestRainWind), from the Sky's.
    const SkyComponent* sky = FirstInScene<SkyComponent>(GetOwner());
    const float direction = sky ? sky->windDirection * kDegrees : 0.0f;
    const float speed = sky ? sky->cloudSpeed * std::min(std::max(slant, 0.0f), 1.0f) : 0.0f;
    const auto byte = [](float v)
    { return static_cast<uint8_t>(std::lround(std::min(std::max(v, 0.0f), 1.0f) * 255.0f)); };
    const Deki::Color colour(byte(std::sin(direction) * 0.5f + 0.5f), byte(-std::cos(direction) * 0.5f + 0.5f),
                             byte(speed / kFastestRainWind), 255);
    if (mesh->shaderColor.r != colour.r || mesh->shaderColor.g != colour.g || mesh->shaderColor.b != colour.b)
    {
        mesh->shaderColor = colour;
    }
}

const Deki3D::Mesh3D* RainComponent::ProvideMesh()
{
    const float heaviness = Heaviness();
    if (heaviness <= 0.0f || !RainsOnGpu(GetOwner()))
    {
        return nullptr;
    }
    if (m_Built != std::min(std::max(drops, 1), 16383) && !Build(drops))
    {
        return nullptr;
    }
    SetUpMesh(heaviness);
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
