#pragma once

#include "Compiler.h"
#include "wiGameplay.h"

namespace bitforge::scripting
{
	// Engine registration remains the authority for callable member identities.
	// Export just the explicit receiver types the host allows scripts to use.
	inline BindingSignatures ExportActorCommands(const wi::gameplay::TypeRegistry& registry,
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
				result.try_emplace(BindingId{id, member.id});
		}
		return result;
	}
}
