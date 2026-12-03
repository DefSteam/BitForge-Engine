#pragma once

#include "ScriptStrings.h"
#include "wiGameplay.h"

#include <vector>

namespace bitforge::scripting
{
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
