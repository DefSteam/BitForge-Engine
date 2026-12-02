#pragma once

#include "Scalar.h"
#include "SourceId.h"

#include <algorithm>
#include <array>
#include <span>

namespace bitforge::scripting
{
	inline constexpr std::size_t MaxStructFields = 256;
	inline constexpr std::size_t MaxStructDepth = 16;
	inline constexpr std::size_t MaxExpandedStructFields = 4096;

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
		template<typename Lookup>
		bool Default(ValueType type, const Lookup& lookup, Scalar& result, std::size_t depth = 1) const noexcept
		{
			const auto layout = lookup(type);
			if (depth > MaxStructDepth || layout.empty() || layout.size() > MaxStructFields)
				return false;
			if (std::ranges::none_of(layout, [](const StructField& field) { return IsStructType(field.type); }))
				return Create(type, layout, result);
			std::array<StructField, MaxStructFields> fields;
			std::ranges::copy(layout, fields.begin());
			for (auto& field : std::span(fields).first(layout.size()))
				if (IsStructType(field.type) && !Default(field.type, lookup, field.value, depth + 1))
					return false;
			return Create(type, {fields.data(), layout.size()}, result);
		}

		template<typename Lookup, typename ValidateLeaf>
		bool Matches(ValueType type, Scalar value, const Lookup& lookup, const ValidateLeaf& valid_leaf) const noexcept
		{
			std::size_t budget = MaxExpandedStructFields;
			return MatchesLayout(type, value, lookup, valid_leaf, 1, budget);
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
	private:
		template<typename Lookup, typename ValidateLeaf>
		bool MatchesLayout(ValueType type, Scalar value, const Lookup& lookup, const ValidateLeaf& valid_leaf,
			std::size_t depth, std::size_t& budget) const noexcept
		{
			const auto layout = lookup(type);
			std::span<const StructField> fields;
			if (depth > MaxStructDepth || layout.size() > budget || !Read(type, value, fields) || fields.size() != layout.size())
				return false;
			budget -= layout.size();
			for (std::size_t i = 0; i < fields.size(); ++i)
			{
				const auto& field = fields[i];
				if (field.id != layout[i].id || field.type != layout[i].type)
					return false;
				if (IsStructType(field.type) ?
					!MatchesLayout(field.type, field.value, lookup, valid_leaf, depth + 1, budget) : !valid_leaf(field))
					return false;
			}
			return true;
		}
	};
}
