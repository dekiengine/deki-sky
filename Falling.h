#pragma once

// What Rain and Snow share: things falling through a box round the camera,
// one quad each, moved by their shader.

#include "deki-3d/Mesh3D.h"

#include <deki/Object.h>
#include <deki/Scene.h>
#include <deki/Vector.h>
#include <deki/providers/Buffer.h>

#include <cstdint>
#include <string>

namespace DekiSky
{
namespace Falling
{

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
/// draw solid, so nothing falls.
bool OnGpu(const Deki::Object* owner);

/// The most that fall: 16-bit indices, four corners each.
inline constexpr int kMost = 16383;

/// Makes the mesh for `count` falling things (at most kMost): four corners
/// each at a place in the unit box. The normal says which end (x, 0 or 1),
/// which side (y, -1 or 1) and from what share of the heaviest fall it falls
/// (z), evenly spread so a lighter fall is evenly thinner; u and v say where
/// the corner is on the quad, 0 to 1 across and along. False when there is
/// no memory.
bool Build(int count, Deki::Buffer<Deki3D::VertexPNTC>& vertices, Deki::Buffer<uint16_t>& indices, Deki3D::Mesh3D& mesh,
           Deki3D::Submesh3D& part);

/// Points the Mesh on `owner` at `shaderGuid`, unlit and casting no
/// shadows, with `params` as uParams and, as uColor, the scene's Sky's wind
/// times `slant` (red and green which way, blue how fast, 1 for kFastestWind).
void SetUpMesh(Deki::Object* owner, const std::string& shaderGuid, const Deki::Vector3& params, float slant);

/// The fastest wind the shaders are told of, in metres a second.
inline constexpr float kFastestWind = 40.0f;

}  // namespace Falling
}  // namespace DekiSky
