#pragma once

#include "Execution.h"
#include "wiGameplay.h"

#include <optional>

namespace bitforge::scripting
{
	inline std::optional<wi::gameplay::ActorScriptComponent::VariableType> StoredScriptType(ValueType type) noexcept
	{
		using Stored = wi::gameplay::ActorScriptComponent::VariableType;
		switch (type)
		{
		case ValueType::Bool: return Stored::Bool;
		case ValueType::I32: return Stored::I32;
		case ValueType::F32: return Stored::F32;
		case ValueType::U32: return Stored::U32;
		default: return std::nullopt;
		}
	}

	// Registered gameplay callbacks and reflected properties use the owner's
	// generation-checked actor handle on the scene thread.
	struct ActorBinding
	{
		wi::gameplay::ObjectRuntime& runtime;
		wi::gameplay::ObjectHandle actor;
		const wi::gameplay::TypeRegistry& registry;
		wi::gameplay::ActorScriptComponent* script_instance = nullptr;
		Id script_asset = 0;

		NativeHost Host() noexcept;
	};

	inline NativeHost ActorBinding::Host() noexcept
	{
		return {this, [](void* context, BindingId id, std::span<const Scalar> arguments, Scalar& result) noexcept
		{
			auto& binding = *static_cast<ActorBinding*>(context);
			if (!id.type || !id.member)
				return false;
			if (binding.script_instance && binding.script_asset != 0 &&
				id.type == ScriptVariableBindingTypeId(binding.script_asset))
			{
				if (binding.runtime.Resolve(binding.actor) == wi::ecs::INVALID_ENTITY)
					return false;
				for (const auto& variable : binding.script_instance->variables)
				{
					ValueType type;
					switch (variable.type)
					{
					case wi::gameplay::ActorScriptComponent::VariableType::Bool: type = ValueType::Bool; break;
					case wi::gameplay::ActorScriptComponent::VariableType::I32: type = ValueType::I32; break;
					case wi::gameplay::ActorScriptComponent::VariableType::F32: type = ValueType::F32; break;
					case wi::gameplay::ActorScriptComponent::VariableType::U32: type = ValueType::U32; break;
					default: return false;
					}
					if (id.member == ScriptVariableReadBindingMemberId(variable.id, type))
					{
						uint64_t payload = 0;
						if (!arguments.empty() || !binding.script_instance->ReadVariable(variable.id, variable.type, payload))
							return false;
						result = type == ValueType::Bool ? static_cast<Scalar>(payload) :
							std::bit_cast<Scalar>(static_cast<uint32_t>(payload));
						return true;
					}
					if (id.member == ScriptVariableWriteBindingMemberId(variable.id, type))
					{
						if (arguments.size() != 1 || (type == ValueType::Bool && arguments.front() != 0 && arguments.front() != 1))
							return false;
						const uint64_t payload = type == ValueType::Bool ? static_cast<uint64_t>(arguments.front()) :
							static_cast<uint64_t>(std::bit_cast<uint32_t>(arguments.front()));
						return binding.script_instance->WriteVariable(variable.id, variable.type, payload);
					}
				}
				return false;
			}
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
