#pragma once

#include "Scalar.h"
#include "wiGameplay.h"

#include <optional>

namespace bitforge::scripting
{
	inline std::optional<ValueType> ScriptPropertyValueType(wi::gameplay::PropertyType type) noexcept
	{
		using Property = wi::gameplay::PropertyType;
		switch (type)
		{
		case Property::Bool: return ValueType::Bool;
		case Property::I32: return ValueType::I32;
		case Property::F32: return ValueType::F32;
		case Property::U32: return ValueType::U32;
		case Property::F64: return ValueType::F64;
		case Property::I64: return ValueType::I64;
		case Property::U64: return ValueType::U64;
		case Property::Object: return ValueType::Object;
		case Property::String: return ValueType::String;
		}
		return std::nullopt;
	}
}
