#pragma once

#include "Execution.h"

namespace bitforge::scripting
{
	// Private to the interpreter and Debug patch dispatch. The token lives
	// with the operation, including across nested script calls.
	struct DebugOperationToken
	{
		std::uint64_t started_ns = 0;
		std::uint64_t children_ns = 0;
	};

	struct DebugOperationHooks
	{
		void* context = nullptr;
		DebugOperationToken (*begin)(void*) noexcept = nullptr;
		void (*end)(void*, SourceLocation, DebugOperationToken) noexcept = nullptr;
	};

	class DebugOperationScope
	{
	public:
		DebugOperationScope(DebugOperationHooks hooks, SourceLocation source) noexcept
			: hooks(hooks), source(source)
		{
			if (hooks.begin)
				token = hooks.begin(hooks.context);
		}

		~DebugOperationScope()
		{
			if (hooks.end)
				hooks.end(hooks.context, source, token);
		}

		DebugOperationScope(const DebugOperationScope&) = delete;
		DebugOperationScope& operator=(const DebugOperationScope&) = delete;

	private:
		DebugOperationHooks hooks;
		SourceLocation source;
		DebugOperationToken token;
	};
}
