#pragma once

#include "Compiler.h"
#include "wiGameplay.h"

#include <charconv>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

namespace bitforge::scripting
{
	struct ScriptVariableDefinition
	{
		Id member = 0;
		ValueType type = ValueType::Void;
		Scalar initial = 0;
		bool operator==(const ScriptVariableDefinition&) const = default;
	};
	using ScriptVariableDefinitions = std::map<Id, std::vector<ScriptVariableDefinition>>;

	inline bool CollectScriptVariableDefinitions(std::span<const Source* const> assets,
		ScriptVariableDefinitions& output)
	{
		ScriptVariableDefinitions result;
		for (const auto* asset : assets)
		{
			if (asset == nullptr || asset->id == 0 || asset->members.size() > 65536)
				return false;
			if (asset->kind != AssetKind::Class)
			{
				if (!asset->members.empty())
					return false;
				continue;
			}
			auto [definition, inserted] = result.emplace(asset->id, std::vector<ScriptVariableDefinition>{});
			if (!inserted)
				return false;
			for (const auto& [member_id, member] : asset->members)
			{
				if (member_id == 0 || member.kind != MemberKind::Variable)
					return false;
				ValueType type;
				if (member.type == "i32")
					type = ValueType::I32;
				else if (member.type == "bool")
					type = ValueType::Bool;
				else if (member.type == "f32")
					type = ValueType::F32;
				else
					return false;

				Scalar initial = 0;
				if (type == ValueType::I32)
				{
					const auto end = member.default_value.data() + member.default_value.size();
					const auto parsed = std::from_chars(member.default_value.data(), end, initial);
					if (member.default_value.empty() || parsed.ec != std::errc{} || parsed.ptr != end)
						return false;
				}
				else if (type == ValueType::Bool)
				{
					if (member.default_value == "true")
						initial = 1;
					else if (member.default_value != "false")
						return false;
				}
				else
				{
					float value = 0;
					const auto end = member.default_value.data() + member.default_value.size();
					const auto parsed = std::from_chars(member.default_value.data(), end, value, std::chars_format::general);
					if (member.default_value.empty() || parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(value))
						return false;
					initial = EncodeF32(value);
				}
				definition->second.push_back({member_id, type, initial});
			}
		}
		output = std::move(result);
		return true;
	}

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
				if (member.kind != MemberKind::Variable)
					return false;
				ValueType type;
				if (member.type == "i32")
					type = ValueType::I32;
				else if (member.type == "bool")
					type = ValueType::Bool;
				else if (member.type == "f32")
					type = ValueType::F32;
				else
					return false;
				const auto binding_type = ScriptVariableBindingTypeId(asset->id);
				if (member_id == 0 || binding_type == 0 ||
					!bindings.emplace(BindingId{binding_type, ScriptVariableReadBindingMemberId(member_id, type)},
						Signature{{}, type}).second ||
					!bindings.emplace(BindingId{binding_type, ScriptVariableWriteBindingMemberId(member_id, type)},
						Signature{{type}, ValueType::Void}).second)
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
				const auto read = BindingId{id, PropertyReadBindingMemberId(property.id)};
				const auto write = BindingId{id, PropertyWriteBindingMemberId(property.id)};
				if (!result.emplace(read, Signature{{}, ValueType::F32}).second ||
					!result.emplace(write, Signature{{ValueType::F32}, ValueType::Void}).second)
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
