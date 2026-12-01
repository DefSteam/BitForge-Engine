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
		case ValueType::F64: return Stored::F64;
		case ValueType::I64: return Stored::I64;
		case ValueType::U64: return Stored::U64;
		case ValueType::U32: return Stored::U32;
		case ValueType::String: return Stored::String;
		default: return std::nullopt;
		}
	}

	inline Scalar FromStoredScriptValue(ValueType type, std::uint64_t payload) noexcept
	{
		return IsWideScalar(type) ? EncodeU64(payload) : EncodeU32(static_cast<std::uint32_t>(payload));
	}

	inline std::uint64_t ToStoredScriptValue(ValueType type, Scalar value) noexcept
	{
		return IsWideScalar(type) ? DecodeU64(value) : DecodeU32(value);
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
		StringAccess strings{};
		StructAccess structs{};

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
					case wi::gameplay::ActorScriptComponent::VariableType::F64: type = ValueType::F64; break;
					case wi::gameplay::ActorScriptComponent::VariableType::I64: type = ValueType::I64; break;
					case wi::gameplay::ActorScriptComponent::VariableType::U64: type = ValueType::U64; break;
					case wi::gameplay::ActorScriptComponent::VariableType::String: type = ValueType::String; break;
					case wi::gameplay::ActorScriptComponent::VariableType::Enum:
						if (variable.enum_type == 0 || variable.enum_type >= EnumTypeBit)
							return false;
						type = EnumType(variable.enum_type);
						break;
					case wi::gameplay::ActorScriptComponent::VariableType::U32: type = ValueType::U32; break;
					default: return false;
					}
					if (id.member == ScriptVariableReadBindingMemberId(variable.id, type))
					{
						if (type == ValueType::String)
						{
							std::string_view text;
							return arguments.empty() && binding.script_instance->ReadString(variable.id, text) &&
								binding.strings.Intern(text, result);
						}
						uint64_t payload = 0;
						if (IsEnumType(type))
						{
							if (!arguments.empty() || !binding.script_instance->ReadEnum(variable.id, EnumTypeId(type), payload))
								return false;
							result = EncodeU64(payload);
							return true;
						}
						if (!arguments.empty() || !binding.script_instance->ReadVariable(variable.id, variable.type, payload))
							return false;
						result = FromStoredScriptValue(type, payload);
						return true;
					}
					if (id.member == ScriptVariableWriteBindingMemberId(variable.id, type))
					{
						if (arguments.size() != 1)
							return false;
						if (IsEnumType(type))
							return binding.script_instance->WriteEnum(variable.id, EnumTypeId(type), DecodeU64(arguments.front()));
						if (type == ValueType::String)
						{
							std::string_view text;
							if (!binding.strings.Read(arguments.front(), text))
								return false;
							try
							{
								return binding.script_instance->WriteString(variable.id, std::string(text));
							}
							catch (...)
							{
								return false;
							}
						}
						if (!ValidScalar(type, arguments.front()))
							return false;
						const auto payload = ToStoredScriptValue(type, arguments.front());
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
					return arguments.size() == 1 && ValidScalar(ValueType::F32, arguments.front()) &&
						binding.runtime.WriteFloat(binding.actor, id.type,
						property.id, DecodeF32(arguments.front()));
				}
			}
			return arguments.empty() && binding.runtime.Invoke(binding.actor, id.type, id.member);
		}, strings, structs};
	}
}
