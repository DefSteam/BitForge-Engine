#pragma once

#include "Scalar.h"

#include <cstddef>
#include <string_view>

namespace bitforge::scripting
{
	inline constexpr std::size_t MaxScriptStringBytes = 4 * 1024 * 1024;

	// Object payloads are opaque, runtime-scoped values. They are translated
	// to persistent engine identities only by a host that owns the object world.
	struct ObjectAccess
	{
		void* context = nullptr;
		bool (*validate)(void*, Scalar) noexcept = nullptr;
		bool (*from_entity)(void*, std::uint64_t, Scalar&) noexcept = nullptr;
		bool (*to_entity)(void*, Scalar, std::uint64_t&) noexcept = nullptr;

		bool Valid(Scalar value) const noexcept
		{
			return value == 0 || (validate && validate(context, value));
		}

		bool FromEntity(std::uint64_t entity, Scalar& value) const noexcept
		{
			if (entity == 0)
			{
				value = 0;
				return true;
			}
			return from_entity && from_entity(context, entity, value);
		}

		bool ToEntity(Scalar value, std::uint64_t& entity) const noexcept
		{
			if (value == 0)
			{
				entity = 0;
				return true;
			}
			return to_entity && to_entity(context, value, entity);
		}
	};

	// Converts a validated non-owning object value into a strong value held by
	// an invocation-owned retention domain. The domain must outlive every frame
	// and suspended continuation that can observe its strong tokens.
	struct StrongObjectAccess
	{
		void* context = nullptr;
		bool (*create)(void*, Scalar, Scalar&) noexcept = nullptr;
		bool (*to_object)(void*, Scalar, Scalar&) noexcept = nullptr;
		bool (*validate)(void*, Scalar) noexcept = nullptr;

		bool Create(Scalar object, Scalar& strong) const noexcept
		{
			if (object == 0)
			{
				strong = 0;
				return true;
			}
			return create && create(context, object, strong);
		}

		bool ToObject(Scalar strong, Scalar& object) const noexcept
		{
			if (strong == 0)
			{
				object = 0;
				return true;
			}
			return to_object && to_object(context, strong, object);
		}

		bool Valid(Scalar strong) const noexcept
		{
			return strong == 0 || (validate && validate(context, strong));
		}
	};

	// Handles name immutable bytes in one host-owned domain. Zero is the
	// universal empty string. Borrowed bytes expire when the domain is reset.
	struct StringAccess
	{
		void* context = nullptr;
		bool (*intern)(void*, const char*, std::size_t, Scalar&) noexcept = nullptr;
		bool (*read)(void*, Scalar, const char*&, std::size_t&) noexcept = nullptr;
		bool (*join)(void*, Scalar, Scalar, Scalar&) noexcept = nullptr;

		bool Intern(std::string_view text, Scalar& value) const noexcept
		{
			if (text.empty())
			{
				value = 0;
				return true;
			}
			return intern && text.size() <= MaxScriptStringBytes && intern(context, text.data(), text.size(), value);
		}

		bool Read(Scalar value, std::string_view& text) const noexcept
		{
			if (value == 0)
			{
				text = {};
				return true;
			}
			const char* bytes = nullptr;
			std::size_t length = 0;
			if (!read || !read(context, value, bytes, length) || !bytes || length == 0 || length > MaxScriptStringBytes)
				return false;
			text = {bytes, length};
			return true;
		}

		bool Concat(Scalar left, Scalar right, Scalar& result) const noexcept
		{
			if (left != 0 && right != 0)
				return join && join(context, left, right, result);
			const auto value = left == 0 ? right : left;
			std::string_view ignored;
			if (!Read(value, ignored))
				return false;
			result = value;
			return true;
		}

		bool ByteLength(Scalar value, std::int32_t& result) const noexcept
		{
			std::string_view text;
			if (!Read(value, text))
				return false;
			static_assert(MaxScriptStringBytes <= INT32_MAX);
			result = static_cast<std::int32_t>(text.size());
			return true;
		}
	};

	inline bool ValidValue(ValueType type, Scalar value, StringAccess strings, ObjectAccess objects = {},
		StrongObjectAccess strong_objects = {}) noexcept
	{
		if (type == ValueType::Object)
			return objects.Valid(value);
		if (type == ValueType::StrongObject)
			return strong_objects.Valid(value);
		if (type != ValueType::String)
			return ValidScalar(type, value);
		std::string_view ignored;
		return strings.Read(value, ignored);
	}
}
