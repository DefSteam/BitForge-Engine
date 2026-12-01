#pragma once

#include "ScriptStrings.h"

#include <map>
#include <string>
#include <vector>

namespace bitforge::scripting
{
	// All insertion, observation, and reset must run on the owning thread.
	// The access table and its results borrow this storage.
	class StringStorage
	{
	public:
		StringStorage() = default;
		StringStorage(const StringStorage&) = delete;
		StringStorage& operator=(const StringStorage&) = delete;

		StringAccess Access() noexcept;
		void Reset() noexcept;

	private:
		bool Intern(std::string_view text, Scalar& value) noexcept;
		bool Join(Scalar left, Scalar right, Scalar& value) noexcept;
		bool Insert(std::string text, Scalar& value);
		bool Read(Scalar value, const char*& text, std::size_t& length) const noexcept;

		std::map<std::string, Scalar, std::less<>> values;
		std::vector<const std::string*> slots;
		std::size_t bytes = 0;
		std::uint64_t domain = 0;
	};
}
