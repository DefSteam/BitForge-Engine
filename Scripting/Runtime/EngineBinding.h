#pragma once

#include "Execution.h"
#include "wiGameplay.h"

namespace bitforge::scripting
{
	// Registered gameplay callbacks and reflected properties use the owner's
	// generation-checked actor handle on the scene thread.
	struct ActorBinding
	{
		wi::gameplay::ObjectRuntime& runtime;
		wi::gameplay::ObjectHandle actor;
		const wi::gameplay::TypeRegistry& registry;

		NativeHost Host() noexcept;
	};

	inline NativeHost ActorBinding::Host() noexcept
	{
		return {this, [](void* context, BindingId id, std::span<const Scalar> arguments, Scalar& result) noexcept
		{
			auto& binding = *static_cast<ActorBinding*>(context);
			if (!id.type || !id.member)
				return false;
			const auto* type = binding.registry.FindType(id.type);
			if (!type)
				return false;
			for (const auto& property : type->properties)
			{
				if (id.member == PropertyReadBindingMemberId(property.id))
				{
					float value = 0;
					if (!arguments.empty() || !binding.runtime.ReadFloat(binding.actor, id.type, property.id, value))
						return false;
					result = EncodeF32(value);
					return true;
				}
				if (id.member == PropertyWriteBindingMemberId(property.id))
				{
					return arguments.size() == 1 && binding.runtime.WriteFloat(binding.actor, id.type,
						property.id, DecodeF32(arguments.front()));
				}
			}
			return arguments.empty() && binding.runtime.Invoke(binding.actor, id.type, id.member);
		}};
	}
}
