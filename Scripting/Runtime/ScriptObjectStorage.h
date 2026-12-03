#pragma once

#include "ScriptStrings.h"
#include "wiGameplay.h"

#include <memory>
#include <utility>
#include <vector>

namespace bitforge::scripting
{
	// Read-only lifetime snapshot for detached worker tasks. It owns copied
	// strong references and permits only token validation on workers; resolving
	// back to an engine object remains owner-thread-only.
	class StrongObjectTaskRoots
	{
	public:
		StrongObjectTaskRoots(const StrongObjectTaskRoots&) = delete;
		StrongObjectTaskRoots& operator=(const StrongObjectTaskRoots&) = delete;

		StrongObjectAccess Access() const noexcept;
		bool ToObject(wi::gameplay::ObjectRuntime& runtime, Scalar strong, Scalar& object) const noexcept;

	private:
		friend class StrongObjectStorage;
		StrongObjectTaskRoots(std::vector<wi::gameplay::StrongObjectRef> values, std::uint64_t domain)
			: values(std::move(values)), domain(domain) {}
		bool Valid(Scalar strong) const noexcept;

		std::vector<wi::gameplay::StrongObjectRef> values;
		std::uint64_t domain = 0;
	};

	// Invocation-owned retention domain for strong script object values. All
	// access and reset must run on the ObjectRuntime owner thread. Values remain
	// rooted until Reset/destruction, so suspended invocations must keep this
	// storage alive until their frames are discarded or completed.
	class StrongObjectStorage
	{
	public:
		explicit StrongObjectStorage(wi::gameplay::ObjectRuntime& runtime) noexcept : runtime(runtime) {}
		StrongObjectStorage(const StrongObjectStorage&) = delete;
		StrongObjectStorage& operator=(const StrongObjectStorage&) = delete;

		StrongObjectAccess Access() noexcept;
		std::shared_ptr<const StrongObjectTaskRoots> CreateTaskRoots() const;
		void Reset() noexcept;
		std::size_t Count() const noexcept { return values.size(); }

	private:
		bool Retain(Scalar object, Scalar& strong) noexcept;
		bool ToObject(Scalar strong, Scalar& object) const noexcept;
		bool Valid(Scalar strong) const noexcept;

		wi::gameplay::ObjectRuntime& runtime;
		std::vector<wi::gameplay::StrongObjectRef> values;
		std::uint64_t domain = 0;
	};
}
