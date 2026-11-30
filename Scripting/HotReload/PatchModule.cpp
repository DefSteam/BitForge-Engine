#include "PatchModule.h"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <cstdlib>
#include <dlfcn.h>
#include <fcntl.h>
#include <fstream>
#include <list>
#include <mutex>
#include <sys/stat.h>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <vector>

extern char** environ;

namespace bitforge::scripting
{
	namespace
	{
		constexpr std::size_t ObjectCacheBytes = 32 * 1024 * 1024;
		constexpr std::size_t ObjectCacheEntries = 32;

		// Store object files only. An entry never owns a mapped module or a
		// patch generation and is bounded by bytes and entry count.
		class ObjectCache
		{
		public:
			std::shared_ptr<const std::string> Find(const std::string& key)
			{
				std::scoped_lock lock(mutex);
				for (auto it = entries.begin(); it != entries.end(); ++it)
				{
					if (it->key == key)
					{
						entries.splice(entries.begin(), entries, it);
						return entries.front().object;
					}
				}
				return {};
			}

			void Store(std::string key, std::string object)
			{
				const auto size = key.size() + object.size();
				if (size > ObjectCacheBytes || object.empty())
					return;
				std::scoped_lock lock(mutex);
				for (const auto& entry : entries)
					if (entry.key == key)
						return;
				while (bytes + size > ObjectCacheBytes || entries.size() == ObjectCacheEntries)
				{
					bytes -= entries.back().key.size() + entries.back().object->size();
					entries.pop_back();
				}
				entries.push_front({std::move(key), std::make_shared<const std::string>(std::move(object))});
				bytes += size;
			}

		private:
			struct Entry
			{
				std::string key;
				std::shared_ptr<const std::string> object;
			};
			std::mutex mutex;
			std::list<Entry> entries;
			std::size_t bytes = 0;
		};

		ObjectCache object_cache;

		bool WriteFile(const std::filesystem::path& file, std::string_view bytes)
		{
			std::ofstream output(file, std::ios::binary);
			output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
			output.close();
			return bool(output);
		}

		std::string ReadCacheFile(const std::filesystem::path& file)
		{
			std::error_code failure;
			const auto size = std::filesystem::file_size(file, failure);
			if (failure || size == 0 || size > ObjectCacheBytes)
				return {};
			std::string bytes(static_cast<std::size_t>(size), '\0');
			std::ifstream input(file, std::ios::binary);
			if (!input.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
				return {};
			return bytes;
		}

		std::string CompilerIdentity(const std::filesystem::path& compiler)
		{
			struct stat info{};
			if (!compiler.is_absolute() || stat(compiler.c_str(), &info) != 0 || !S_ISREG(info.st_mode))
				return {};
			return compiler.string() + "\n" + std::to_string(info.st_dev) + "/" +
				std::to_string(info.st_ino) + "/" + std::to_string(info.st_size) + "/" +
				std::to_string(info.st_mtim.tv_sec) + "/" + std::to_string(info.st_mtim.tv_nsec) + "/" +
				std::to_string(info.st_ctim.tv_sec) + "/" + std::to_string(info.st_ctim.tv_nsec);
		}

		std::vector<std::string> CompilerEnvironment()
		{
			std::vector<std::string> result;
			for (char** entry = environ; *entry; ++entry)
				if (!std::string_view(*entry).starts_with("TMPDIR="))
					result.emplace_back(*entry);
			return result;
		}

		void AppendKey(std::string& key, std::string_view value)
		{
			key += std::to_string(value.size()) + ':';
			key += value;
		}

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

		bool RunCompiler(const NativePatch::Toolchain& toolchain, const std::filesystem::path& directory,
			const std::vector<std::string>& environment, const std::vector<std::string>& flags,
			std::initializer_list<std::string> tail, const std::filesystem::path& input,
			const std::atomic<bool>& cancelled, std::string& error)
		{
			if (cancelled.load(std::memory_order_acquire))
				return false;

			const auto log = directory / "compiler.log";
			std::vector<std::string> arguments{toolchain.compiler.string()};
			arguments.insert(arguments.end(), flags.begin(), flags.end());
			arguments.insert(arguments.end(), tail.begin(), tail.end());
			std::vector<char*> argv;
			for (auto& argument : arguments)
				argv.push_back(argument.data());
			argv.push_back(nullptr);

			// Compiler intermediates belong to the patch workspace as well.
			std::vector<std::string> workspace_env = environment;
			workspace_env.push_back("TMPDIR=" + directory.string());
			std::vector<char*> envp;
			for (auto& entry : workspace_env)
				envp.push_back(entry.data());
			envp.push_back(nullptr);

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
			if (result == 0 && !input.empty())
				result = posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, input.c_str(), O_RDONLY, 0);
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
				result = posix_spawnp(&process, argv[0], &actions, &attributes, argv.data(), envp.data());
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
		const auto input = patch->directory / "patch.cpp";
		const auto preprocessed = patch->directory / "patch.ii";
		const auto object = patch->directory / "patch.o";
		const auto stamp = patch->directory / "generation.cpp";
		const auto module = patch->directory / "patch.so";
		if (!WriteFile(input, source) || !WriteFile(stamp,
			"extern \"C\" const unsigned long long bitforge_patch_generation = " + std::to_string(generation) + "ULL;\n"))
		{
			error = "could not write generated patch source";
			return {};
		}
		const auto environment = CompilerEnvironment();
		const std::vector<std::string> flags{"-std=c++20", "-fPIC", "-O1", "-fvisibility=hidden", "-fno-exceptions"};
		const auto identity = CompilerIdentity(toolchain.compiler);
		// Read from stdin so source line markers do not contain a random
		// workspace path. Preserve all transitive headers and macro effects.
		if (!RunCompiler(toolchain, patch->directory, environment, flags, {"-I", toolchain.runtime_headers.string(),
			"-I", toolchain.debug_headers.string(), "-E", "-x", "c++", "-", "-o", preprocessed.string()},
			input, cancelled, error))
			return {};

		std::string key;
		if (!identity.empty() && identity == CompilerIdentity(toolchain.compiler))
		{
			auto text = ReadCacheFile(preprocessed);
			if (!text.empty())
			{
				AppendKey(key, identity);
				for (const auto& flag : flags)
					AppendKey(key, flag);
				for (const auto& entry : environment)
					AppendKey(key, entry);
				AppendKey(key, text);
			}
		}
		const auto cached = key.empty() ? nullptr : object_cache.Find(key);
		patch->reused_object = cached && WriteFile(object, *cached);
		if (!patch->reused_object && !RunCompiler(toolchain, patch->directory, environment, flags,
			{"-c", preprocessed.string(), "-o", object.string()}, {}, cancelled, error))
			return {};
		if (!RunCompiler(toolchain, patch->directory, environment, flags,
			{"-shared", object.string(), stamp.string(), "-o", module.string()}, {}, cancelled, error))
			return {};

		patch->library = dlopen(module.c_str(), RTLD_NOW | RTLD_LOCAL);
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
		if (cancelled.load(std::memory_order_acquire))
			return {};
		if (!patch->reused_object && !key.empty() && identity == CompilerIdentity(toolchain.compiler))
			object_cache.Store(std::move(key), ReadCacheFile(object));
		return patch;
	}
}
