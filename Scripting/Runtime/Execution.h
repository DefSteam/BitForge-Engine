#pragma once

#include "Scalar.h"
#include "SourceId.h"

#include <compare>
#include <cstddef>
#include <span>

namespace bitforge::scripting
{
	struct FunctionId
	{
		Id asset = 0;
		Id graph = 0;
		auto operator<=>(const FunctionId&) const = default;
	};

	struct SourceLocation
	{
		FunctionId function;
		Id node = 0;
		Id pin = 0;
		bool operator==(const SourceLocation&) const = default;
	};

	// A scalar holds an i32 or the canonical bool bits 0/1. The enclosing
	// register, argument, or immediate supplies its static type.
	using Scalar = std::int32_t;
	using Slot = std::uint32_t;
	inline constexpr Slot NoSlot = UINT32_MAX;

	struct BindingId
	{
		Id type = 0;
		Id member = 0;
		auto operator<=>(const BindingId&) const = default;
	};

	enum class Fault
	{
		None, InvalidEntry, InvalidArguments, InstructionLimit, StackLimit, Arithmetic, Native, Runtime
	};

	struct RunResult
	{
		Fault fault = Fault::None;
		Scalar value = 0;
		SourceLocation location;
	};

	struct NativeHost
	{
		void* context = nullptr;
		bool (*call)(void*, BindingId, std::span<const Scalar>, Scalar&) noexcept = nullptr;
	};
	// Internal bridge between engine actor lifecycle and the selected script
	// backend. Only scene-bound event entries are passed to this bridge.
	struct LifecycleBackend
	{
		void* context = nullptr;
		bool (*contains)(void*, FunctionId) noexcept = nullptr;
		RunResult (*invoke)(void*, FunctionId, NativeHost) noexcept = nullptr;
	};
}
