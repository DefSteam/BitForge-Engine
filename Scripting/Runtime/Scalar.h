#pragma once

#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>

namespace bitforge::scripting
{
	enum class ValueType : std::uint64_t { Void, Bool, I32, F32, U32, F64, I64, U64, String, Object, StrongObject };
	inline constexpr std::uint64_t EnumTypeBit = UINT64_C(1) << 63;
	inline constexpr std::uint64_t StructTypeBit = UINT64_C(1) << 62;

	constexpr bool IsStructType(ValueType type) noexcept
	{
		return (static_cast<std::uint64_t>(type) & (EnumTypeBit | StructTypeBit)) == StructTypeBit;
	}

	constexpr std::uint64_t StructTypeId(ValueType type) noexcept
	{
		return static_cast<std::uint64_t>(type) & ~StructTypeBit;
	}

	constexpr ValueType StructType(std::uint64_t id) noexcept
	{
		return static_cast<ValueType>(StructTypeBit | id);
	}

	constexpr bool IsObjectType(ValueType type) noexcept
	{
		return type == ValueType::Object || type == ValueType::StrongObject;
	}

	constexpr bool IsEnumType(ValueType type) noexcept
	{
		return (static_cast<std::uint64_t>(type) & EnumTypeBit) != 0;
	}

	constexpr std::uint64_t EnumTypeId(ValueType type) noexcept
	{
		return static_cast<std::uint64_t>(type) & ~EnumTypeBit;
	}

	constexpr ValueType EnumType(std::uint64_t id) noexcept
	{
		return static_cast<ValueType>(EnumTypeBit | id);
	}
	enum class Binary : std::uint8_t
	{
		Add, Subtract, Multiply, Divide, Equal, Less, BitAnd, BitOr, BitXor, ShiftLeft, ShiftRight,
		NotEqual, LessEqual, Greater, GreaterEqual, BoolAnd, BoolOr, BoolXor, Remainder, StringConcat
	};
	using Scalar = std::int64_t;

	static_assert(sizeof(float) == sizeof(std::uint32_t) && std::numeric_limits<float>::is_iec559,
		"BitForge f32 requires IEEE-754 binary32");
	static_assert(sizeof(double) == sizeof(Scalar) && std::numeric_limits<double>::is_iec559,
		"BitForge f64 requires IEEE-754 binary64");

	// Narrow lanes preserve the signed interpretation of the original 32-bit
	// payload. Wide lanes store all 64 bits.
	constexpr Scalar EncodeU32(std::uint32_t value) noexcept { return std::bit_cast<std::int32_t>(value); }
	constexpr std::uint32_t DecodeU32(Scalar value) noexcept { return static_cast<std::uint32_t>(value); }
	constexpr Scalar EncodeF32(float value) noexcept { return std::bit_cast<std::int32_t>(value); }
	constexpr float DecodeF32(Scalar value) noexcept { return std::bit_cast<float>(DecodeU32(value)); }
	constexpr Scalar EncodeF64(double value) noexcept { return std::bit_cast<Scalar>(value); }
	constexpr double DecodeF64(Scalar value) noexcept { return std::bit_cast<double>(value); }

	constexpr Scalar EncodeU64(std::uint64_t value) noexcept { return std::bit_cast<Scalar>(value); }
	constexpr std::uint64_t DecodeU64(Scalar value) noexcept { return std::bit_cast<std::uint64_t>(value); }

	constexpr bool IsWideScalar(ValueType type) noexcept
	{
		return type == ValueType::F64 || type == ValueType::I64 || type == ValueType::U64;
	}

	constexpr bool IsNumeric(ValueType type) noexcept
	{
		return type == ValueType::I32 || type == ValueType::U32 || type == ValueType::F32 || IsWideScalar(type);
	}

	constexpr bool IsInteger(ValueType type) noexcept
	{
		return type == ValueType::I32 || type == ValueType::U32 || type == ValueType::I64 || type == ValueType::U64;
	}

	constexpr bool CanNegate(ValueType type) noexcept
	{
		return type == ValueType::I32 || type == ValueType::I64 || type == ValueType::F32 || type == ValueType::F64;
	}

	constexpr bool Negate(ValueType type, Scalar input, Scalar& result) noexcept
	{
		switch (type)
		{
		case ValueType::I32:
			if (input == INT32_MIN)
				return false;
			break;
		case ValueType::I64:
			if (input == INT64_MIN)
				return false;
			break;
		case ValueType::F32:
			result = EncodeU32(DecodeU32(input) ^ (UINT32_C(1) << 31));
			return true;
		case ValueType::F64:
			result = EncodeU64(DecodeU64(input) ^ (UINT64_C(1) << 63));
			return true;
		default: return false;
		}
		result = -input;
		return true;
	}

	template<typename Integer>
	constexpr bool IntegerRemainder(Integer left, Integer right, Integer& result) noexcept
	{
		static_assert(std::is_integral_v<Integer> && !std::is_same_v<Integer, bool>);
		if (right == 0)
			return false;
		if constexpr (std::is_signed_v<Integer>)
		{
			// The remainder is representable even when the quotient overflows.
			if (right == -1)
			{
				result = 0;
				return true;
			}
		}
		result = left % right;
		return true;
	}

	constexpr bool PackedIntegerRemainder(ValueType type, Scalar left, Scalar right, Scalar& result) noexcept
	{
		switch (type)
		{
		case ValueType::I32: case ValueType::I64:
			return IntegerRemainder(left, right, result);
		case ValueType::U32: case ValueType::U64:
		{
			const auto a = type == ValueType::U32 ? DecodeU32(left) : DecodeU64(left);
			const auto b = type == ValueType::U32 ? DecodeU32(right) : DecodeU64(right);
			std::uint64_t remainder;
			if (!IntegerRemainder(a, b, remainder))
				return false;
			result = type == ValueType::U32 ? EncodeU32(static_cast<std::uint32_t>(remainder)) : EncodeU64(remainder);
			return true;
		}
		default: return false;
		}
	}

	constexpr bool IsShift(Binary op) noexcept
	{
		return op == Binary::ShiftLeft || op == Binary::ShiftRight;
	}

	constexpr bool IsBitwise(Binary op) noexcept
	{
		return op == Binary::BitAnd || op == Binary::BitOr || op == Binary::BitXor || IsShift(op);
	}

	constexpr bool IsBooleanBinary(Binary op) noexcept
	{
		return op == Binary::BoolAnd || op == Binary::BoolOr || op == Binary::BoolXor;
	}

	constexpr bool AcceptsPredicate(Binary op, ValueType type) noexcept
	{
		switch (op)
		{
		case Binary::Equal: case Binary::NotEqual:
			return type == ValueType::Bool || type == ValueType::String || IsObjectType(type) ||
				IsNumeric(type) || IsEnumType(type);
		case Binary::Less: case Binary::LessEqual:
		case Binary::Greater: case Binary::GreaterEqual: return IsNumeric(type);
		case Binary::BoolAnd: case Binary::BoolOr: case Binary::BoolXor: return type == ValueType::Bool;
		default: return false;
		}
	}

	constexpr bool IsPredicate(Binary op) noexcept
	{
		return AcceptsPredicate(op, ValueType::I32) || IsBooleanBinary(op);
	}

	template<typename Value>
	constexpr bool EvaluatePredicate(Binary op, Value left, Value right) noexcept
	{
		switch (op)
		{
		case Binary::Equal: return left == right;
		case Binary::NotEqual: case Binary::BoolXor: return left != right;
		case Binary::Less: return left < right;
		case Binary::LessEqual: return left <= right;
		case Binary::Greater: return left > right;
		case Binary::GreaterEqual: return left >= right;
		case Binary::BoolAnd: return left != Value{} && right != Value{};
		case Binary::BoolOr: return left != Value{} || right != Value{};
		default: return false;
		}
	}

	constexpr bool EvaluatePackedPredicate(Binary op, ValueType type, Scalar left, Scalar right) noexcept
	{
		switch (type)
		{
		case ValueType::F32: return EvaluatePredicate(op, DecodeF32(left), DecodeF32(right));
		case ValueType::F64: return EvaluatePredicate(op, DecodeF64(left), DecodeF64(right));
		case ValueType::U32: return EvaluatePredicate(op, DecodeU32(left), DecodeU32(right));
		case ValueType::U64: return EvaluatePredicate(op, DecodeU64(left), DecodeU64(right));
		default: return EvaluatePredicate(op, left, right);
		}
	}

	constexpr Scalar IntegerFromBits(ValueType type, std::uint64_t bits) noexcept
	{
		return IsWideScalar(type) ? EncodeU64(bits) : EncodeU32(static_cast<std::uint32_t>(bits));
	}

	constexpr Scalar BitNot(ValueType type, Scalar input) noexcept
	{
		return IntegerFromBits(type, ~DecodeU64(input));
	}

	// Bitwise operations use each type's fixed-width representation. Left shifts
	// discard high bits. Right shifts explicitly extend the sign for signed types.
	constexpr bool BitwiseArithmetic(Binary op, ValueType type, Scalar a, Scalar b, Scalar& result) noexcept
	{
		const auto left = DecodeU64(a);
		const auto right = DecodeU64(b);
		const unsigned width = IsWideScalar(type) ? 64 : 32;
		if (IsShift(op) && (b < 0 || b >= width))
			return false;
		std::uint64_t bits;
		switch (op)
		{
		case Binary::BitAnd: bits = left & right; break;
		case Binary::BitOr: bits = left | right; break;
		case Binary::BitXor: bits = left ^ right; break;
		case Binary::ShiftLeft: bits = left << right; break;
		case Binary::ShiftRight:
		{
			const auto mask = UINT64_MAX >> (64 - width);
			bits = (left & mask) >> right;
			if ((type == ValueType::I32 || type == ValueType::I64) && a < 0)
				bits |= mask ^ (mask >> right);
			break;
		}
		default: return false;
		}
		result = IntegerFromBits(type, bits);
		return true;
	}

	constexpr bool ValidScalar(ValueType type, Scalar value) noexcept
	{
		if (IsWideScalar(type))
			return true;
		if (type == ValueType::Bool)
			return value == 0 || value == 1;
		if (IsObjectType(type))
			return value == 0; // null is the only object value that can be validated without a runtime host
		return IsNumeric(type) && value == static_cast<std::int32_t>(value);
	}

	constexpr bool CanConvertNumeric(ValueType from, ValueType to) noexcept
	{
		return from != to && IsNumeric(from) && IsNumeric(to);
	}

	constexpr bool CanWidenNumeric(ValueType from, ValueType to) noexcept
	{
		switch (from)
		{
		case ValueType::I32: return to == ValueType::I64 || to == ValueType::F64;
		case ValueType::U32: return to == ValueType::I64 || to == ValueType::U64 || to == ValueType::F64;
		case ValueType::F32: return to == ValueType::F64;
		default: return false;
		}
	}

	// Callers validate the pair with CanWidenNumeric before evaluating.
	constexpr Scalar WidenNumeric(ValueType from, ValueType to, Scalar value) noexcept
	{
		if (from == ValueType::F32)
			return EncodeF64(DecodeF32(value));
		const Scalar integer = from == ValueType::U32 ? Scalar(DecodeU32(value)) : value;
		return to == ValueType::F64 ? EncodeF64(static_cast<double>(integer)) : integer;
	}

	enum class NumericConversion { Explicit, Exact };

	namespace detail
	{
		template<typename To, typename From>
		inline bool ConvertNumber(From input, To& result, bool exact) noexcept
		{
			if constexpr (std::is_integral_v<From> && std::is_integral_v<To>)
			{
				if (!std::in_range<To>(input))
					return false;
			}
			else if constexpr (std::is_floating_point_v<From>)
			{
				if (!std::isfinite(input))
					return false;
				if constexpr (std::is_integral_v<To>)
				{
					const double value = input;
					const double whole = std::trunc(value);
					const double bound = std::ldexp(1.0, std::numeric_limits<To>::digits);
					const double minimum = std::is_signed_v<To> ? -bound : 0.0;
					// The upper limit is exclusive. For example UINT64_MAX
					// rounds to 2^64 when represented as a double.
					if (whole < minimum || whole >= bound ||
						(exact && (whole != value || (value == 0.0 && std::signbit(value)))))
						return false;
				}
				else if constexpr (sizeof(To) < sizeof(From))
				{
					if (std::fabs(input) > std::numeric_limits<To>::max() ||
						(exact && static_cast<From>(static_cast<To>(input)) != input))
						return false;
				}
			}
			else if (exact)
			{
				// Check representability directly from the magnitude. Casting
				// a rounded float back could exceed the integer's range.
				using Unsigned = std::make_unsigned_t<From>;
				const auto bits = static_cast<Unsigned>(input);
				const auto magnitude = std::is_signed_v<From> && input < 0 ? Unsigned(0) - bits : bits;
				if (magnitude != 0 && std::bit_width(magnitude) - std::countr_zero(magnitude) >
					static_cast<Unsigned>(std::numeric_limits<To>::digits))
					return false;
			}
			result = static_cast<To>(input);
			return true;
		}

		template<typename From>
		inline bool ConvertTo(ValueType to, From input, Scalar& result, bool exact) noexcept
		{
			const auto convert = [&]<typename To>(Scalar (*encode)(To) noexcept) {
				To value;
				if (!ConvertNumber(input, value, exact))
					return false;
				result = encode(value);
				return true;
			};
			switch (to)
			{
			case ValueType::I32: return convert(+[](std::int32_t value) noexcept -> Scalar { return value; });
			case ValueType::I64: return convert(+[](Scalar value) noexcept { return value; });
			case ValueType::U32: return convert(EncodeU32);
			case ValueType::U64: return convert(EncodeU64);
			case ValueType::F32: return convert(EncodeF32);
			case ValueType::F64: return convert(EncodeF64);
			default: return false;
			}
		}
	}

	inline bool ConvertNumeric(ValueType from, ValueType to, Scalar input, Scalar& result,
		NumericConversion mode = NumericConversion::Explicit) noexcept
	{
		if (!CanConvertNumeric(from, to) || !ValidScalar(from, input))
			return false;
		const bool exact = mode == NumericConversion::Exact;
		switch (from)
		{
		case ValueType::I32: return detail::ConvertTo(to, static_cast<std::int32_t>(input), result, exact);
		case ValueType::I64: return detail::ConvertTo(to, input, result, exact);
		case ValueType::U32: return detail::ConvertTo(to, DecodeU32(input), result, exact);
		case ValueType::U64: return detail::ConvertTo(to, DecodeU64(input), result, exact);
		case ValueType::F32: return detail::ConvertTo(to, DecodeF32(input), result, exact);
		case ValueType::F64: return detail::ConvertTo(to, DecodeF64(input), result, exact);
		default: return false;
		}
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

	constexpr bool IntegerArithmetic(Binary op, Scalar a, Scalar b, Scalar& result)
	{
		std::int32_t value;
		if (!IntegerArithmetic(op, static_cast<std::int32_t>(a), static_cast<std::int32_t>(b), value))
			return false;
		result = value;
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

	// Range checks use only representable intermediate values on hosts where
	// a 128-bit integer type is unavailable.
	constexpr bool Signed64Arithmetic(Binary op, Scalar a, Scalar b, Scalar& result) noexcept
	{
		constexpr auto min = std::numeric_limits<Scalar>::min();
		constexpr auto max = std::numeric_limits<Scalar>::max();
		switch (op)
		{
		case Binary::Add:
			if ((b > 0 && a > max - b) || (b < 0 && a < min - b))
				return false;
			result = a + b;
			return true;
		case Binary::Subtract:
			if ((b > 0 && a < min + b) || (b < 0 && a > max + b))
				return false;
			result = a - b;
			return true;
		case Binary::Multiply:
			if (a > 0 ? (b > 0 ? a > max / b : b < min / a) :
				(a < 0 && (b > 0 ? a < min / b : b < 0 && a < max / b)))
				return false;
			result = a * b;
			return true;
		case Binary::Divide:
			if (b == 0 || (a == min && b == -1))
				return false;
			result = a / b;
			return true;
		default: return false;
		}
	}

	constexpr bool Unsigned64Arithmetic(Binary op, std::uint64_t a, std::uint64_t b, std::uint64_t& result) noexcept
	{
		constexpr auto max = std::numeric_limits<std::uint64_t>::max();
		switch (op)
		{
		case Binary::Add:
			if (a > max - b)
				return false;
			result = a + b;
			return true;
		case Binary::Subtract:
			if (a < b)
				return false;
			result = a - b;
			return true;
		case Binary::Multiply:
			if (b != 0 && a > max / b)
				return false;
			result = a * b;
			return true;
		case Binary::Divide:
			if (b == 0)
				return false;
			result = a / b;
			return true;
		default: return false;
		}
	}

	constexpr bool Unsigned64Arithmetic(Binary op, Scalar a, Scalar b, Scalar& result) noexcept
	{
		std::uint64_t value;
		if (!Unsigned64Arithmetic(op, DecodeU64(a), DecodeU64(b), value))
			return false;
		result = EncodeU64(value);
		return true;
	}

	template<typename Float>
	inline bool FloatArithmetic(Binary op, Float a, Float b, Float& result) noexcept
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

	inline bool DoubleArithmetic(Binary op, Scalar a, Scalar b, Scalar& result) noexcept
	{
		double value;
		if (!FloatArithmetic(op, DecodeF64(a), DecodeF64(b), value))
			return false;
		result = EncodeF64(value);
		return true;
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
