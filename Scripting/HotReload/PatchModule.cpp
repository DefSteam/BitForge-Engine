#include "PatchModule.h"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <cstdlib>
#include <dlfcn.h>
#include <fcntl.h>
#include <fstream>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <vector>

extern char** environ;

namespace bitforge::scripting
{
	namespace
	{
		std::string CompilerError(const std::filesystem::path& log)
		{
			std::ifstream input(log);
			std::string text(16 * 1024, '\0');
			input.read(text.data(), static_cast<std::streamsize>(text.size()));
			text.resize(static_cast<std::size_t>(input.gcount()));
			if (input.peek() != std::char_traits<char>::eof())
				text += "\ncompiler diagnostics truncated";
			return text;
		}

		bool CompileModule(const NativePatch::Toolchain& toolchain, const std::filesystem::path& directory,
			const std::atomic<bool>& cancelled, std::string& error)
		{
			if (cancelled.load(std::memory_order_acquire))
				return false;

			const auto log = directory / "compiler.log";
			std::vector<std::string> arguments{
				toolchain.compiler.string(), "-std=c++20", "-fPIC", "-shared", "-O1",
				"-fvisibility=hidden", "-fno-exceptions", "-I", toolchain.runtime_headers.string(),
				"-I", toolchain.debug_headers.string(), (directory / "patch.cpp").string(),
				"-o", (directory / "patch.so").string()
			};
			std::vector<char*> argv;
			for (auto& argument : arguments)
				argv.push_back(argument.data());
			argv.push_back(nullptr);

			// Compiler intermediates belong to the patch workspace as well. In
			// particular, a cancelled assembler can leave files in TMPDIR.
			std::string temp_env = "TMPDIR=" + directory.string();
			std::vector<char*> environment;
			for (char** entry = environ; *entry; ++entry)
				if (!std::string_view(*entry).starts_with("TMPDIR="))
					environment.push_back(*entry);
			environment.push_back(temp_env.data());
			environment.push_back(nullptr);

			posix_spawn_file_actions_t actions;
			int result = posix_spawn_file_actions_init(&actions);
			if (result != 0)
			{
				error = "could not initialize compiler process: " + std::string(std::strerror(result));
				return false;
			}

			result = posix_spawn_file_actions_addopen(&actions, STDERR_FILENO,
				log.c_str(), O_CREAT | O_WRONLY | O_TRUNC, 0600);
			if (result == 0)
				result = posix_spawn_file_actions_adddup2(&actions, STDERR_FILENO, STDOUT_FILENO);
			// Compiler drivers can start assembler and linker children. Give
			// this invocation its own process group so cancelled jobs reap the
			// leader and cannot leave children writing into a retired workspace.
			posix_spawnattr_t attributes;
			if (result == 0)
				result = posix_spawnattr_init(&attributes);
			const bool attributes_ready = result == 0;
			if (result == 0)
				result = posix_spawnattr_setpgroup(&attributes, 0);
			if (result == 0)
				result = posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
			pid_t process = 0;
			if (result == 0)
				result = posix_spawnp(&process, argv[0], &actions, &attributes, argv.data(), environment.data());
			if (attributes_ready)
				posix_spawnattr_destroy(&attributes);
			posix_spawn_file_actions_destroy(&actions);
			if (result != 0)
			{
				error = "could not launch native compiler: " + std::string(std::strerror(result));
				return false;
			}

			int status = 0;
			using namespace std::chrono_literals;
			while (true)
			{
				const pid_t observed = waitpid(process, &status, WNOHANG);
				if (observed == process)
					break;
				if (observed < 0 && errno != EINTR)
				{
					error = "could not wait for native compiler: " + std::string(std::strerror(errno));
					return false;
				}
				if (cancelled.load(std::memory_order_acquire))
				{
					// Reap this job's own child before releasing its workspace.
					kill(-process, SIGKILL);
					while (waitpid(process, &status, 0) < 0 && errno == EINTR)
					{
					}
					return false;
				}
				std::this_thread::sleep_for(10ms);
			}
			if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
			{
				error = "native compilation failed\n" + CompilerError(log);
				return false;
			}
			return !cancelled.load(std::memory_order_acquire);
		}
	}

	NativePatch::~NativePatch()
	{
		if (library)
			dlclose(library);
		if (!directory.empty())
		{
			std::error_code ignored;
			std::filesystem::remove_all(directory, ignored);
		}
	}

	PatchEntry NativePatch::Find(FunctionId id) const
	{
		const auto found = entries.find(id);
		return found == entries.end() ? nullptr : found->second;
	}

	std::shared_ptr<const NativePatch> NativePatch::Build(const Toolchain& toolchain,
		std::string_view source, std::uint64_t generation, const std::set<FunctionId>& expected,
		const std::atomic<bool>& cancelled, std::string& error)
	{
		error.clear();
		auto patch = std::shared_ptr<NativePatch>(new NativePatch);
		auto name = (std::filesystem::temp_directory_path() / "bitforge-script-patch.XXXXXX").string();
		if (!mkdtemp(name.data()))
		{
			error = "could not create a native patch workspace: " + std::string(std::strerror(errno));
			return {};
		}
		patch->directory = name;
		std::ofstream output(patch->directory / "patch.cpp", std::ios::binary);
		output.write(source.data(), static_cast<std::streamsize>(source.size()));
		output.close();
		if (!output)
		{
			error = "could not write generated patch source";
			return {};
		}
		if (!CompileModule(toolchain, patch->directory, cancelled, error))
			return {};

		patch->library = dlopen((patch->directory / "patch.so").c_str(), RTLD_NOW | RTLD_LOCAL);
		if (!patch->library)
		{
			error = "could not load native patch: " + std::string(dlerror());
			return {};
		}
		const auto read = reinterpret_cast<ReadPatchManifest>(dlsym(patch->library, PatchSymbol));
		const auto* manifest = read ? read() : nullptr;
		if (!manifest || manifest->abi != PatchABI || manifest->generation != generation ||
			manifest->count != expected.size() || (manifest->count && !manifest->functions))
		{
			error = "native patch ABI, generation, or function set did not match";
			return {};
		}
		for (std::size_t i = 0; i < manifest->count; ++i)
		{
			const auto& function = manifest->functions[i];
			if (!function.entry || !expected.contains(function.id) ||
				!patch->entries.emplace(function.id, function.entry).second)
			{
				error = "native patch contains an invalid or duplicate entry";
				return {};
			}
		}
		return patch;
	}
}
