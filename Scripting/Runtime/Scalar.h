#pragma once

#include <cstdint>
#include <limits>

namespace bitforge::scripting
{
	enum class ValueType : std::uint8_t { Void, Bool, I32 };
	enum class Binary : std::uint8_t { Add, Subtract, Multiply, Divide, Equal, Less };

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
}
