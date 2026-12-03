#pragma once

#include "Scalar.h"
#include "ScriptStrings.h"
#include "ScriptStructs.h"
#include "SourceId.h"

#include <atomic>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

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

	using Slot = std::uint32_t;
	inline constexpr Slot NoSlot = UINT32_MAX;

	struct BindingId
	{
		Id type = 0;
		Id member = 0;
		auto operator<=>(const BindingId&) const = default;
	};

	// Property accessors need distinct callable IDs while source graphs continue
	// to refer to the stable property ID. Exported IDs are checked for collisions.
	constexpr Id PropertyAccessorBindingMemberId(Id property, std::uint8_t access) noexcept
	{
		std::uint64_t hash = 14695981039346656037ull;
		for (const char character : std::string_view("bitforge.property.accessor"))
		{
			hash ^= static_cast<std::uint8_t>(character);
			hash *= 1099511628211ull;
		}
		for (unsigned shift = 0; shift < 64; shift += 8)
		{
			hash ^= static_cast<std::uint8_t>(property >> shift);
			hash *= 1099511628211ull;
		}
		hash ^= access;
		hash *= 1099511628211ull;
		return hash ? hash : 1;
	}
	constexpr Id PropertyReadBindingMemberId(Id property) noexcept
	{
		return PropertyAccessorBindingMemberId(property, 1);
	}
	constexpr Id PropertyWriteBindingMemberId(Id property) noexcept
	{
		return PropertyAccessorBindingMemberId(property, 2);
	}

	constexpr Id ScriptVariableBindingTypeId(Id asset) noexcept
	{
		std::uint64_t hash = 14695981039346656037ull;
		for (const char character : std::string_view("bitforge.script.variable.type"))
		{
			hash ^= static_cast<std::uint8_t>(character);
			hash *= 1099511628211ull;
		}
		for (unsigned shift = 0; shift < 64; shift += 8)
		{
			hash ^= static_cast<std::uint8_t>(asset >> shift);
			hash *= 1099511628211ull;
		}
		return hash ? hash : 1;
	}
	constexpr Id ScriptVariableAccessorBindingMemberId(Id member, std::uint8_t access, ValueType type) noexcept
	{
		std::uint64_t hash = 14695981039346656037ull;
		for (const char character : std::string_view("bitforge.script.variable.accessor"))
		{
			hash ^= static_cast<std::uint8_t>(character);
			hash *= 1099511628211ull;
		}
		for (unsigned shift = 0; shift < 64; shift += 8)
		{
			hash ^= static_cast<std::uint8_t>(member >> shift);
			hash *= 1099511628211ull;
		}
		hash ^= access;
		hash *= 1099511628211ull;
		hash ^= IsEnumType(type) ? UINT8_MAX : IsStructType(type) ? UINT8_MAX - 1 : static_cast<std::uint8_t>(type);
		hash *= 1099511628211ull;
		if (IsEnumType(type) || IsStructType(type))
		{
			const auto id = IsEnumType(type) ? EnumTypeId(type) : StructTypeId(type);
			for (unsigned shift = 0; shift < 64; shift += 8)
			{
				hash ^= static_cast<std::uint8_t>(id >> shift);
				hash *= 1099511628211ull;
			}
		}
		return hash ? hash : 1;
	}
	constexpr Id ScriptVariableReadBindingMemberId(Id member, ValueType type) noexcept
	{
		return ScriptVariableAccessorBindingMemberId(member, 1, type);
	}
	constexpr Id ScriptVariableWriteBindingMemberId(Id member, ValueType type) noexcept
	{
		return ScriptVariableAccessorBindingMemberId(member, 2, type);
	}

	enum class Fault
	{
		None, InvalidEntry, InvalidArguments, InstructionLimit, StackLimit, Arithmetic, Native, Runtime, Cancelled
	};

	struct RunResult
	{
		Fault fault = Fault::None;
		Scalar value = 0; // Typed payload, including a handle in the caller's string domain.
		SourceLocation location;
	};

	struct NativeHost
	{
		void* context = nullptr;
		// Arguments and result use Scalar payloads interpreted by the registered signature.
		bool (*call)(void*, BindingId, std::span<const Scalar>, Scalar&) noexcept = nullptr;
		StringAccess strings{};
		StructAccess structs{};
		ObjectAccess objects{};
		StrongObjectAccess strong_objects{};
	};
	// Class defaults are applied through the scene-owned component adapter. An
	// existing value with a matching type is preserved by the adapter.
	struct StructSchema
	{
		const void* context = nullptr;
		std::span<const StructField> (*layout)(const void*, ValueType) noexcept = nullptr;
		bool (*valid_case)(const void*, ValueType, Id) noexcept = nullptr;
	};

	struct VariableInitializer
	{
		void* context = nullptr;
		bool (*initialize)(void*, Id member, ValueType type, Scalar value) noexcept = nullptr;
		bool (*initialize_string)(void*, Id member, std::string_view bytes) noexcept = nullptr;
		bool (*initialize_enum)(void*, Id member, Id type, Id initial, std::span<const Id> cases) noexcept = nullptr;
		bool (*initialize_struct)(void*, Id member, Id type, StructSchema schema) noexcept = nullptr;
	};
	// Internal bridge between engine actor lifecycle and the selected script
	// backend. Only scene-bound event entries are passed to this bridge.
	struct LifecycleBackend
	{
		void* context = nullptr;
		bool (*contains)(void*, FunctionId) noexcept = nullptr;
		RunResult (*invoke)(void*, FunctionId, NativeHost) noexcept = nullptr;
		// Optional class-default initializer for a scene-owned actor-script instance.
		bool (*initialize)(void*, Id, VariableInitializer) noexcept = nullptr;
		// Authorizes field bindings compiled in an ancestor class on a derived actor.
		bool (*accepts_variable_binding)(void*, Id actor_asset, Id binding_type) noexcept = nullptr;
		// Effective registered native component required by this class, or zero.
		std::uint64_t (*native_base_type)(void*, Id asset) noexcept = nullptr;
	};
}
