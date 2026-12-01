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
			const char* bytes;
			std::size_t length;
			if (!read || !read(context, value, bytes, length))
				return false;
			text = {bytes, length};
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
