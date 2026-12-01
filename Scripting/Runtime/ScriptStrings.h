#pragma once

#include "Scalar.h"

#include <cstddef>
#include <string_view>

namespace bitforge::scripting
{
	inline constexpr std::size_t MaxScriptStringBytes = 4 * 1024 * 1024;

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

	inline bool ValidValue(ValueType type, Scalar value, StringAccess strings) noexcept
	{
		if (type != ValueType::String)
			return ValidScalar(type, value);
		std::string_view ignored;
		return strings.Read(value, ignored);
	}
}
