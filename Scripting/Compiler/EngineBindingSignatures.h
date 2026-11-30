#pragma once

#include "Compiler.h"
#include "wiGameplay.h"

namespace bitforge::scripting
{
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
