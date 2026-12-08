#ifndef IDCOMPONENT_H
#define IDCOMPONENT_H

#include "Api.h"
#include "Core/UUID.h"

namespace Nova::Core::Scene::Components {

	struct NOVA_API IDComponent {
		UUID m_ID = 0;

		IDComponent() = default;
		IDComponent(UUID id) : m_ID(id) {}
	};
} // namespace Nova::Core::Scene::Components

#endif // IDCOMPONENT_H