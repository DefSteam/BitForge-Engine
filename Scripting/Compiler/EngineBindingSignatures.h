#pragma once

#include "Compiler.h"
#include "EngineBindingTypes.h"
#include "ClassInheritance.h"
#include "ScriptObjectBindings.h"
#include "wiGameplay.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace bitforge::scripting
{
	inline bool ExtendScriptVariableBindings(std::span<const Source* const> assets, BindingSignatures& bindings)
	{
		for (const auto* asset : assets)
			if (asset == nullptr || asset->members.size() > 65536)
				return false;
		std::map<Id, std::vector<ClassVariableMember>> class_members;
		ClassInheritanceError inheritance_error;
		if (!ResolveClassInheritance(assets, class_members, inheritance_error))
			return false;
		for (const auto& [asset_id, members] : class_members)
		{
			for (const auto& inherited_member : members)
			{
				const Id member_id = inherited_member.id;
				const Member& member = *inherited_member.member;
				const auto type = ParsePinType(member.type);
				if (!type)
					return false;
				const auto binding_type = ScriptVariableBindingTypeId(asset_id);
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
			std::set<wi::gameplay::MemberId> seen_functions;
			std::set<wi::gameplay::MemberId> seen_properties;
			for (const wi::gameplay::TypeDescriptor* owner = type; owner != nullptr;
				owner = owner->base_type != 0 ? registry.FindType(owner->base_type) : nullptr)
			{
				for (const auto& member : owner->functions)
				{
					if (!seen_functions.insert(member.id).second)
						continue;
					std::vector<ValueType> parameters;
					parameters.reserve(member.parameters.size());
					for (const auto parameter : member.parameters)
					{
						const auto value_type = ScriptPropertyValueType(parameter);
						if (!value_type)
							return {};
						parameters.push_back(*value_type);
					}
					const auto return_type = member.has_result ? ScriptPropertyValueType(member.result_type) :
						std::optional<ValueType>{ValueType::Void};
					if (!return_type)
						return {};
					if (!result.emplace(BindingId{id, member.id},
						Signature{std::move(parameters), *return_type}).second)
						return {};
				}
				for (const auto& property : owner->properties)
				{
					if (!seen_properties.insert(property.id).second)
						continue;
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
		}
		return result;
	}

	inline BindingSignatures ExportActorCommands(const wi::gameplay::TypeRegistry& registry,
		std::span<const wi::gameplay::TypeId> receiver_types)
	{
		return ExportActorBindings(registry, receiver_types);
	}

	inline bool ExportProjectActorBindings(const wi::gameplay::TypeRegistry& registry,
		std::span<const Source* const> assets, std::span<const wi::gameplay::TypeId> default_receiver_types,
		BindingSignatures& bindings, ClassNativeTypes* effective_native_types = nullptr,
		ClassInheritanceError* inheritance_error = nullptr)
	{
		std::map<Id, std::vector<ClassVariableMember>> variables;
		ClassBaseAssets bases;
		ClassNativeTypes native_types;
		ClassInheritanceError local_error;
		if (!ResolveClassInheritance(assets, variables, local_error, &bases, &native_types))
		{
			if (inheritance_error != nullptr)
				*inheritance_error = std::move(local_error);
			return false;
		}

		std::set<wi::gameplay::TypeId> receiver_types(default_receiver_types.begin(), default_receiver_types.end());
		for (const auto& [asset, native_type] : native_types)
		{
			const auto source = std::ranges::find_if(assets, [asset](const Source* item) {
				return item != nullptr && item->id == asset;
			});
			if (source != assets.end() && (*source)->metadata.contains(NativeBaseClassMetadataKey))
			{
				const auto visual_bases = bases.find(asset);
				if (visual_bases != bases.end() && !visual_bases->second.empty())
				{
					const auto inherited = native_types.find(visual_bases->second.front());
					if (inherited != native_types.end() && inherited->second != 0 &&
						!registry.IsA(native_type, inherited->second))
					{
						local_error = {asset, "native_base must derive from the visual base class native type"};
						if (inheritance_error != nullptr)
							*inheritance_error = std::move(local_error);
						return false;
					}
				}
			}
			for (auto current = native_type; current != 0;)
			{
				const auto* descriptor = registry.FindType(current);
				if (descriptor == nullptr)
				{
					local_error = {asset, "native_base references an unregistered native type"};
					if (inheritance_error != nullptr)
						*inheritance_error = std::move(local_error);
					return false;
				}
				receiver_types.insert(current);
				current = descriptor->base_type;
			}
		}

		std::vector<wi::gameplay::TypeId> selected(receiver_types.begin(), receiver_types.end());
		bindings = ExportActorBindings(registry, selected);
		if (bindings.empty())
			return false;
		if (effective_native_types != nullptr)
			*effective_native_types = std::move(native_types);
		if (inheritance_error != nullptr)
			*inheritance_error = {};
		return true;
	}
}
