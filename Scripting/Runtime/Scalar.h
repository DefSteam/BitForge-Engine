#pragma once

#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

namespace bitforge::scripting
{
	enum class ValueType : std::uint8_t { Void, Bool, I32, F32, U32 };
	enum class Binary : std::uint8_t { Add, Subtract, Multiply, Divide, Equal, Less };
	using Scalar = std::int32_t;

	static_assert(sizeof(float) == sizeof(Scalar) && std::numeric_limits<float>::is_iec559,
		"BitForge f32 requires IEEE-754 binary32");

	// Scalar transports f32 values as their IEEE-754 binary32 bit patterns. The
	// static ValueType on a register, parameter, or result defines the meaning.
	constexpr Scalar EncodeF32(float value) noexcept { return std::bit_cast<Scalar>(value); }
	constexpr float DecodeF32(Scalar value) noexcept { return std::bit_cast<float>(value); }
	constexpr Scalar EncodeU32(std::uint32_t value) noexcept { return std::bit_cast<Scalar>(value); }
	constexpr std::uint32_t DecodeU32(Scalar value) noexcept { return std::bit_cast<std::uint32_t>(value); }

	constexpr bool IsNumeric(ValueType type) noexcept
	{
		return type == ValueType::I32 || type == ValueType::U32 || type == ValueType::F32;
	}

	constexpr bool CanConvertNumeric(ValueType from, ValueType to) noexcept
	{
		return from != to && IsNumeric(from) && IsNumeric(to);
	}

	enum class NumericConversion { Explicit, Exact };

	// Explicit casts allow rounding to f32 and truncation toward zero to
	// integers. Exact conversion also preserves signed zero for reload safety.
	// Both modes check bounds before any narrowing integer cast.
	inline bool ConvertNumeric(ValueType from, ValueType to, Scalar input, Scalar& result,
		NumericConversion mode = NumericConversion::Explicit) noexcept
	{
		if (!CanConvertNumeric(from, to))
			return false;
		double value = input;
		if (from == ValueType::F32)
			value = DecodeF32(input);
		else if (from == ValueType::U32)
			value = DecodeU32(input);

		const bool exact = mode == NumericConversion::Exact;
		if (!std::isfinite(value) || (exact && value == 0.0 && std::signbit(value)))
			return false;
		if (to == ValueType::F32)
		{
			const float narrowed = static_cast<float>(value);
			if (exact && static_cast<double>(narrowed) != value)
				return false;
			result = EncodeF32(narrowed);
			return true;
		}

		const double whole = std::trunc(value);
		if (exact && whole != value)
			return false;
		if (to == ValueType::U32)
		{
			if (whole < 0.0 || whole > std::numeric_limits<std::uint32_t>::max())
				return false;
			result = EncodeU32(static_cast<std::uint32_t>(whole));
		}
		else
		{
			if (whole < std::numeric_limits<std::int32_t>::min() || whole > std::numeric_limits<std::int32_t>::max())
				return false;
			result = static_cast<Scalar>(whole);
		}
		return true;
	}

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

	// Underflow, overflow, and division by zero leave the destination unchanged.
	constexpr bool UnsignedArithmetic(Binary op, std::uint32_t a, std::uint32_t b, std::uint32_t& result) noexcept
	{
		std::uint64_t wide = a;
		switch (op)
		{
		case Binary::Add: wide += b; break;
		case Binary::Subtract:
			if (a < b)
				return false;
			wide -= b;
			break;
		case Binary::Multiply: wide *= b; break;
		case Binary::Divide:
			if (b == 0)
				return false;
			wide /= b;
			break;
		default: return false;
		}
		if (wide > std::numeric_limits<std::uint32_t>::max())
			return false;
		result = static_cast<std::uint32_t>(wide);
		return true;
	}

	constexpr bool UnsignedArithmetic(Binary op, Scalar a, Scalar b, Scalar& result) noexcept
	{
		std::uint32_t value;
		if (!UnsignedArithmetic(op, DecodeU32(a), DecodeU32(b), value))
			return false;
		result = EncodeU32(value);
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
