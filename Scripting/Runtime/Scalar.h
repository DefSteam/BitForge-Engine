#pragma once

#include <bit>
#include <cstdint>
#include <limits>

namespace bitforge::scripting
{
	enum class ValueType : std::uint8_t { Void, Bool, I32, F32 };
	enum class Binary : std::uint8_t { Add, Subtract, Multiply, Divide, Equal, Less };
	using Scalar = std::int32_t;

	static_assert(sizeof(float) == sizeof(Scalar) && std::numeric_limits<float>::is_iec559,
		"BitForge f32 requires IEEE-754 binary32");

	// Scalar transports f32 values as their IEEE-754 binary32 bit patterns. The
	// static ValueType on a register, parameter, or result defines the meaning.
	constexpr Scalar EncodeF32(float value) noexcept { return std::bit_cast<Scalar>(value); }
	constexpr float DecodeF32(Scalar value) noexcept { return std::bit_cast<float>(value); }

	// Both execution backends use these checked integer semantics. A failure
	// leaves the destination untouched. Division rounds toward zero.
	constexpr bool IntegerArithmetic(Binary op, std::int32_t a, std::int32_t b, std::int32_t& result)
	{
		std::int64_t wide = 0;
		switch (op)
		{
		case Binary::Add: wide = std::int64_t(a) + b; break;
		case Binary::Subtract: wide = std::int64_t(a) - b; break;
		case Binary::Multiply: wide = std::int64_t(a) * b; break;
		case Binary::Divide:
			if (b == 0)
				return false;
			wide = std::int64_t(a) / b;
			break;
		default: return false;
		}
		if (wide < std::numeric_limits<std::int32_t>::min() || wide > std::numeric_limits<std::int32_t>::max())
			return false;
		result = static_cast<std::int32_t>(wide);
		return true;
	}

	inline bool FloatArithmetic(Binary op, float a, float b, float& result) noexcept
	{
		switch (op)
		{
		case Binary::Add: result = a + b; return true;
		case Binary::Subtract: result = a - b; return true;
		case Binary::Multiply: result = a * b; return true;
		case Binary::Divide: result = a / b; return true;
		default: return false;
		}
	}

	inline bool FloatArithmetic(Binary op, Scalar a, Scalar b, Scalar& result) noexcept
	{
		float value;
		if (!FloatArithmetic(op, DecodeF32(a), DecodeF32(b), value))
			return false;
		result = EncodeF32(value);
		return true;
	}
}
