#pragma once

#include "Scalar.h"
#include "SourceId.h"

#include <algorithm>
#include <array>
#include <span>

namespace bitforge::scripting
{
	inline constexpr std::size_t MaxStructFields = 256;

	struct StructField
	{
		Id id;
		ValueType type;
		Scalar value;
		bool operator==(const StructField&) const = default;
	};

	// Immutable copies in an owner-thread domain. Reads borrow storage until
	// reset. Patches copy inputs through the host and retain no field pointers.
	struct StructAccess
	{
		void* context = nullptr;
		bool (*create)(void*, ValueType, const StructField*, std::size_t, Scalar&) noexcept = nullptr;
		bool (*read)(void*, ValueType, Scalar, const StructField*&, std::size_t&) noexcept = nullptr;

		bool Create(ValueType type, std::span<const StructField> fields, Scalar& result) const noexcept
		{
			return create && !fields.empty() && fields.size() <= MaxStructFields &&
				create(context, type, fields.data(), fields.size(), result);
		}

		bool Read(ValueType type, Scalar value, std::span<const StructField>& fields) const noexcept
		{
			const StructField* data = nullptr;
			std::size_t size = 0;
			if (!read || !read(context, type, value, data, size) || !data || size == 0 || size > MaxStructFields)
				return false;
			fields = {data, size};
			return true;
		}

		bool Get(ValueType type, Scalar value, Id id, ValueType field_type, Scalar& result) const noexcept
		{
			std::span<const StructField> fields;
			if (!Read(type, value, fields))
				return false;
			for (const auto& field : fields)
				if (field.id == id && field.type == field_type)
				{
					result = field.value;
					return true;
				}
			return false;
		}
		bool With(ValueType type, Scalar value, StructField replacement, Scalar& result) const noexcept
		{
			std::span<const StructField> fields;
			if (!Read(type, value, fields))
				return false;
			const auto field = std::ranges::find(fields, replacement.id, &StructField::id);
			if (field == fields.end() || field->type != replacement.type)
				return false;
			if (field->value == replacement.value)
			{
				result = value;
				return true;
			}
			std::array<StructField, MaxStructFields> updated;
			std::ranges::copy(fields, updated.begin());
			updated[field - fields.begin()] = replacement;
			return Create(type, {updated.data(), fields.size()}, result);
		}
	};
}
