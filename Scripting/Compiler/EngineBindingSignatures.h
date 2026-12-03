#pragma once

#include "Compiler.h"
#include "EngineBindingTypes.h"
#include "ScriptObjectBindings.h"
#include "wiGameplay.h"

namespace bitforge::scripting
{
	inline bool ExtendScriptVariableBindings(std::span<const Source* const> assets, BindingSignatures& bindings)
	{
		for (const auto* asset : assets)
		{
			if (asset == nullptr || asset->kind != AssetKind::Class)
				continue;
			if (asset->id == 0 || asset->members.size() > 65536)
				return false;
			for (const auto& [member_id, member] : asset->members)
			{
				if (member.kind == MemberKind::Enum || member.kind == MemberKind::Struct)
					continue;
				if (member.kind != MemberKind::Variable)
					return false;
				const auto type = ParsePinType(member.type);
				if (!type)
					return false;
				const auto binding_type = ScriptVariableBindingTypeId(asset->id);
				if (member_id == 0 || binding_type == 0 ||
					!bindings.emplace(BindingId{binding_type, ScriptVariableReadBindingMemberId(member_id, *type)},
						Signature{{}, *type}).second ||
					!bindings.emplace(BindingId{binding_type, ScriptVariableWriteBindingMemberId(member_id, *type)},
						Signature{{*type}, ValueType::Void}).second)
					return false;
			}
		}
		return true;
	}

	// Engine registration remains the authority for member identities. Export
	// only the explicit receiver types the host allows scripts to use.
	inline BindingSignatures ExportActorBindings(const wi::gameplay::TypeRegistry& registry,
		std::span<const wi::gameplay::TypeId> receiver_types)
	{
		BindingSignatures result;
		if (!registry.IsFrozen())
			return result;
		if (!result.emplace(BindingId{SCRIPT_OBJECT_REFERENCE_BINDING_TYPE, RETAIN_MANAGED_OBJECT_BINDING},
			Signature{{ValueType::Object}, ValueType::StrongObject}).second ||
			!result.emplace(BindingId{SCRIPT_OBJECT_REFERENCE_BINDING_TYPE, WEAKEN_MANAGED_OBJECT_BINDING},
				Signature{{ValueType::StrongObject}, ValueType::Object}).second)
			return {};
		for (const auto id : receiver_types)
		{
			const auto* type = registry.FindType(id);
			if (!type)
				continue;
			for (const auto& member : type->functions)
				if (!result.emplace(BindingId{id, member.id}, Signature{}).second)
					return {};
			for (const auto& property : type->properties)
			{
				const auto value_type = ScriptPropertyValueType(property.type);
				if (!value_type)
					return {};
				const auto read = BindingId{id, PropertyReadBindingMemberId(property.id)};
				const auto write = BindingId{id, PropertyWriteBindingMemberId(property.id)};
				if (!result.emplace(read, Signature{{}, *value_type}).second ||
					!result.emplace(write, Signature{{*value_type}, ValueType::Void}).second)
					return {};
			}
		}
		return result;
	}

	inline BindingSignatures ExportActorCommands(const wi::gameplay::TypeRegistry& registry,
		std::span<const wi::gameplay::TypeId> receiver_types)
	{
		return ExportActorBindings(registry, receiver_types);
	}
}
