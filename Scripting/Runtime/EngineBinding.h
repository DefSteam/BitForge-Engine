#pragma once

#include "Execution.h"
#include "EngineBindingTypes.h"
#include "ScriptObjectBindings.h"
#include "wiGameplay.h"

#include <array>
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
		case ValueType::Object: return Stored::Object;
		case ValueType::StrongObject: return Stored::StrongObject;
		default: return std::nullopt;
		}
	}

	inline std::optional<ValueType> ScriptType(wi::gameplay::ActorScriptComponent::VariableType type,
		Id enum_type = 0, Id struct_type = 0) noexcept
	{
		using Stored = wi::gameplay::ActorScriptComponent::VariableType;
		switch (type)
		{
		case Stored::Bool: return ValueType::Bool;
		case Stored::I32: return ValueType::I32;
		case Stored::F32: return ValueType::F32;
		case Stored::U32: return ValueType::U32;
		case Stored::F64: return ValueType::F64;
		case Stored::I64: return ValueType::I64;
		case Stored::U64: return ValueType::U64;
		case Stored::String: return ValueType::String;
		case Stored::Enum:
			if (enum_type != 0 && enum_type < EnumTypeBit)
				return EnumType(enum_type);
			break;
		case Stored::Struct:
			if (struct_type != 0 && struct_type < StructTypeBit)
				return StructType(struct_type);
			break;
		case Stored::Object:
			return ValueType::Object;
		case Stored::StrongObject:
			return ValueType::StrongObject;
		}
		return std::nullopt;
	}

	inline Scalar FromStoredScriptValue(ValueType type, std::uint64_t payload) noexcept
	{
		return IsWideScalar(type) || type == ValueType::String || type == ValueType::Object ||
			type == ValueType::StrongObject ?
			EncodeU64(payload) : EncodeU32(static_cast<std::uint32_t>(payload));
	}

	inline std::uint64_t ToStoredScriptValue(ValueType type, Scalar value) noexcept
	{
		return IsWideScalar(type) || type == ValueType::String || type == ValueType::Object ||
			type == ValueType::StrongObject ?
			DecodeU64(value) : DecodeU32(value);
	}

	inline bool StoreStructField(const StructField& field, StringAccess strings, ObjectAccess objects,
		wi::gameplay::ActorScriptComponent::StructField& stored, std::size_t* bytes_left = nullptr,
		StrongObjectAccess strong_objects = {})
	{
		using Stored = wi::gameplay::ActorScriptComponent::VariableType;
		stored.id = field.id;
		if (IsEnumType(field.type))
		{
			stored.type = Stored::Enum;
			stored.enum_type = EnumTypeId(field.type);
			stored.value = DecodeU64(field.value);
			return stored.enum_type != 0 && stored.value != 0;
		}
		const auto type = StoredScriptType(field.type);
		if (!type)
			return false;
		stored.type = *type;
		if (field.type == ValueType::String)
		{
			std::string_view text;
			if (!strings.Read(field.value, text) || (bytes_left && text.size() > *bytes_left))
				return false;
			if (bytes_left)
				*bytes_left -= text.size();
			stored.text = text;
			return true;
		}
		if (field.type == ValueType::Object)
			return objects.ToEntity(field.value, stored.value);
		if (field.type == ValueType::StrongObject)
		{
			Scalar object = 0;
			return strong_objects.ToObject(field.value, object) && objects.ToEntity(object, stored.value);
		}
		if (!ValidScalar(field.type, field.value))
			return false;
		stored.value = ToStoredScriptValue(field.type, field.value);
		return true;
	}

	inline bool StoredStructMatches(std::span<const wi::gameplay::ActorScriptComponent::StructField> stored,
		ValueType type, StructSchema schema, Id& invalid_field) noexcept
	{
		const auto layout = schema.layout(schema.context, type);
		if (layout.empty() || layout.size() != stored.size())
			return false;
		for (std::size_t i = 0; i < stored.size(); ++i)
		{
			const auto& field = stored[i];
			const auto expected = layout[i];
			invalid_field = expected.id;
			if (field.id != expected.id || ScriptType(field.type, field.enum_type, field.struct_type) != expected.type)
				return false;
			if (IsEnumType(expected.type) && (!schema.valid_case || !schema.valid_case(schema.context, expected.type, field.value)))
				return false;
			if (IsStructType(expected.type) && !StoredStructMatches(field.fields, expected.type, schema, invalid_field))
				return false;
		}
		return true;
	}

	inline bool StoreStructDefault(const StructField& field, StructSchema schema, ObjectAccess objects,
		wi::gameplay::ActorScriptComponent::StructField& stored, std::size_t& budget, std::size_t depth,
		StrongObjectAccess strong_objects = {})
	{
		using Component = wi::gameplay::ActorScriptComponent;
		if (!IsStructType(field.type))
			return (!IsEnumType(field.type) ||
				(schema.valid_case && schema.valid_case(schema.context, field.type, DecodeU64(field.value)))) &&
				StoreStructField(field, {}, objects, stored, nullptr, strong_objects);

		const auto layout = schema.layout(schema.context, field.type);
		if (depth >= MaxStructDepth || layout.empty() || layout.size() > MaxStructFields || layout.size() > budget)
			return false;
		budget -= layout.size();
		stored.id = field.id;
		stored.type = Component::VariableType::Struct;
		stored.struct_type = StructTypeId(field.type);
		stored.fields.resize(layout.size());
		for (std::size_t i = 0; i < layout.size(); ++i)
			if (!StoreStructDefault(layout[i], schema, objects, stored.fields[i], budget, depth + 1, strong_objects))
				return false;
		return true;
	}

	inline bool LoadActorStructFields(std::span<const wi::gameplay::ActorScriptComponent::StructField> stored,
		ValueType type, StringAccess strings, StructAccess structs, ObjectAccess objects, Scalar& result,
		StrongObjectAccess strong_objects = {}) noexcept
	{
		std::array<StructField, MaxStructFields> fields;
		for (std::size_t i = 0; i < stored.size(); ++i)
		{
			const auto& field = stored[i];
			const auto field_type = ScriptType(field.type, field.enum_type, field.struct_type);
			if (!field_type)
				return false;
			auto value = IsEnumType(*field_type) ? EncodeU64(field.value) : FromStoredScriptValue(*field_type, field.value);
			if (*field_type == ValueType::String && !strings.Intern(field.text, value))
				return false;
			if (*field_type == ValueType::Object && !objects.FromEntity(field.value, value))
				return false;
			if (*field_type == ValueType::StrongObject)
			{
				Scalar object = 0;
				if (!objects.FromEntity(field.value, object) || !strong_objects.Create(object, value))
					return false;
			}
			if (IsStructType(*field_type) && !LoadActorStructFields(field.fields, *field_type, strings, structs, objects, value,
				strong_objects))
				return false;
			fields[i] = {field.id, *field_type, value};
		}
		return structs.Create(type, {fields.data(), stored.size()}, result);
	}

	inline bool LoadActorStruct(const wi::gameplay::ActorScriptComponent& actor, Id member, ValueType type,
		StringAccess strings, StructAccess structs, ObjectAccess objects, Scalar& result,
		StrongObjectAccess strong_objects = {}) noexcept
	{
		using Component = wi::gameplay::ActorScriptComponent;
		static_assert(Component::MaxStructFields == MaxStructFields && Component::MaxStructDepth == MaxStructDepth &&
			Component::MaxExpandedStructFields == MaxExpandedStructFields);
		std::span<const Component::StructField> stored;
		return actor.ReadStruct(member, StructTypeId(type), stored) &&
			LoadActorStructFields(stored, type, strings, structs, objects, result, strong_objects);
	}

	inline bool StoreActorStructFields(std::span<const wi::gameplay::ActorScriptComponent::StructField> prior,
		ValueType type, Scalar value, StringAccess strings, StructAccess structs, ObjectAccess objects,
		std::vector<wi::gameplay::ActorScriptComponent::StructField>& next, std::size_t& bytes_left,
		StrongObjectAccess strong_objects = {})
	{
		using Component = wi::gameplay::ActorScriptComponent;
		std::span<const StructField> fields;
		if (!structs.Read(type, value, fields) || fields.size() != prior.size())
			return false;
		next.resize(prior.size());
		for (std::size_t i = 0; i < fields.size(); ++i)
		{
			const auto& field = fields[i];
			if (field.id != prior[i].id || field.type != ScriptType(prior[i].type, prior[i].enum_type, prior[i].struct_type))
				return false;
			if (IsStructType(field.type))
			{
				next[i].id = field.id;
				next[i].type = Component::VariableType::Struct;
				next[i].struct_type = StructTypeId(field.type);
				if (!StoreActorStructFields(prior[i].fields, field.type, field.value, strings, structs, objects,
					next[i].fields, bytes_left, strong_objects))
					return false;
			}
			else if (!StoreStructField(field, strings, objects, next[i], &bytes_left, strong_objects))
				return false;
		}
		return true;
	}

	inline bool StoreActorStruct(wi::gameplay::ActorScriptComponent& actor, Id member, ValueType type, Scalar value,
		StringAccess strings, StructAccess structs, ObjectAccess objects = {}, StrongObjectAccess strong_objects = {}) noexcept
	{
		using Component = wi::gameplay::ActorScriptComponent;
		std::span<const Component::StructField> prior;
		if (!actor.ReadStruct(member, StructTypeId(type), prior))
			return false;
		try
		{
			std::vector<Component::StructField> next;
			auto bytes_left = Component::MaxStringBytes;
			return StoreActorStructFields(prior, type, value, strings, structs, objects, next, bytes_left, strong_objects) &&
				actor.WriteStruct(member, StructTypeId(type), std::move(next));
		}
		catch (...)
		{
			return false;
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
		StringAccess strings{};
		StructAccess structs{};
		ObjectAccess objects{};
		StrongObjectAccess strong_objects{};
		void* variable_binding_context = nullptr;
		bool (*accepts_variable_binding)(void*, Id actor_asset, Id binding_type) noexcept = nullptr;
		wi::gameplay::TypeId required_native_type = 0;

		NativeHost Host() noexcept;
	};

	inline wi::gameplay::NativeStringAccess MakeNativeStringAccess(StringAccess& strings) noexcept
	{
		return {&strings,
			[](void* context, std::uint64_t value) noexcept {
				std::string_view ignored;
				return static_cast<StringAccess*>(context)->Read(EncodeU64(value), ignored);
			},
			[](void* context, std::uint64_t value, const char*& bytes, std::size_t& length) noexcept {
				std::string_view text;
				if (!static_cast<StringAccess*>(context)->Read(EncodeU64(value), text))
					return false;
				bytes = text.data();
				length = text.size();
				return !text.empty();
			},
			[](void* context, const char* bytes, std::size_t length, std::uint64_t& value) noexcept {
				Scalar token = 0;
				if (bytes == nullptr || !static_cast<StringAccess*>(context)->Intern({bytes, length}, token))
					return false;
				value = DecodeU64(token);
				return true;
			}};
	}

	inline NativeHost ActorBinding::Host() noexcept
	{
		return {this, [](void* context, BindingId id, std::span<const Scalar> arguments, Scalar& result) noexcept
		{
			auto& binding = *static_cast<ActorBinding*>(context);
			if (!id.type || !id.member)
				return false;
			if (binding.required_native_type != 0 &&
				!binding.runtime.IsInstanceOf(binding.actor, binding.required_native_type))
				return false;
			if (id.type == SCRIPT_OBJECT_REFERENCE_BINDING_TYPE)
			{
				if (id.member == RETAIN_MANAGED_OBJECT_BINDING)
					return arguments.size() == 1 && binding.strong_objects.Create(arguments.front(), result);
				if (id.member == WEAKEN_MANAGED_OBJECT_BINDING)
					return arguments.size() == 1 && binding.strong_objects.ToObject(arguments.front(), result);
				return false;
			}
			const bool is_script_variable_binding = binding.script_asset != 0 &&
				(id.type == ScriptVariableBindingTypeId(binding.script_asset) ||
				(binding.accepts_variable_binding && binding.accepts_variable_binding(
					binding.variable_binding_context, binding.script_asset, id.type)));
			if (binding.script_instance && is_script_variable_binding)
			{
				if (binding.runtime.Resolve(binding.actor) == wi::ecs::INVALID_ENTITY)
					return false;
				for (const auto& variable : binding.script_instance->variables)
				{
					const auto stored_type = ScriptType(variable.type, variable.enum_type, variable.struct_type);
					if (!stored_type)
						return false;
					const auto type = *stored_type;
					if (id.member == ScriptVariableReadBindingMemberId(variable.id, type))
					{
						if (IsStructType(type))
							return arguments.empty() && LoadActorStruct(*binding.script_instance, variable.id, type,
								binding.strings, binding.structs, binding.objects, result, binding.strong_objects);
						if (type == ValueType::String)
						{
							std::string_view text;
							return arguments.empty() && binding.script_instance->ReadString(variable.id, text) &&
								binding.strings.Intern(text, result);
						}
						uint64_t payload = 0;
						if (type == ValueType::Object)
						{
							return !arguments.size() && binding.script_instance->ReadObject(variable.id, payload) &&
								binding.objects.FromEntity(payload, result);
						}
						if (type == ValueType::StrongObject)
						{
							Scalar object = 0;
						return arguments.empty() && binding.script_instance->ReadStrongObject(variable.id, payload) &&
							binding.objects.FromEntity(payload, object) && binding.strong_objects.Create(object, result);
						}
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
						if (IsStructType(type))
							return StoreActorStruct(*binding.script_instance, variable.id, type, arguments.front(),
								binding.strings, binding.structs, binding.objects, binding.strong_objects);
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
						if (type == ValueType::Object)
						{
							uint64_t entity = wi::ecs::INVALID_ENTITY;
							return binding.objects.ToEntity(arguments.front(), entity) &&
								binding.script_instance->WriteObject(variable.id, entity);
						}
						if (type == ValueType::StrongObject)
						{
							Scalar object = 0;
							uint64_t entity = wi::ecs::INVALID_ENTITY;
							return binding.strong_objects.ToObject(arguments.front(), object) &&
								binding.objects.ToEntity(object, entity) &&
								binding.script_instance->WriteStrongObject(variable.id, entity);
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
			for (const wi::gameplay::TypeDescriptor* owner = type; owner != nullptr;
				owner = owner->base_type != 0 ? binding.registry.FindType(owner->base_type) : nullptr)
			{
				for (const auto& property : owner->properties)
				{
					const auto value_type = ScriptPropertyValueType(property.type);
					if (!value_type)
						return false;
					if (id.member == PropertyReadBindingMemberId(property.id))
					{
						uint64_t value = 0;
						if (!arguments.empty() || !binding.runtime.ReadProperty(binding.actor, id.type,
							property.id, property.type, value))
							return false;
						result = FromStoredScriptValue(*value_type, value);
						return true;
					}
					if (id.member == PropertyWriteBindingMemberId(property.id))
					{
						return arguments.size() == 1 && ValidScalar(*value_type, arguments.front()) &&
							binding.runtime.WriteProperty(binding.actor, id.type, property.id, property.type,
							ToStoredScriptValue(*value_type, arguments.front()));
					}
				}
			}
			const auto* function = binding.registry.FindFunction(id.type, id.member);
			if (function == nullptr || arguments.size() != function->parameters.size() ||
				arguments.size() > wi::gameplay::MAX_NATIVE_FUNCTION_PARAMETERS)
				return false;
			std::array<std::uint64_t, wi::gameplay::MAX_NATIVE_FUNCTION_PARAMETERS> native_arguments{};
			for (std::size_t i = 0; i < arguments.size(); ++i)
			{
				const auto type = ScriptPropertyValueType(function->parameters[i]);
				const bool valid = type && (*type == ValueType::Object ? binding.objects.Valid(arguments[i]) :
					*type == ValueType::StrongObject ? binding.strong_objects.Valid(arguments[i]) :
					*type == ValueType::String ? [&]() {
						std::string_view ignored;
						return binding.strings.Read(arguments[i], ignored);
					}() :
					ValidScalar(*type, arguments[i]));
				if (!valid)
					return false;
				native_arguments[i] = ToStoredScriptValue(*type, arguments[i]);
			}
			std::uint64_t native_result = 0;
			if (!binding.runtime.Invoke(binding.actor, id.type, id.member,
				std::span<const std::uint64_t>{native_arguments.data(), arguments.size()}, native_result,
				MakeNativeStringAccess(binding.strings)))
				return false;
			if (function->has_result)
			{
				const auto type = ScriptPropertyValueType(function->result_type);
				if (!type)
					return false;
				result = FromStoredScriptValue(*type, native_result);
				if (*type == ValueType::Object && !binding.objects.Valid(result))
					return false;
				if (*type == ValueType::String)
				{
					std::string_view ignored;
					if (!binding.strings.Read(result, ignored))
						return false;
				}
			}
			return true;
		}, strings, structs, objects, strong_objects};
	}

	inline ObjectAccess MakeObjectAccess(wi::gameplay::ObjectRuntime& runtime) noexcept
	{
		return {&runtime,
			[](void* context, Scalar value) noexcept {
				return static_cast<wi::gameplay::ObjectRuntime*>(context)->IsObjectValueValid(DecodeU64(value));
			},
			[](void* context, uint64_t entity, Scalar& value) noexcept {
				const auto token = static_cast<wi::gameplay::ObjectRuntime*>(context)->ObjectValueForEntity(entity);
				if (entity != wi::ecs::INVALID_ENTITY && token == 0)
					return false;
				value = EncodeU64(token);
				return true;
			},
			[](void* context, Scalar value, uint64_t& entity) noexcept {
				entity = static_cast<wi::gameplay::ObjectRuntime*>(context)->ResolveObjectEntity(DecodeU64(value));
				return entity != wi::ecs::INVALID_ENTITY;
			}};
	}
}
