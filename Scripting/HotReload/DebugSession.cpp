#include "DebugSession.h"
#include "CppBackend.h"
#include "EngineBindingSignatures.h"
#include "wiJobSystem.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <sstream>
#include <utility>

namespace bitforge::scripting
{
	namespace
	{
		struct TargetEntry
		{
			Signature signature;
			GraphKind kind;
			std::shared_ptr<const VerifiedBytecode> bytecode;
			std::shared_ptr<const NativePatch> module;
		};

		using Targets = std::map<FunctionId, TargetEntry>;

		struct Invocation
		{
			std::shared_ptr<const Targets> snapshot;
			NativeHost native;
			std::size_t depth = 0;

			static RunResult Call(void* context, FunctionId id, const Scalar* args, std::size_t count) noexcept
			{
				auto& invocation = *static_cast<Invocation*>(context);
				const auto fault = [&](Fault reason) -> RunResult
				{
					return {reason, 0, {id, 0, 0}};
				};
				if (invocation.depth >= 128)
					return fault(Fault::StackLimit);
				const auto found = invocation.snapshot->find(id);
				if (found == invocation.snapshot->end())
					return fault(Fault::InvalidEntry);
				const auto& target = found->second;
				const auto& parameters = target.signature.parameters;
				if (parameters.size() != count)
					return fault(Fault::InvalidArguments);
				for (std::size_t i = 0; i < count; ++i)
					if (parameters[i] == ValueType::Bool && args[i] != 0 && args[i] != 1)
						return fault(Fault::InvalidArguments);

				++invocation.depth;
				RunResult result;
				try
				{
					if (target.module)
					{
						const auto entry = target.module->Find(id);
						result = entry ? entry({&invocation, Call, Native}, args, count) : fault(Fault::InvalidEntry);
					}
					else
					{
						result = Execute(*target.bytecode, id, {args, count}, invocation.native, {},
							{&invocation, Call});
					}
				}
				catch (...)
				{
					// Host allocation failures cannot unwind into a patch module.
					result = fault(Fault::Runtime);
				}
				--invocation.depth;
				return result;
			}

			static bool Native(void* context, BindingId id, const Scalar* args, std::size_t count,
				Scalar* result) noexcept
			{
				const auto host = static_cast<Invocation*>(context)->native;
				return host.call && host.call(host.context, id, {args, count}, *result);
			}
		};

		struct BuildJob
		{
			wi::jobsystem::context context;
			std::atomic<bool> cancelled{false};
			std::atomic<bool> ready{false};
			std::uint64_t generation = 0;
			std::set<FunctionId> functions;
			std::shared_ptr<Targets> candidate;
			std::shared_ptr<const NativePatch> module;
			NativePatch::Toolchain toolchain;
			std::string source;
			std::string error;
		};
	}

	struct DebugSession::State
	{
		NativePatch::Toolchain toolchain;
		BindingSignatures bindings;
		ScriptVariableDefinitions variable_definitions;
		DebugMode mode;
		ProgramIR last_compiled;
		std::uint64_t generation = 0;
		bool running = true;
		CompileError error;
		std::atomic<std::shared_ptr<const Targets>> active;
		std::unique_ptr<BuildJob> latest;
		std::vector<std::unique_ptr<BuildJob>> retired;

		State(NativePatch::Toolchain tools, BindingSignatures signatures, DebugMode execution_mode)
			: toolchain(std::move(tools)), bindings(std::move(signatures)), mode(execution_mode) {}

		void Retire()
		{
			if (latest)
			{
				latest->cancelled.store(true, std::memory_order_release);
				retired.push_back(std::exchange(latest, {}));
			}
			Prune();
		}

		void Prune()
		{
			std::erase_if(retired, [](const auto& job) { return !wi::jobsystem::IsBusy(job->context); });
		}
	};

	DebugSession::DebugSession(NativePatch::Toolchain toolchain, BindingSignatures bindings, DebugMode mode)
		: state(std::make_unique<State>(std::move(toolchain), std::move(bindings), mode)) {}

	DebugSession::~DebugSession()
	{
		if (state->latest)
		{
			state->latest->cancelled.store(true, std::memory_order_release);
			wi::jobsystem::Wait(state->latest->context);
		}
		for (const auto& job : state->retired)
			wi::jobsystem::Wait(job->context);
	}

	bool DebugSession::ManualCompile(std::span<const Source* const> assets)
	{
		auto& s = *state;
		if (!s.running)
			return false;

		ProgramIR ir;
		auto bindings = s.bindings;
		if (!ExtendScriptVariableBindings(assets, bindings))
		{
			s.error.message = "script variable binding IDs collide or use unsupported declarations";
			Stop();
			return false;
		}
		if (!Compile(assets, bindings, ir, s.error))
		{
			Stop();
			return false;
		}

		const auto structural_failure = [&](FunctionId id)
		{
			s.error = {{id, 0, 0}, "function signature or identity changed during play"};
			Stop();
			return false;
		};
		ScriptVariableDefinitions variable_definitions;
		if (!CollectScriptVariableDefinitions(assets, variable_definitions))
		{
			s.error.message = "could not collect validated script variable defaults";
			Stop();
			return false;
		}
		if (s.generation && variable_definitions != s.variable_definitions)
		{
			s.error = {{{}, 0, 0}, "script variable IDs, types, or defaults changed during play"};
			Stop();
			return false;
		}
		std::set<FunctionId> changed;
		if (s.generation && ir.functions.size() != s.last_compiled.functions.size())
			return structural_failure({});
		for (const auto& [id, function] : ir.functions)
		{
			const auto prior = s.last_compiled.functions.find(id);
			if (s.generation && (prior == s.last_compiled.functions.end() ||
				prior->second.signature != function.signature || prior->second.kind != function.kind))
				return structural_failure(id);
			if (!s.generation || prior->second != function)
				changed.insert(id);
		}
		if (changed.empty())
			return true;
		using Priority = wi::jobsystem::Priority;
		const auto priority = wi::jobsystem::GetThreadCount(Priority::Low) ? Priority::Low : Priority::High;
		if (s.mode != DebugMode::Interpreted &&
			(wi::jobsystem::IsShuttingDown() || !wi::jobsystem::GetThreadCount(priority)))
		{
			s.error.message = "native compilation requires an active engine worker pool";
			Stop();
			return false;
		}
		if (s.generation == UINT64_MAX)
		{
			s.error.message = "play session generation budget exhausted";
			Stop();
			return false;
		}
		const auto generation = ++s.generation;

		auto verified = VerifiedBytecode::Verify(Encode(ir), bindings, s.error);
		if (!verified)
		{
			Stop();
			return false;
		}
		auto bytecode = std::make_shared<const VerifiedBytecode>(std::move(*verified));

		auto previous = s.active.load(std::memory_order_acquire);
		auto candidate = previous ? std::make_shared<Targets>(*previous) : std::make_shared<Targets>();
		auto affected = changed;
		// If an earlier external compiler has yet to publish, retain its
		// outstanding function set in the replacement job.
		if (s.latest)
			affected.insert(s.latest->functions.begin(), s.latest->functions.end());
		for (const auto id : affected)
		{
			const auto& fn = ir.functions.at(id);
			(*candidate)[id] = {fn.signature, fn.kind, bytecode, {}};
		}

		s.Retire();
		s.last_compiled = std::move(ir);
		s.variable_definitions = std::move(variable_definitions);
		if (s.mode != DebugMode::NativeOnly)
			s.active.store(candidate, std::memory_order_release);
		if (s.mode == DebugMode::Interpreted)
			return true;

		s.latest = std::make_unique<BuildJob>();
		auto* job = s.latest.get();
		job->generation = generation;
		job->functions = std::move(affected);
		job->candidate = std::move(candidate);
		job->context.priority = priority;
		job->toolchain = s.toolchain;
		std::ostringstream source;
		WritePatchCpp(source, s.last_compiled, job->functions, generation);
		job->source = std::move(source).str();
		// The engine's fixed-size job callback stores a trivial capture. The
		// session owns the job until its engine context reaches zero.
		wi::jobsystem::Execute(job->context, [job](wi::jobsystem::JobArgs) noexcept
		{
			try
			{
				job->module = NativePatch::Build(job->toolchain, job->source, job->generation,
					job->functions, job->cancelled, job->error);
			}
			catch (const std::exception& error)
			{
				job->error = error.what();
			}
			catch (...)
			{
				job->error = "unknown native compiler failure";
			}
			job->ready.store(true, std::memory_order_release);
		});
		return true;
	}

	void DebugSession::Publish()
	{
		auto& s = *state;
		s.Prune();
		const auto* job = s.latest.get();
		if (!s.running || !job || !job->ready.load(std::memory_order_acquire))
			return;
		if (job->generation != s.generation)
		{
			s.Retire();
			return;
		}
		if (!job->module)
		{
			s.error = {{}, job->error.empty() ? "native compilation did not produce a patch" : job->error};
			Stop();
			return;
		}
		auto published = std::make_shared<Targets>(*job->candidate);
		for (const auto id : job->functions)
		{
			auto& target = published->at(id);
			target.module = job->module;
			target.bytecode.reset();
		}
		s.active.store(std::move(published), std::memory_order_release);
		s.Retire();
	}

	void DebugSession::Stop()
	{
		state->running = false;
		state->active.store({}, std::memory_order_release);
		state->Retire();
	}

	bool DebugSession::Running() const { return state->running; }
	bool DebugSession::WaitingForNative() const { return state->latest != nullptr; }

	TargetKind DebugSession::Target(FunctionId id) const
	{
		const auto snapshot = state->active.load(std::memory_order_acquire);
		if (!snapshot)
			return TargetKind::Missing;
		const auto found = snapshot->find(id);
		if (found == snapshot->end())
			return TargetKind::Missing;
		return found->second.module ? TargetKind::Native : TargetKind::Bytecode;
	}

	const CompileError& DebugSession::Diagnostic() const { return state->error; }

	LifecycleBackend DebugSession::Lifecycle() noexcept
	{
		return {
			this,
			[](void* context, FunctionId id) noexcept
			{
				const auto& session = *static_cast<DebugSession*>(context);
				const auto targets = session.state->active.load(std::memory_order_acquire);
				if (!targets)
					return false;
				const auto found = targets->find(id);
				return found != targets->end() && found->second.kind == GraphKind::Event;
			},
			[](void* context, FunctionId id, NativeHost host) noexcept
			{
				return static_cast<DebugSession*>(context)->RunLifecycle(id, {}, host);
			},
			[](void* context, Id asset, void* instance) noexcept
			{
				auto& session = *static_cast<DebugSession*>(context);
				if (instance == nullptr)
					return false;
				const auto found = session.state->variable_definitions.find(asset);
				if (found == session.state->variable_definitions.end())
					return false;
				auto& component = *static_cast<wi::gameplay::ActorScriptComponent*>(instance);
				for (const auto& definition : found->second)
				{
					wi::gameplay::ActorScriptComponent::VariableType type;
					switch (definition.type)
					{
					case ValueType::Bool:
						type = wi::gameplay::ActorScriptComponent::VariableType::Bool;
						break;
					case ValueType::I32:
						type = wi::gameplay::ActorScriptComponent::VariableType::I32;
						break;
					case ValueType::F32:
						type = wi::gameplay::ActorScriptComponent::VariableType::F32;
						break;
					default:
						return false;
					}
					const uint64_t payload = definition.type == ValueType::Bool ?
						static_cast<uint64_t>(definition.initial) :
						static_cast<uint64_t>(std::bit_cast<uint32_t>(definition.initial));
					if (!component.InitializeVariable(definition.member, type, payload))
						return false;
				}
				return true;
			}
		};
	}

	RunResult DebugSession::RunLifecycle(FunctionId id, std::span<const Scalar> parameters, NativeHost native) const
	{
		const auto snapshot = state->active.load(std::memory_order_acquire);
		if (!snapshot)
			return {Fault::InvalidEntry, 0, {id, 0, 0}};
		Invocation invocation{snapshot, native};
		return Invocation::Call(&invocation, id, parameters.data(), parameters.size());
	}
}
