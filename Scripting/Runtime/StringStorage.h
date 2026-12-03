#pragma once

#include "ScriptStrings.h"

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace bitforge::scripting
{
	class StringTaskRoots;

	// Each mutable instance has one owning thread; the access table and its
	// results borrow this storage. Task-owned instances stay on one worker and
	// permit a read-only result copy after the job has completed.
	class StringStorage
	{
	public:
		StringStorage() = default;
		StringStorage(const StringStorage&) = delete;
		StringStorage& operator=(const StringStorage&) = delete;

		StringAccess Access() noexcept;
		// Snapshot creation reads invocation storage and must run on its owner thread.
		std::shared_ptr<const StringTaskRoots> CreateTaskRoots() const;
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

	// Immutable copy of one invocation's existing strings for task argument
	// transfer. Tasks copy selected bytes into their own mutable string domain.
	class StringTaskRoots
	{
	public:
		StringAccess Access() const noexcept;
		bool CopyTo(Scalar source, StringStorage& destination, Scalar& result) const noexcept;

	private:
		friend class StringStorage;
		StringTaskRoots(std::vector<std::string> values, std::uint64_t domain)
			: values(std::move(values)), domain(domain) {}
		bool Read(Scalar value, const char*& text, std::size_t& length) const noexcept;

		std::vector<std::string> values;
		std::uint64_t domain = 0;
	};
}
