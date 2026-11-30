#pragma once

#include "Execution.h"
#include "wiGameplay.h"

namespace bitforge::scripting
{
	// The engine's registered legacy gameplay callbacks expose success/failure.
	// They are main-thread commands with an implicit, generation-checked receiver.
	struct ActorBinding
	{
		wi::gameplay::ObjectRuntime& runtime;
		wi::gameplay::ObjectHandle actor;

		NativeHost Host() noexcept;
	};

	inline NativeHost ActorBinding::Host() noexcept
	{
		return {this, [](void* context, BindingId id, std::span<const Scalar> arguments, Scalar&) noexcept
		{
			auto& binding = *static_cast<ActorBinding*>(context);
			return id.type && id.member && arguments.empty() &&
				binding.runtime.Invoke(binding.actor, id.type, id.member);
		}};
	}
}
