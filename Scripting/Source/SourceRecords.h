#pragma once

#include "GraphSource.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <istream>
#include <string_view>
#include <utility>

namespace bitforge::scripting::detail
{
	// Canonical files use ASCII syntax. Text fields can contain UTF-8 bytes.
	// Only a quote and a backslash can be escaped inside a text field.
	class Record
	{
	public:
		explicit Record(std::string_view value) : rest(value) {}

		std::string_view Word()
		{
			SkipSpace();
			const auto end = rest.find_first_of(" \t");
			const auto word = rest.substr(0, end);
			rest.remove_prefix(word.size());
			return word;
		}

		template<class T>
		bool Number(T& result)
		{
			const auto word = Word();
			if (word.empty())
				return false;
			const auto end = word.data() + word.size();
			const auto parsed = std::from_chars(word.data(), end, result);
			return parsed.ec == std::errc{} && parsed.ptr == end;
		}

		template<class Enum, std::size_t Count>
		bool Choice(Enum& result, const std::array<std::string_view, Count>& names)
		{
			const auto name = Word();
			const auto found = std::find(names.begin(), names.end(), name);
			if (found == names.end())
				return false;
			result = static_cast<Enum>(found - names.begin());
			return true;
		}

		bool Text(std::string& result)
		{
			SkipSpace();
			if (rest.empty() || rest.front() != '"')
				return false;
			rest.remove_prefix(1);
			while (!rest.empty())
			{
				char c = rest.front();
				rest.remove_prefix(1);
				if (c == '"')
					return rest.empty() || IsSpace(rest.front());
				if (c == '\\')
				{
					if (rest.empty() || (rest.front() != '"' && rest.front() != '\\'))
						return false;
					c = rest.front();
					rest.remove_prefix(1);
				}
				if (static_cast<unsigned char>(c) < 32 || c == 127)
					return false;
				result.push_back(c);
			}
			return false;
		}

		bool Done()
		{
			SkipSpace();
			return rest.empty();
		}

	private:
		static bool IsSpace(char c) { return c == ' ' || c == '\t'; }
		void SkipSpace()
		{
			while (!rest.empty() && IsSpace(rest.front()))
				rest.remove_prefix(1);
		}

		std::string_view rest;
	};

	struct Reader
	{
		std::istream& input;
		Diagnostic& diagnostic;
		std::size_t line = 0;
		std::size_t bytes = 0;

		bool Fail(std::string message)
		{
			diagnostic = {line, std::move(message)};
			return false;
		}

		bool Next(std::string& text)
		{
			text.clear();
			for (;;)
			{
				const auto c = input.get();
				if (c == std::istream::traits_type::eof())
				{
					if (input.bad() || !input.eof())
						return Fail("unable to read input");
					if (text.empty())
						return false;
					break;
				}
				if (++bytes > MaxSourceBytes)
					return Fail("source exceeds 32 MiB");
				if (c == '\n')
					break;
				text.push_back(static_cast<char>(c));
			}
			++line;
			if (!text.empty() && text.back() == '\r')
				text.pop_back();
			return true;
		}

		bool Header(std::string_view magic, unsigned& version, unsigned latest)
		{
			std::string text;
			if (!Next(text))
				return diagnostic.message.empty() ? Fail("missing format header") : false;
			Record record(text);
			if (record.Word() != magic || !record.Number(version) || !record.Done())
				return Fail("invalid format header");
			if (version == 0 || version > latest)
				return Fail("unsupported schema version");
			return true;
		}
	};

}
