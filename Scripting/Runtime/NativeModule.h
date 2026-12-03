#pragma once

#include "wiGameplay.h"

#include <span>
#include <string_view>

namespace bitforge::scripting
{
	// Project module sources are statically linked into the configured CLI,
	// editor, and game targets. Their registration callback code therefore shares
	// the host engine ABI and remains loaded for the host's lifetime.
	bool RegisterProjectNativeModules(wi::gameplay::TypeRegistry& registry,
		std::span<const std::string_view> requested) noexcept;
	bool RegisterAllProjectNativeModules(wi::gameplay::TypeRegistry& registry) noexcept;

	inline bool HasProjectNativeModules(const wi::gameplay::TypeRegistry& registry,
		std::span<const std::string_view> requested) noexcept
	{
		for (const auto name : requested)
			if (!registry.HasModule(wi::gameplay::StableId(name), name))
				return false;
		return true;
	}
}

// Each `native-module "Name" "path.cpp"` project record names one source
// file implementing this symbol. The generated project module table invokes
// it explicitly during registry startup.
#define BITFORGE_NATIVE_MODULE(name) \
	bool RegisterBitForgeNativeModule_##name(::wi::gameplay::TypeRegistry& registry) noexcept
