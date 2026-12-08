#ifndef LIGHTCOMPONENT_H
#define LIGHTCOMPONENT_H

#include <memory>

#include "Api.h"
#include "Math/Light.h"

namespace Nova::Core::Scene::Components {

    struct NOVA_API LightComponent {
        std::shared_ptr<Math::Light> m_Light;

        LightComponent() = default;

        LightComponent(const std::shared_ptr<Math::Light>& light) : m_Light(light) {}
    };

} // namespace Nova::Core::Scene::Components

#endif // LIGHTCOMPONENT_H