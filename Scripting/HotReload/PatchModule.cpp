#include "PatchModule.h"

#include <algorithm>
#include <array>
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
#include <sys/file.h>
#include <sys/stat.h>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

extern char** environ;

namespace bitforge::scripting
{
	namespace
	{
		constexpr std::size_t ObjectCacheBytes = 32 * 1024 * 1024;
		constexpr std::size_t ObjectCacheEntries = 32;
		constexpr std::size_t PersistentCacheBytes = 256 * 1024 * 1024;
		constexpr std::size_t PersistentCacheEntries = 128;
		constexpr std::string_view PersistentCacheMagic{"BFPOBJ1\0", 8};
		constexpr std::string_view PatchWorkspacePrefix = "bitforge-script-patch.";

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

			void Erase(std::string_view key)
			{
				std::scoped_lock lock(mutex);
				for (auto it = entries.begin(); it != entries.end(); ++it)
				{
					if (it->key == key)
					{
						bytes -= it->key.size() + it->object->size();
						entries.erase(it);
						return;
					}
				}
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

		std::filesystem::path PersistentCacheDirectory(const NativePatch::Toolchain& toolchain)
		{
			if (!toolchain.cache_directory.empty())
				return toolchain.cache_directory;
			std::error_code error;
			const auto temporary = std::filesystem::temp_directory_path(error);
			if (error)
				return {};
			return temporary / ("bitforge-script-object-cache-v1-" + std::to_string(getuid()));
		}

		bool PreparePersistentCacheDirectory(const std::filesystem::path& directory)
		{
			if (directory.empty())
				return false;
			std::error_code error;
			const auto parent = directory.parent_path();
			if (!parent.empty())
				std::filesystem::create_directories(parent, error);
			if (error)
				return false;
			if (mkdir(directory.c_str(), S_IRWXU) != 0 && errno != EEXIST)
				return false;
			struct stat info{};
			if (lstat(directory.c_str(), &info) != 0 || !S_ISDIR(info.st_mode) || S_ISLNK(info.st_mode) ||
				info.st_uid != getuid() || (info.st_mode & (S_IRWXG | S_IRWXO)) != 0)
				return false;
			return true;
		}

		std::uint64_t PersistentCacheHash(std::string_view value) noexcept
		{
			std::uint64_t hash = 14695981039346656037ull;
			for (const unsigned char byte : value)
			{
				hash ^= byte;
				hash *= 1099511628211ull;
			}
			return hash;
		}

		std::filesystem::path PersistentCacheFile(const std::filesystem::path& directory, std::string_view key)
		{
			return directory / ("object-" + std::to_string(PersistentCacheHash(key)) + ".bfobj");
		}

		void AppendCacheU64(std::string& output, std::uint64_t value)
		{
			for (unsigned shift = 0; shift < 64; shift += 8)
				output.push_back(static_cast<char>(value >> shift));
		}

		bool ReadCacheU64(std::string_view input, std::size_t& offset, std::uint64_t& value)
		{
			if (offset > input.size() || input.size() - offset < 8)
				return false;
			value = 0;
			for (unsigned shift = 0; shift < 64; shift += 8)
				value |= static_cast<std::uint64_t>(static_cast<unsigned char>(input[offset++])) << shift;
			return true;
		}

		void PrunePersistentCache(const std::filesystem::path& directory)
		{
			struct Entry
			{
				std::filesystem::path path;
				std::filesystem::file_time_type time;
				std::uintmax_t size;
			};
			std::vector<Entry> entries;
			std::uintmax_t bytes = 0;
			std::error_code error;
			for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end; it.increment(error))
			{
				const auto status = it->symlink_status(error);
				if (error)
					break;
				const auto name = it->path().filename().string();
				if (!std::filesystem::is_regular_file(status) || !name.starts_with("object-") ||
					it->path().extension() != ".bfobj")
					continue;
				const auto size = it->file_size(error);
				if (error)
				{
					error.clear();
					continue;
				}
				const auto time = it->last_write_time(error);
				if (error)
				{
					error.clear();
					continue;
				}
				entries.push_back({it->path(), time, size});
				bytes += size;
			}
			std::ranges::sort(entries, {}, &Entry::time);
			while (!entries.empty() && (bytes > PersistentCacheBytes || entries.size() > PersistentCacheEntries))
			{
				std::filesystem::remove(entries.front().path, error);
				if (!error)
					bytes -= entries.front().size;
				else
					error.clear();
				entries.erase(entries.begin());
			}
		}

		std::string ReadPersistentObject(const NativePatch::Toolchain& toolchain, std::string_view key)
		{
			if (key.empty() || key.size() > ObjectCacheBytes)
				return {};
			const auto directory = PersistentCacheDirectory(toolchain);
			if (!PreparePersistentCacheDirectory(directory))
				return {};
			const auto file = PersistentCacheFile(directory, key);
			const int descriptor = open(file.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
			if (descriptor < 0)
				return {};
			struct stat info{};
			if (fstat(descriptor, &info) != 0 || !S_ISREG(info.st_mode) || info.st_uid != getuid() ||
				info.st_size < static_cast<off_t>(PersistentCacheMagic.size() + 8) ||
				info.st_size > static_cast<off_t>(ObjectCacheBytes * 2 + PersistentCacheMagic.size() + 8))
			{
				close(descriptor);
				return {};
			}
			std::string bytes(static_cast<std::size_t>(info.st_size), '\0');
			std::size_t read = 0;
			while (read < bytes.size())
			{
				const auto count = ::read(descriptor, bytes.data() + read, bytes.size() - read);
				if (count < 0 && errno == EINTR)
					continue;
				if (count <= 0)
				{
					close(descriptor);
					return {};
				}
				read += static_cast<std::size_t>(count);
			}
			close(descriptor);

			std::string_view content(bytes);
			if (content.substr(0, PersistentCacheMagic.size()) != PersistentCacheMagic)
				return {};
			std::size_t offset = PersistentCacheMagic.size();
			std::uint64_t stored_key_size = 0;
			if (!ReadCacheU64(content, offset, stored_key_size) || stored_key_size != key.size() ||
				stored_key_size > content.size() - offset ||
				content.substr(offset, static_cast<std::size_t>(stored_key_size)) != key)
				return {};
			offset += static_cast<std::size_t>(stored_key_size);
			if (offset == content.size() || content.size() - offset > ObjectCacheBytes)
				return {};
			std::error_code ignored;
			std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now(), ignored);
			return std::string(content.substr(offset));
		}

		void WritePersistentObject(const NativePatch::Toolchain& toolchain, std::string_view key,
			std::string_view object)
		{
			if (key.empty() || key.size() > ObjectCacheBytes || object.empty() || object.size() > ObjectCacheBytes)
				return;
			const auto directory = PersistentCacheDirectory(toolchain);
			if (!PreparePersistentCacheDirectory(directory))
				return;
			std::string content(PersistentCacheMagic);
			AppendCacheU64(content, key.size());
			content.append(key);
			content.append(object);
			auto temporary = (directory / ".object-XXXXXX").string();
			const int descriptor = mkstemp(temporary.data());
			if (descriptor < 0)
				return;
			bool success = fchmod(descriptor, S_IRUSR | S_IWUSR) == 0;
			std::size_t written = 0;
			while (success && written < content.size())
			{
				const auto count = ::write(descriptor, content.data() + written, content.size() - written);
				if (count < 0 && errno == EINTR)
					continue;
				if (count <= 0)
					success = false;
				else
					written += static_cast<std::size_t>(count);
			}
			if (close(descriptor) != 0)
				success = false;
			const auto destination = PersistentCacheFile(directory, key);
			if (success && rename(temporary.c_str(), destination.c_str()) == 0)
				PrunePersistentCache(directory);
			else
			{
				std::error_code ignored;
				std::filesystem::remove(temporary, ignored);
			}
		}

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

		bool PersistentCompilerEnvironment(std::string_view entry)
		{
			constexpr std::array names{
				std::string_view{"PATH"}, std::string_view{"CPATH"}, std::string_view{"C_INCLUDE_PATH"},
				std::string_view{"CPLUS_INCLUDE_PATH"}, std::string_view{"OBJC_INCLUDE_PATH"},
				std::string_view{"GCC_EXEC_PREFIX"}, std::string_view{"COMPILER_PATH"},
				std::string_view{"GCC_SPECS"}, std::string_view{"LIBRARY_PATH"},
				std::string_view{"LD_LIBRARY_PATH"}, std::string_view{"LD_PRELOAD"},
				std::string_view{"SOURCE_DATE_EPOCH"},
			};
			const auto separator = entry.find('=');
			return separator != std::string_view::npos &&
				std::ranges::find(names, entry.substr(0, separator)) != names.end();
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

		void CleanupPatchWorkspaces(const std::filesystem::path& root)
		{
			struct stat root_info{};
			if (lstat(root.c_str(), &root_info) != 0 || !S_ISDIR(root_info.st_mode) ||
				S_ISLNK(root_info.st_mode) || root_info.st_uid != getuid())
				return;

			const auto cutoff = std::filesystem::file_time_type::clock::now() - std::chrono::hours(24);
			std::error_code iteration_error;
			for (std::filesystem::directory_iterator it(root, iteration_error), end;
				!iteration_error && it != end; it.increment(iteration_error))
			{
				const auto candidate = it->path();
				const auto name = candidate.filename().string();
				if (!std::string_view(name).starts_with(PatchWorkspacePrefix))
					continue;

				struct stat info{};
				if (lstat(candidate.c_str(), &info) != 0 || !S_ISDIR(info.st_mode) ||
					S_ISLNK(info.st_mode) || info.st_uid != getuid())
					continue;

				std::error_code time_error;
				const auto modified = std::filesystem::last_write_time(candidate, time_error);
				if (time_error || modified > cutoff)
					continue;

				const auto lock_file = candidate / "workspace.lock";
				const int lock = open(lock_file.c_str(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
				bool inactive = false;
				if (lock >= 0)
				{
					inactive = flock(lock, LOCK_EX | LOCK_NB) == 0;
					if (inactive)
						flock(lock, LOCK_UN);
					close(lock);
				}
				else if (errno == ENOENT)
				{
					// Remove old workspaces created before the lock marker existed.
					inactive = true;
				}

				if (inactive)
				{
					std::error_code remove_error;
					std::filesystem::remove_all(candidate, remove_error);
				}
			}
		}
	}

	void NativePatch::CleanupAbandonedWorkspaces(const std::filesystem::path& temporary_root)
	{
		CleanupPatchWorkspaces(temporary_root);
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
		if (workspace_lock >= 0)
		{
			flock(workspace_lock, LOCK_UN);
			close(workspace_lock);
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
		const auto temporary_root = std::filesystem::temp_directory_path();
		static std::once_flag cleanup_once;
		std::call_once(cleanup_once, [&] { CleanupAbandonedWorkspaces(temporary_root); });
		auto patch = std::shared_ptr<NativePatch>(new NativePatch);
		auto name = (temporary_root / "bitforge-script-patch.XXXXXX").string();
		if (!mkdtemp(name.data()))
		{
			error = "could not create a native patch workspace: " + std::string(std::strerror(errno));
			return {};
		}
		patch->directory = name;
		patch->workspace_lock = open((patch->directory / "workspace.lock").c_str(),
			O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, S_IRUSR | S_IWUSR);
		if (patch->workspace_lock < 0 || flock(patch->workspace_lock, LOCK_EX | LOCK_NB) != 0)
		{
			error = "could not lock the native patch workspace";
			return {};
		}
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
		// Script-generated code owns its exception-to-Fault boundary even when
		// the surrounding legacy engine targets are built without exceptions.
		const std::vector<std::string> flags{"-std=c++20", "-fPIC", "-O1", "-fvisibility=hidden", "-fexceptions"};
		const auto identity = CompilerIdentity(toolchain.compiler);
		// Read from stdin so source line markers do not contain a random
		// workspace path. Preserve all transitive headers and macro effects.
		if (!RunCompiler(toolchain, patch->directory, environment, flags, {"-I", toolchain.runtime_headers.string(),
			"-I", toolchain.debug_headers.string(), "-E", "-x", "c++", "-", "-o", preprocessed.string()},
			input, cancelled, error))
			return {};

		std::string key;
		std::string persistent_key;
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

				AppendKey(persistent_key, identity);
				for (const auto& flag : flags)
					AppendKey(persistent_key, flag);
				for (const auto& entry : environment)
					if (PersistentCompilerEnvironment(entry))
						AppendKey(persistent_key, entry);
				AppendKey(persistent_key, text);
			}
		}
		auto cached = key.empty() ? nullptr : object_cache.Find(key);
		if (!cached && !persistent_key.empty())
		{
			auto object_bytes = ReadPersistentObject(toolchain, persistent_key);
			if (!object_bytes.empty())
			{
				cached = std::make_shared<const std::string>(std::move(object_bytes));
				object_cache.Store(key, *cached);
			}
		}
		patch->reused_object = cached && WriteFile(object, *cached);
		if (!patch->reused_object && !RunCompiler(toolchain, patch->directory, environment, flags,
			{"-c", preprocessed.string(), "-o", object.string()}, {}, cancelled, error))
			return {};
		if (!RunCompiler(toolchain, patch->directory, environment, flags,
			{"-shared", object.string(), stamp.string(), "-o", module.string()}, {}, cancelled, error))
		{
			if (!patch->reused_object || cancelled.load(std::memory_order_acquire))
				return {};

			// A cache envelope can be intact while its object bytes are damaged.
			// Treat the failed link as a cache miss and rebuild from the source
			// already preprocessed for this exact compiler environment.
			object_cache.Erase(key);
			if (!persistent_key.empty())
			{
				std::error_code ignored;
				std::filesystem::remove(PersistentCacheFile(PersistentCacheDirectory(toolchain), persistent_key), ignored);
			}
			error.clear();
			patch->reused_object = false;
			if (!RunCompiler(toolchain, patch->directory, environment, flags,
				{"-c", preprocessed.string(), "-o", object.string()}, {}, cancelled, error) ||
				!RunCompiler(toolchain, patch->directory, environment, flags,
					{"-shared", object.string(), stamp.string(), "-o", module.string()}, {}, cancelled, error))
				return {};
		}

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
		{
			auto object_bytes = ReadCacheFile(object);
			if (!object_bytes.empty())
			{
				object_cache.Store(key, object_bytes);
				WritePersistentObject(toolchain, persistent_key, object_bytes);
			}
		}
		return patch;
	}
}
