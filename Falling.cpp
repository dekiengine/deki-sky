#include "Falling.h"

#include "SkyComponent.h"
#include "SunPath.h"  // kDegrees

#include "deki-3d/Mesh3DBackend.h"  // NextRevision
#include "deki-3d/Mesh3DSettings.h"
#include "deki-3d/MeshComponent.h"

#include <algorithm>
#include <cmath>

namespace DekiSky
{
namespace Falling
{
namespace
{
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

bool OnGpu(const Deki::Object* owner)
{
#ifdef DEKI_CAPABILITY_OPENGL
    const Deki3D::Mesh3DSettings* settings = FirstInScene<Deki3D::Mesh3DSettings>(owner);
    return !settings || settings->renderer != Deki3D::Mesh3DRenderer::Software;
#else
    (void)owner;
    return false;
#endif
}

bool Build(int count, Deki::Buffer<Deki3D::VertexPNTC>& vertices, Deki::Buffer<uint16_t>& indices, Deki3D::Mesh3D& mesh,
           Deki3D::Submesh3D& part)
{
    count = std::min(std::max(count, 1), kMost);
    if (!vertices.Allocate(static_cast<size_t>(count) * 4, Deki::Memory::External) ||
        !indices.Allocate(static_cast<size_t>(count) * 6, Deki::Memory::External))
    {
        return false;
    }
    Deki3D::VertexPNTC* vertex = vertices.Data();
    uint16_t* index = indices.Data();
    for (int one = 0; one < count; ++one)
    {
        const Deki::Vector3 place(Spread(one * 3u + 1u), Spread(one * 3u + 2u), Spread(one * 3u + 3u));
        const float share = (static_cast<float>(one) + 0.5f) / static_cast<float>(count);
        const uint16_t first = static_cast<uint16_t>(one * 4);
        for (int corner = 0; corner < 4; ++corner)
        {
            vertex->position = place;
            vertex->normal = Deki::Vector3(corner < 2 ? 0.0f : 1.0f, (corner & 1) ? 1.0f : -1.0f, share);
            vertex->u = (corner & 1) ? 1.0f : 0.0f;
            vertex->v = corner < 2 ? 0.0f : 1.0f;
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
    mesh.vertices = vertices.Data();
    mesh.vertexCount = static_cast<uint32_t>(count) * 4;
    mesh.indices = indices.Data();
    mesh.indexCount = static_cast<uint32_t>(count) * 6;
    part.firstIndex = 0;
    part.indexCount = mesh.indexCount;
    mesh.revision = Deki3D::NextRevision();
    return true;
}

void SetUpMesh(Deki::Object* owner, const std::string& shaderGuid, const Deki::Vector3& params, float slant)
{
    Deki3D::MeshComponent* mesh = owner ? owner->GetComponent<Deki3D::MeshComponent>() : nullptr;
    if (!mesh)
    {
        return;
    }
    mesh->shading = Deki3D::ShadingModel::Unlit;
    mesh->castShadows = false;
    if (mesh->shader.guid != shaderGuid)
    {
        mesh->shader.guid = shaderGuid;
        mesh->shader.ptr = nullptr;
        mesh->shader.loadAttempted = false;
    }
    if (mesh->shaderParams != params)
    {
        mesh->shaderParams = params;
    }
    const SkyComponent* sky = FirstInScene<SkyComponent>(owner);
    const float direction = sky ? sky->windDirection * kDegrees : 0.0f;
    const float speed = sky ? sky->cloudSpeed * std::min(std::max(slant, 0.0f), 1.0f) : 0.0f;
    const auto byte = [](float v)
    { return static_cast<uint8_t>(std::lround(std::min(std::max(v, 0.0f), 1.0f) * 255.0f)); };
    const Deki::Color colour(byte(std::sin(direction) * 0.5f + 0.5f), byte(-std::cos(direction) * 0.5f + 0.5f),
                             byte(speed / kFastestWind), 255);
    if (mesh->shaderColor.r != colour.r || mesh->shaderColor.g != colour.g || mesh->shaderColor.b != colour.b)
    {
        mesh->shaderColor = colour;
    }
}

}  // namespace Falling
}  // namespace DekiSky
