#pragma once

#include "DebugOperation.h"

#include <type_traits>

namespace bitforge::scripting
{
	// This protocol is private to Debug builds. No ownership or C++ container
	// crosses the module boundary. Calls carry a host-owned snapshot context.
	inline constexpr std::uint64_t PatchABI = 0x4246534352495009ull;
	inline constexpr char PatchSymbol[] = "bitforge_script_patch_v9";

	struct PatchHost
	{
		void* context = nullptr;
		RunResult (*script)(void*, FunctionId, const Scalar*, std::size_t, SourceLocation) noexcept = nullptr;
		bool (*native)(void*, BindingId, const Scalar*, std::size_t, Scalar*) noexcept = nullptr;
		DebugOperationHooks operations;
		StringAccess strings{};
		StructAccess structs{};
		ObjectAccess objects{};
		StrongObjectAccess strong_objects{};
	};

	using PatchEntry = RunResult (*)(PatchHost, const Scalar*, std::size_t) noexcept;

	struct PatchFunction
	{
		FunctionId id;
		PatchEntry entry;
	};

	struct PatchManifest
	{
		std::uint64_t abi;
		std::uint64_t generation;
		std::size_t count;
		const PatchFunction* functions;
	};

	using ReadPatchManifest = const PatchManifest* (*)() noexcept;

	static_assert(std::is_standard_layout_v<PatchManifest> && std::is_trivially_copyable_v<PatchManifest>);
	static_assert(std::is_standard_layout_v<PatchHost> && std::is_trivially_copyable_v<PatchHost>);
	static_assert(std::is_standard_layout_v<RunResult> && std::is_trivially_copyable_v<RunResult>);
}
