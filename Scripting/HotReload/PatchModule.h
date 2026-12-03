#pragma once

#include "PatchABI.h"

#include <atomic>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>

namespace bitforge::scripting
{
	// Construct and load on the compiler job. Publication and the final owner
	// decide when the module is callable and when its code can be unmapped.
	class NativePatch
	{
	public:
		struct Toolchain
		{
			std::filesystem::path compiler;
			std::filesystem::path runtime_headers;
			std::filesystem::path debug_headers;
			// Optional persistent object-cache directory. Empty selects the
			// per-user cache below the system temporary directory.
			std::filesystem::path cache_directory;
		};

		static std::shared_ptr<const NativePatch> Build(const Toolchain& toolchain,
			std::string_view source, std::uint64_t generation, const std::set<FunctionId>& expected,
			const std::atomic<bool>& cancelled, std::string& error);
		// Removes stale same-user workspaces with this runtime's private prefix.
		// Exposed so the startup cleanup policy can be exercised in isolation.
		static void CleanupAbandonedWorkspaces(const std::filesystem::path& temporary_root);

		~NativePatch();
		NativePatch(const NativePatch&) = delete;
		NativePatch& operator=(const NativePatch&) = delete;
		PatchEntry Find(FunctionId id) const;
		bool ReusedObject() const noexcept { return reused_object; }

	private:
		NativePatch() = default;
		std::filesystem::path directory;
		int workspace_lock = -1;
		void* library = nullptr;
		bool reused_object = false;
		std::map<FunctionId, PatchEntry> entries;
	};
}
