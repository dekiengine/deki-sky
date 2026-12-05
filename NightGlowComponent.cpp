#include "NightGlowComponent.h"

#include "Falling.h"
#include "TimeOfDayComponent.h"

#include "deki-3d/MeshComponent.h"

#include <deki/Object.h>

#include <algorithm>
#include <cmath>

namespace DekiSky
{

float NightGlowComponent::Shown() const
{
    const TimeOfDayComponent* time = Falling::FirstInScene<TimeOfDayComponent>(GetOwner());
    const float night = time ? time->Night() : 0.0f;
    return std::min(std::max(byDay + (atNight - byDay) * night, 0.0f), 1.0f);
}

void NightGlowComponent::RuntimeUpdate(float deltaTime)
{
    (void)deltaTime;
    Deki3D::MeshComponent* mesh = GetOwner() ? GetOwner()->GetComponent<Deki3D::MeshComponent>() : nullptr;
    if (!mesh)
    {
        return;
    }
    mesh->tintColor.a = static_cast<uint8_t>(std::lround(Shown() * 255.0f));
}

}  // namespace DekiSky
