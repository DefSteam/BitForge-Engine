#include "DebugSession.h"
#include "CppBackend.h"
#include "EngineBindingSignatures.h"
#include "EngineBinding.h"
#include "ScriptObjectStorage.h"
#include "ScriptTask.h"
#include "ScriptWorld.h"
#include "StringStorage.h"
#include "StructStorage.h"
#include "wiScene.h"
#include "wiJobSystem.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <charconv>
#include <mutex>
#include <sstream>
#include <utility>

namespace bitforge::scripting
{
	namespace
	{
		StructSchema MakeStructSchema(const ScriptVariableDefinition& field) noexcept
		{
			return {&field,
				[](const void* context, ValueType type) noexcept {
					return FindStructLayout(static_cast<const ScriptVariableDefinition*>(context)->struct_layouts, type);
				},
				[](const void* context, ValueType type, Id value) noexcept {
					const auto& cases = static_cast<const ScriptVariableDefinition*>(context)->struct_cases;
					const auto found = cases.find(type);
					return found != cases.end() && std::ranges::binary_search(found->second, value);
				}};
		}

		bool InitializeField(VariableInitializer initializer, const ScriptVariableDefinition& field) noexcept
		{
			if (IsStructType(field.type))
				return initializer.initialize_struct && initializer.initialize_struct(initializer.context, field.member,
					StructTypeId(field.type), MakeStructSchema(field));
			if (IsEnumType(field.type))
				return initializer.initialize_enum && initializer.initialize_enum(initializer.context, field.member,
					EnumTypeId(field.type), DecodeU64(field.initial), field.cases);
			if (field.type == ValueType::String)
				return initializer.initialize_string && initializer.initialize_string(initializer.context, field.member, field.text);
			return initializer.initialize && initializer.initialize(initializer.context, field.member, field.type, field.initial);
		}

		// Only numeric fields with exactly representable values may change
		// type automatically. Keep signed zero and booleans distinct.
		bool ConvertNumericField(wi::gameplay::ActorScriptComponent& component, Id member,
			ValueType source, ValueType destination)
		{
			if (!CanConvertNumeric(source, destination))
				return false;
			const auto from = StoredScriptType(source);
			const auto to = StoredScriptType(destination);
			if (!from || !to)
				return false;

			uint64_t payload = 0;
			Scalar converted;
			if (!component.ReadVariable(member, *from, payload) ||
				!ConvertNumeric(source, destination, FromStoredScriptValue(source, payload), converted,
					NumericConversion::Exact))
				return false;
			const auto field = std::lower_bound(component.variables.begin(), component.variables.end(), member,
				[](const auto& variable, Id key) { return variable.id < key; });
			field->type = *to;
			field->value = ToStoredScriptValue(destination, converted);
			return true;
		}

		bool MigrateStructFields(std::span<const wi::gameplay::ActorScriptComponent::StructField> stored,
			ValueType type, StructSchema schema, std::vector<wi::gameplay::ActorScriptComponent::StructField>& next,
			Id& invalid_field, std::size_t& budget, std::size_t depth)
		{
			using Component = wi::gameplay::ActorScriptComponent;
			const auto layout = schema.layout(schema.context, type);
			next.reserve(layout.size());
			auto prior = stored.begin();
			for (const auto& field : layout)
			{
				invalid_field = field.id;
				while (prior != stored.end() && prior->id < field.id)
					++prior;
				if (prior == stored.end() || prior->id != field.id)
				{
					if (!StoreStructDefault(field, schema, {}, next.emplace_back(), budget, depth))
						return false;
					continue;
				}

				const auto source = *ScriptType(prior->type, prior->enum_type, prior->struct_type);
				if (source == field.type)
				{
					if (IsEnumType(source) && !schema.valid_case(schema.context, source, prior->value))
						return false;
					if (IsStructType(source))
					{
						auto& child = next.emplace_back();
						child.id = field.id;
						child.type = Component::VariableType::Struct;
						child.struct_type = prior->struct_type;
						if (!MigrateStructFields(prior->fields, source, schema, child.fields, invalid_field, budget, depth + 1))
							return false;
					}
					else
						next.push_back(*prior);
					continue;
				}

				Scalar converted;
				if (!ConvertNumeric(source, field.type, FromStoredScriptValue(source, prior->value), converted,
					NumericConversion::Exact) || !StoreStructField({field.id, field.type, converted}, {}, {}, next.emplace_back()))
					return false;
			}
			return true;
		}

		bool MigrateStructField(wi::gameplay::ActorScriptComponent& component, const ScriptVariableDefinition& before,
			const ScriptVariableDefinition& after, Id& invalid_field)
		{
			using Component = wi::gameplay::ActorScriptComponent;
			const auto type = StructTypeId(before.type);
			std::span<const Component::StructField> stored;
			if (!component.ReadStruct(before.member, type, stored) ||
				!StoredStructMatches(stored, before.type, MakeStructSchema(before), invalid_field))
				return false;
			std::vector<Component::StructField> next;
			auto budget = MaxExpandedStructFields;
			return MigrateStructFields(stored, after.type, MakeStructSchema(after), next, invalid_field, budget, 1) &&
				component.WriteStruct(after.member, type, std::move(next));
		}

		std::optional<std::string> DescribeObjectValue(const wi::scene::Scene& scene,
			const wi::gameplay::TypeRegistry& registry, wi::gameplay::ObjectRuntime& objects, Scalar value);

		bool ReadDebugStruct(std::span<const wi::gameplay::ActorScriptComponent::StructField> stored,
			std::vector<DebugStructField>& output, const wi::scene::Scene& scene,
			const wi::gameplay::TypeRegistry& registry, wi::gameplay::ObjectRuntime* objects,
			StrongObjectAccess strong_objects = {})
		{
			output.reserve(stored.size());
			for (const auto& field : stored)
			{
				const auto type = *ScriptType(field.type, field.enum_type, field.struct_type);
				Scalar payload = IsEnumType(type) || IsObjectType(type) ?
					EncodeU64(field.value) : FromStoredScriptValue(type, field.value);
				if ((type == ValueType::Object || type == ValueType::StrongObject) && field.value != wi::ecs::INVALID_ENTITY)
				{
					if (!objects)
						return false;
					const auto token = objects->ObjectValueForEntity(field.value);
					if (token == 0)
						return false;
					payload = EncodeU64(token);
					if (type == ValueType::StrongObject && !strong_objects.Create(payload, payload))
						return false;
				}
				auto& value = output.emplace_back(DebugStructField{field.id, type, payload});
				if (type == ValueType::String)
					value.text = field.text;
				else if (IsObjectType(type))
				{
					if (payload == 0)
						value.text = "null";
					else
					{
						Scalar object = payload;
						if (type == ValueType::StrongObject && !strong_objects.ToObject(payload, object))
							return false;
						const auto description = DescribeObjectValue(scene, registry, *objects, object);
						if (!description)
							return false;
						value.text = *description;
					}
				}
				if (IsStructType(type))
					if (!ReadDebugStruct(field.fields, value.fields, scene, registry, objects, strong_objects))
						return false;
			}
			return true;
		}

		std::optional<std::string> DescribeObjectValue(const wi::scene::Scene& scene,
			const wi::gameplay::TypeRegistry& registry, wi::gameplay::ObjectRuntime& objects, Scalar value)
		{
			if (value == 0)
				return std::string("null");
			const auto entity = objects.ResolveObjectEntity(DecodeU64(value));
			if (entity == wi::ecs::INVALID_ENTITY)
				return std::nullopt;
			const auto* actor = scene.gameplay_actors.GetComponent(entity);
			const auto* type = actor ? registry.FindType(actor->type_id) : nullptr;
			if (!type)
				return std::nullopt;
			std::string result;
			if (const auto* name = scene.names.GetComponent(entity); name && !name->name.empty())
				result = name->name + " (" + type->name + ')';
			else
				result = "entity:" + std::to_string(entity) + " (" + type->name + ')';
			return result;
		}

		struct TargetEntry
		{
			Signature signature;
			GraphKind kind;
			std::shared_ptr<const VerifiedBytecode> bytecode;
			std::shared_ptr<const NativePatch> module;
		};

		using Targets = std::map<FunctionId, TargetEntry>;

		using ProfileClock = std::chrono::steady_clock;

		struct FunctionCapture
		{
			std::mutex mutex;
			std::map<FunctionId, std::array<DebugFunctionProfile, 2>> statistics;
			using NodeKey = std::pair<FunctionId, Id>;
			std::map<NodeKey, std::array<DebugNodeProfile, 2>> nodes;
			const bool include_nodes;

			explicit FunctionCapture(bool include_nodes) : include_nodes(include_nodes) {}

			void Register(const ProgramIR& program)
			{
				std::scoped_lock lock(mutex);
				for (const auto& [id, function] : program.functions)
				{
					statistics.try_emplace(id, std::array<DebugFunctionProfile, 2>{
						DebugFunctionProfile{id, TargetKind::Bytecode}, DebugFunctionProfile{id, TargetKind::Native}});
					if (!include_nodes)
						continue;
					const auto register_node = [&](SourceLocation source)
					{
						if (source.node)
							nodes.try_emplace(NodeKey{id, source.node}, std::array<DebugNodeProfile, 2>{
								DebugNodeProfile{id, source.node, TargetKind::Bytecode},
								DebugNodeProfile{id, source.node, TargetKind::Native}});
					};
					for (const auto& block : function.blocks)
					{
						for (const auto& instruction : block.instructions)
							register_node(instruction.source);
						register_node(block.end.source);
					}
				}
			}

			void Record(FunctionId id, bool native, Fault fault, ProfileClock::duration wall,
				ProfileClock::duration children)
			{
				using std::chrono::duration_cast;
				using std::chrono::nanoseconds;
				std::scoped_lock lock(mutex);
				const auto found = statistics.find(id);
				if (found == statistics.end())
					return;
				auto& entry = found->second[native ? 1 : 0];
				++entry.calls;
				entry.faults += fault != Fault::None;
				entry.wall_ns += duration_cast<nanoseconds>(wall).count();
				entry.self_wall_ns += duration_cast<nanoseconds>(wall - std::min(wall, children)).count();
			}

			void RecordNode(SourceLocation source, bool native, std::uint64_t self_ns)
			{
				std::scoped_lock lock(mutex);
				const auto found = nodes.find(NodeKey{source.function, source.node});
				if (found == nodes.end())
					return;
				auto& entry = found->second[native ? 1 : 0];
				++entry.operations;
				entry.self_wall_ns += self_ns;
			}

			std::vector<DebugFunctionProfile> Snapshot(std::vector<DebugNodeProfile>* node_rows)
			{
				std::scoped_lock lock(mutex);
				std::vector<DebugFunctionProfile> result;
				for (const auto& [id, entries] : statistics)
					for (const auto& entry : entries)
						if (entry.calls)
							result.push_back(entry);
				if (node_rows)
					for (const auto& [key, entries] : nodes)
						for (const auto& entry : entries)
							if (entry.operations)
								node_rows->push_back(entry);
				return result;
			}
		};

		struct ResumableProfile
		{
			struct Frame
			{
				FunctionId function;
				ProfileClock::duration self{};
				ProfileClock::duration children{};
			};

			// Routed updates use the VM's default frame limit.
			std::array<Frame, Limits{}.frames> frames;
			std::size_t depth = 0;
			FunctionCapture* capture = nullptr;
			ProfileClock::time_point sampled;

			void Account() noexcept
			{
				const auto now = ProfileClock::now();
				if (depth)
					frames[depth - 1].self += now - sampled;
				sampled = now;
			}

			void Complete(Fault fault)
			{
				const auto& frame = frames[--depth];
				const auto wall = frame.self + frame.children;
				capture->Record(frame.function, false, fault, wall, frame.children);
				if (depth)
					frames[depth - 1].children += wall;
			}

			BytecodeFrameHooks Begin(FunctionCapture& active_capture, const BytecodeExecution& execution) noexcept
			{
				capture = &active_capture;
				if (depth == 0)
				{
					// A capture can begin while a call is paused inside a child.
					for (auto level = execution.FrameCount(); level != 0; --level)
						frames[depth++] = {execution.Inspect(level - 1)->location.function};
				}
				sampled = ProfileClock::now();
				return {this,
					[](void* context, FunctionId function) noexcept {
						auto& profile = *static_cast<ResumableProfile*>(context);
						profile.Account();
						profile.frames[profile.depth++] = {function};
					},
					[](void* context) noexcept {
						auto& profile = *static_cast<ResumableProfile*>(context);
						profile.Account();
						profile.Complete(Fault::None);
					}};
			}

			void End(Fault fault)
			{
				Account();
				if (fault != Fault::None)
					while (depth)
						Complete(fault);
				capture = nullptr;
			}

			void Clear() noexcept { depth = 0; }
		};

		struct ExecutionWatch
		{
			const FunctionId function;
			std::map<Id, std::atomic_uint8_t> nodes;

			ExecutionWatch(FunctionId function, const FunctionIR& code) : function(function)
			{
				const auto add = [&](SourceLocation source)
				{
					if (source.node)
						nodes.try_emplace(source.node, 0);
				};
				for (const auto& block : code.blocks)
				{
					for (const auto& operation : block.instructions)
						add(operation.source);
					add(block.end.source);
				}
			}

			void Mark(SourceLocation source, bool native) noexcept
			{
				if (source.function != function)
					return;
				const auto node = nodes.find(source.node);
				if (node != nodes.end())
					node->second.fetch_or(native ? 2 : 1, std::memory_order_relaxed);
			}

			void Drain(std::vector<DebugExecutedNode>& result)
			{
				for (auto& [id, bits] : nodes)
				{
					const auto backends = bits.exchange(0, std::memory_order_relaxed);
					if (backends)
						result.push_back({id, (backends & 1) != 0, (backends & 2) != 0});
				}
			}
		};

		struct Invocation
		{
			std::shared_ptr<const Targets> snapshot;
			NativeHost native;
			std::size_t depth = 0;
			DebugFaultTrace* trace = nullptr;
			FunctionCapture* profile = nullptr;
			ExecutionWatch* execution = nullptr;
			ProfileClock::duration child_wall{};

			static std::uint64_t Nanoseconds(ProfileClock::duration duration) noexcept
			{
				return std::chrono::duration_cast<std::chrono::nanoseconds>(duration).count();
			}

			static DebugOperationToken BeginOperation(void* context) noexcept
			{
				const auto& invocation = *static_cast<Invocation*>(context);
				return {Nanoseconds(ProfileClock::now().time_since_epoch()), Nanoseconds(invocation.child_wall)};
			}

			template<bool Native>
			static void EndOperation(void* context, SourceLocation source, DebugOperationToken token) noexcept
			{
				const auto& invocation = *static_cast<Invocation*>(context);
				if (invocation.profile && invocation.profile->include_nodes)
				{
					const auto wall = Nanoseconds(ProfileClock::now().time_since_epoch()) - token.started_ns;
					const auto children = Nanoseconds(invocation.child_wall) - token.children_ns;
					invocation.profile->RecordNode(source, Native, wall - std::min(wall, children));
				}
				if (invocation.execution)
					invocation.execution->Mark(source, Native);
			}

			DebugOperationHooks Operations(bool native) noexcept
			{
				const bool timing = profile && profile->include_nodes;
				if (!timing && !execution)
					return {};
				return {this, timing ? BeginOperation : nullptr, native ? EndOperation<true> : EndOperation<false>};
			}

			static RunResult Call(void* context, FunctionId id, const Scalar* args, std::size_t count, SourceLocation caller) noexcept
			{
				auto& invocation = *static_cast<Invocation*>(context);
				if (invocation.trace && invocation.depth != 0)
					invocation.trace->callers[invocation.depth - 1] = caller;
				const auto finish = [&](RunResult result)
				{
					if (result.fault != Fault::None && invocation.trace && invocation.trace->fault == Fault::None)
					{
						invocation.trace->fault = result.fault;
						invocation.trace->location = result.location;
						invocation.trace->count = invocation.depth;
					}
					return result;
				};
				const auto fault = [&](Fault reason) -> RunResult
				{
					return {reason, 0, {id, 0, 0}};
				};
				if (invocation.depth >= DebugFaultTrace::MaxDepth)
					return finish(fault(Fault::StackLimit));
				const auto found = invocation.snapshot->find(id);
				if (found == invocation.snapshot->end())
					return finish(fault(Fault::InvalidEntry));
				const auto& target = found->second;
				const auto& parameters = target.signature.parameters;
				if (parameters.size() != count)
					return finish(fault(Fault::InvalidArguments));
				for (std::size_t i = 0; i < count; ++i)
					if (!IsEnumType(parameters[i]) && !IsStructType(parameters[i]) &&
						!ValidValue(parameters[i], args[i], invocation.native.strings, invocation.native.objects,
							invocation.native.strong_objects))
						return finish(fault(Fault::InvalidArguments));

				ProfileClock::time_point started;
				ProfileClock::duration previous_children{};
				if (invocation.profile)
				{
					started = ProfileClock::now();
					previous_children = std::exchange(invocation.child_wall, {});
				}
				++invocation.depth;
				RunResult result;
				try
				{
					if (target.module)
					{
						const auto entry = target.module->Find(id);
						const PatchHost host{&invocation, Call, Native, invocation.Operations(true),
							invocation.native.strings, invocation.native.structs, invocation.native.objects,
							invocation.native.strong_objects};
						result = entry ? entry(host, args, count) : fault(Fault::InvalidEntry);
					}
					else
					{
						result = Execute(*target.bytecode, id, {args, count}, invocation.native, {},
							{&invocation, Call, invocation.Operations(false)});
					}
				}
				catch (...)
				{
					// Host allocation failures cannot unwind into a patch module.
					result = fault(Fault::Runtime);
				}
				--invocation.depth;
				if (invocation.profile)
				{
					const auto wall = ProfileClock::now() - started;
					const auto children = std::exchange(invocation.child_wall, previous_children + wall);
					invocation.profile->Record(id, bool(target.module), result.fault, wall, children);
				}
				return finish(result);
			}

			static bool Native(void* context, BindingId id, const Scalar* args, std::size_t count,
				Scalar* result) noexcept
			{
				const auto host = static_cast<Invocation*>(context)->native;
				return host.call && host.call(host.context, id, {args, count}, *result);
			}
		};

		using Breakpoints = std::map<std::pair<FunctionId, Id>, std::optional<DebugCondition>>;

		template<typename Integer>
		bool ParseDebugIndex(std::string_view text, Integer& value)
		{
			if (text.empty())
				return false;
			const auto end = text.data() + text.size();
			const auto result = std::from_chars(text.data(), end, value);
			return result.ec == std::errc{} && result.ptr == end;
		}

		std::optional<DebugSlot> ParseDebugSlot(std::string_view text)
		{
			DebugSlot slot{};
			if (text.starts_with("arg"))
			{
				slot.kind = DebugSlot::Kind::Parameter;
				text.remove_prefix(3);
			}
			else if (text.starts_with("local"))
			{
				slot.kind = DebugSlot::Kind::Local;
				text.remove_prefix(5);
			}
			else
				return std::nullopt;
			if (!ParseDebugIndex(text, slot.index))
				return std::nullopt;
			return slot;
		}

		std::optional<DebugValue> ReadDebugSlot(const BytecodeFrameView& frame, DebugSlot slot) noexcept
		{
			const bool parameter = slot.kind == DebugSlot::Kind::Parameter;
			const auto values = parameter ? frame.parameters : frame.locals;
			if (slot.index >= values.size())
				return std::nullopt;
			const auto type = parameter ? frame.parameter_types[slot.index] : frame.local_slots[slot.index].type;
			return DebugValue{type, values[slot.index]};
		}

		struct NodeVisit
		{
			SourceLocation source;
			Slot instruction;
			std::size_t depth;
		};

		struct StepProbe
		{
			const Breakpoints& breakpoints;
			std::optional<NodeVisit> skip;
			bool step_node;

			static bool Pause(void* context, const BytecodeFrameView& frame) noexcept
			{
				auto& probe = *static_cast<StepProbe*>(context);
				if (probe.skip)
				{
					const auto& origin = *probe.skip;
					if (frame.depth == origin.depth && frame.location.function == origin.source.function &&
						frame.location.node == origin.source.node && frame.instruction > origin.instruction)
					{
						probe.skip->instruction = frame.instruction;
						return false;
					}
					probe.skip.reset();
				}
				if (probe.step_node)
					return true;
				const auto found = probe.breakpoints.find({frame.location.function, frame.location.node});
				if (found == probe.breakpoints.end())
					return false;
				if (!found->second)
					return true;
				const auto& condition = *found->second;
				const auto observed = ReadDebugSlot(frame, condition.slot);
				if (!observed || observed->type != condition.type)
					return false;
				if (observed->type == ValueType::F32)
					return DecodeF32(observed->value) == DecodeF32(condition.equals);
				if (observed->type == ValueType::F64)
					return DecodeF64(observed->value) == DecodeF64(condition.equals);
				return observed->value == condition.equals;
			}
		};

		struct BuildJob
		{
			wi::jobsystem::context context;
			std::atomic<bool> cancelled{false};
			std::atomic<bool> ready{false};
			std::uint64_t generation = 0;
			bool defer_schema = false;
			const ScriptWorld* migration_world = nullptr;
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
		DebugMode mode;
		ProgramIR last_compiled;
		// A pending structural or native-only patch can be ahead of the running schema.
		ScriptVariableDefinitions active_variables;
		ClassBaseAssets active_class_bases;
		ClassNativeTypes active_class_native_types;
		StructLayouts active_struct_layouts;

		std::uint64_t generation = 0;
		bool running = true;
		bool reused_native_object = false;
		CompileError error;
		DebugFaultTrace lifecycle_trace;
		Breakpoints breakpoints;
		std::shared_ptr<const VerifiedBytecode> debugger_code;
		std::set<FunctionId> debug_routes;
		bool debug_routes_dirty = true;
		ScriptWorld* update_world = nullptr;
		ScriptWorld* task_world = nullptr;
		std::unique_ptr<ScriptWorldTaskScope> task_scope;
		ScriptWorld* stop_world = nullptr;
		ScriptWorld::StopHandlerId stop_handler_id = 0;
		std::size_t update_actor = 0;
		StringStorage paused_strings;
		StructStorage paused_structs;
		std::unique_ptr<StrongObjectStorage> paused_objects;
		std::unique_ptr<BytecodeExecution> paused_update;
		wi::gameplay::ObjectHandle paused_actor;
		std::atomic<std::shared_ptr<const Targets>> active;
		std::mutex invocation_gate;
		std::shared_ptr<FunctionCapture> profile;
		ResumableProfile resumable_profile;
		std::shared_ptr<ExecutionWatch> execution;
		FunctionId watched_graph;
		std::uint64_t watched_generation = 0;
		std::atomic_size_t invocation_count{0};
		std::unique_ptr<BuildJob> latest;
		std::vector<std::unique_ptr<BuildJob>> retired;

		State(NativePatch::Toolchain tools, BindingSignatures signatures, DebugMode execution_mode)
			: toolchain(std::move(tools)), bindings(std::move(signatures)), mode(execution_mode) {}

		void RefreshDebugRoutes()
		{
			if (!debug_routes_dirty)
				return;
			debug_routes.clear();
			if (!breakpoints.empty() && debugger_code)
			{
				std::map<FunctionId, std::vector<FunctionId>> callers;
				std::vector<FunctionId> pending;
				for (const auto& [id, fn] : debugger_code->Functions())
				{
					const bool has_breakpoint = std::ranges::any_of(fn.source, [&](SourceLocation source) {
						return breakpoints.contains({id, source.node});
					});
					if (has_breakpoint && debug_routes.insert(id).second)
						pending.push_back(id);
					for (const auto& op : fn.code)
						if (op.opcode == Opcode::Call)
							callers[op.callee].push_back(id);
				}
				// Walk the reverse call graph once. The visited set also handles recursion.
				while (!pending.empty())
				{
					const auto callee = pending.back();
					pending.pop_back();
					const auto upstream = callers.find(callee);
					if (upstream == callers.end())
						continue;
					for (const auto caller : upstream->second)
						if (debug_routes.insert(caller).second)
							pending.push_back(caller);
				}
			}
			debug_routes_dirty = false;
		}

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
		state->task_scope.reset();
		state->task_world = nullptr;
		if (state->stop_world && state->stop_handler_id != 0)
			state->stop_world->RemoveStopHandler(state->stop_handler_id);
		state->stop_world = nullptr;
		state->stop_handler_id = 0;
		if (state->latest)
		{
			state->latest->cancelled.store(true, std::memory_order_release);
			wi::jobsystem::Wait(state->latest->context);
		}
		for (const auto& job : state->retired)
			wi::jobsystem::Wait(job->context);
	}

	bool DebugSession::ManualCompile(std::span<const Source* const> assets, ScriptWorld* world)
	{
		auto& s = *state;
		if (!s.running)
			return false;
		if (Paused())
		{
			s.error = {{}, "cannot compile while a script update is paused"};
			Stop();
			return false;
		}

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
		if (s.profile)
			s.profile->Register(ir);
		const bool live_world = world && world->Running();
		const bool layout_changed = s.active.load(std::memory_order_acquire) &&
			ir.struct_layouts != s.active_struct_layouts;
		// Hybrid body edits can run in bytecode immediately. A layout change waits
		// for the native build so a compiler failure cannot commit scene storage.
		const bool await_native = s.mode != DebugMode::Interpreted && (s.latest || !changed.empty()) &&
			(s.mode == DebugMode::NativeOnly || layout_changed ||
				(changed.empty() && s.latest && s.latest->defer_schema));
		const bool inheritance_changed = ir.class_bases != s.active_class_bases;
		const bool native_type_changed = ir.class_native_types != s.active_class_native_types;
		const bool schema_changed = ir.class_variables != s.active_variables || inheritance_changed || native_type_changed;
		const bool migrate = !await_native && live_world && schema_changed;
		const auto* migration_world = await_native && live_world && (schema_changed || layout_changed) ? world : nullptr;
		std::unique_lock<std::mutex> migration_gate;
		if (!await_native && (migrate || layout_changed || inheritance_changed || native_type_changed))
		{
			migration_gate = std::unique_lock(s.invocation_gate);
			if (s.invocation_count.load() != 0 || (live_world && world->backend.context != this))
			{
				s.error = {{}, "script schema cannot change with active calls or an incompatible play backend"};
				Stop();
				return false;
			}
		}
		const auto activate_schema = [&]()
		{
			if (await_native)
				return true;
			// Make all allocations before modifying live instances.
			auto variables = ir.class_variables;
			auto class_bases = ir.class_bases;
			auto class_native_types = ir.class_native_types;
			auto layouts = ir.struct_layouts;
			if (migrate && !MigrateVariables(*world, variables))
			{
				Stop();
				return false;
			}
			s.active_variables = std::move(variables);
			s.active_class_bases = std::move(class_bases);
			s.active_class_native_types = std::move(class_native_types);
			s.active_struct_layouts = std::move(layouts);
			return true;
		};
		if (changed.empty())
		{
			if (!activate_schema())
				return false;
			if (await_native)
			{
				s.latest->defer_schema = true;
				if (live_world)
					s.latest->migration_world = migration_world;
			}
			s.last_compiled = std::move(ir);
			return true;
		}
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

		std::unique_ptr<BuildJob> next_job;
		if (s.mode != DebugMode::Interpreted)
		{
			next_job = std::make_unique<BuildJob>();
			next_job->generation = generation;
			next_job->defer_schema = await_native;
			next_job->migration_world = migration_world;
			next_job->functions = std::move(affected);
			next_job->candidate = candidate;
			next_job->context.priority = priority;
			next_job->toolchain = s.toolchain;
			std::ostringstream source;
			WritePatchCpp(source, ir, next_job->functions);
			next_job->source = std::move(source).str();
		}

		s.Retire();
		if (!activate_schema())
			return false;
		s.last_compiled = std::move(ir);
		if (!await_native)
		{
			s.debugger_code = bytecode;
			s.debug_routes_dirty = true;
			s.active.store(std::move(candidate), std::memory_order_release);
		}
		if (!next_job)
			return true;

		s.latest = std::move(next_job);
		auto* job = s.latest.get();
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

	// Called on the scene owner thread with new invocations excluded. Stage
	// every affected component before changing any live storage.
	bool DebugSession::MigrateVariables(ScriptWorld& world, const ScriptVariableDefinitions& definitions)
	try
	{
		using Component = wi::gameplay::ActorScriptComponent;
		const auto& previous = state->active_variables;
		const std::vector<ScriptVariableDefinition> empty;
		const auto fields = [&](const ScriptVariableDefinitions& schema, Id asset) -> const auto&
		{
			const auto found = schema.find(asset);
			return found == schema.end() ? empty : found->second;
		};
		const auto fail = [&](Id asset, Id member, std::string message)
		{
			state->error = {{{asset, 0}, 0, 0},
				std::move(message) + " (member " + std::to_string(member) + ")"};
			return false;
		};
		std::vector<std::pair<Component*, Component>> prepared;
		for (const auto& entry : world.entries)
		{
			const auto& old_fields = fields(previous, entry.asset);
			const auto& new_fields = fields(definitions, entry.asset);
			if (old_fields == new_fields)
				continue;
			const auto entity = world.objects->Resolve(entry.actor);
			auto* current = world.scene.actor_scripts.GetComponent(entity);
			if (entity == wi::ecs::INVALID_ENTITY || !current || current->asset != entry.asset)
				return fail(entry.asset, 0, "script attachment changed during play");
			auto next = *current;
			for (const auto& old_field : old_fields)
			{
				const auto replacement = std::ranges::find(new_fields, old_field.member,
					&ScriptVariableDefinition::member);
				if (replacement == new_fields.end())
				{
					const auto end = std::remove_if(next.variables.begin(), next.variables.end(),
						[&](const auto& variable) { return variable.id == old_field.member; });
					while (next.variables.end() != end)
						next.variables.pop_back();
				}
				else if (replacement->type != old_field.type &&
					!ConvertNumericField(next, old_field.member, old_field.type, replacement->type))
				{
					return fail(entry.asset, old_field.member, "incompatible script field type change (no lossless conversion for stored value)");
				}
				else if (IsStructType(old_field.type) && replacement->struct_layouts != old_field.struct_layouts)
				{
					Id leaf = 0;
					if (!MigrateStructField(next, old_field, *replacement, leaf))
						return fail(entry.asset, old_field.member, "incompatible stored struct layout or value" +
							(leaf ? " at field " + std::to_string(leaf) : ""));
				}
			}
			const VariableInitializer initializer{&next, ScriptWorld::InitializeActorScriptVariable,
				ScriptWorld::InitializeActorScriptString, ScriptWorld::InitializeActorScriptEnum,
				ScriptWorld::InitializeActorScriptStruct};
			for (const auto& field : new_fields)
			{
				if (!InitializeField(initializer, field))
					return fail(entry.asset, field.member, IsEnumType(field.type) ?
						"incompatible stored enum type or case during migration" : IsStructType(field.type) ?
						"incompatible stored struct layout or field value during migration" : "invalid stored script field during migration");
			}
			prepared.emplace_back(current, std::move(next));
		}
		for (auto& [current, next] : prepared)
			current->variables = std::move(next.variables);
		return true;
	}

	catch (...)
	{
		state->error = {{}, "could not stage the script field migration"};
		return false;
	}

	void DebugSession::Publish(ScriptWorld* world)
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
		if (job->migration_world && world != job->migration_world)
			return;
		const bool layout_changed = job->defer_schema && s.last_compiled.struct_layouts != s.active_struct_layouts;
		const bool migrate = job->defer_schema && world && world->Running() &&
			s.last_compiled.class_variables != s.active_variables;
		const bool inheritance_changed = job->defer_schema &&
			s.last_compiled.class_bases != s.active_class_bases;
		const bool native_type_changed = job->defer_schema &&
			s.last_compiled.class_native_types != s.active_class_native_types;
		if ((layout_changed || migrate || inheritance_changed || native_type_changed) && Paused())
			return;
		std::unique_lock<std::mutex> migration_gate;
		if (migrate || layout_changed || inheritance_changed || native_type_changed)
		{
			migration_gate = std::unique_lock(s.invocation_gate);
			if (s.invocation_count.load() != 0)
				return; // Retry this ready patch at the next owner-thread safe point.
			if (world && world->Running() && world->backend.context != this)
			{
				s.error = {{}, "script schema cannot change with an incompatible play backend"};
				Stop();
				return;
			}
		}
		ScriptVariableDefinitions next_variables;
		StructLayouts next_layouts;
		ClassBaseAssets next_class_bases;
		ClassNativeTypes next_class_native_types;
		if (job->defer_schema)
		{
			next_variables = s.last_compiled.class_variables;
			next_class_bases = s.last_compiled.class_bases;
			next_class_native_types = s.last_compiled.class_native_types;
			next_layouts = s.last_compiled.struct_layouts;
		}
		auto published = std::make_shared<Targets>(*job->candidate);
		for (const auto id : job->functions)
		{
			auto& target = published->at(id);
			target.module = job->module;
			target.bytecode.reset();
		}
		if (migrate && !MigrateVariables(*world, next_variables))
		{
			Stop();
			return;
		}
		if (job->defer_schema)
		{
			s.active_variables = std::move(next_variables);
			s.active_class_bases = std::move(next_class_bases);
			s.active_class_native_types = std::move(next_class_native_types);
			s.active_struct_layouts = std::move(next_layouts);
			if (s.mode == DebugMode::Hybrid)
			{
				s.debugger_code = job->candidate->at(*job->functions.begin()).bytecode;
				s.debug_routes_dirty = true;
			}
		}
		s.reused_native_object = job->module->ReusedObject();
		s.active.store(std::move(published), std::memory_order_release);
		s.Retire();
	}

	void DebugSession::Stop()
	{
		state->task_scope.reset();
		state->task_world = nullptr;
		if (state->stop_world && state->stop_handler_id != 0)
			state->stop_world->RemoveStopHandler(state->stop_handler_id);
		state->stop_world = nullptr;
		state->stop_handler_id = 0;
		DiscardPausedUpdate();
		state->running = false;
		state->active.store({}, std::memory_order_release);
		state->Retire();
	}

	bool DebugSession::Running() const { return state->running; }
	ScriptWorldTaskScope* DebugSession::TaskScope() noexcept { return state->task_scope.get(); }
	bool DebugSession::WaitingForNative() const { return state->latest != nullptr; }
	bool DebugSession::NativeBuildReady() const noexcept
	{
		return state->latest && state->latest->ready.load(std::memory_order_acquire);
	}
	bool DebugSession::WaitingForStructuralReload() const
	{
		return state->latest && state->latest->defer_schema && state->active.load(std::memory_order_acquire) &&
			(state->mode == DebugMode::Hybrid || state->last_compiled.struct_layouts != state->active_struct_layouts);
	}
	bool DebugSession::LastNativeBuildReusedObject() const noexcept { return state->reused_native_object; }

	void DebugSession::StartProfiling(bool include_nodes)
	{
		auto capture = std::make_shared<FunctionCapture>(include_nodes);
		capture->Register(state->last_compiled);
		std::scoped_lock lock(state->invocation_gate);
		state->resumable_profile.Clear();
		state->profile = std::move(capture);
	}

	std::vector<DebugFunctionProfile> DebugSession::FinishProfiling(std::vector<DebugNodeProfile>* nodes)
	{
		if (nodes)
			nodes->clear();
		std::shared_ptr<FunctionCapture> capture;
		{
			std::scoped_lock lock(state->invocation_gate);
			state->resumable_profile.Clear();
			capture = std::exchange(state->profile, {});
		}
		return capture ? capture->Snapshot(nodes) : std::vector<DebugFunctionProfile>{};
	}

	void DebugSession::WatchExecution(FunctionId graph)
	{
		auto& s = *state;
		if (graph == s.watched_graph && s.generation == s.watched_generation)
			return;
		std::shared_ptr<ExecutionWatch> watch;
		const auto found = s.last_compiled.functions.find(graph);
		if (found != s.last_compiled.functions.end())
			watch = std::make_shared<ExecutionWatch>(graph, found->second);
		std::scoped_lock lock(s.invocation_gate);
		s.watched_graph = graph;
		s.watched_generation = s.generation;
		s.execution = std::move(watch);
	}

	void DebugSession::DrainExecution(std::vector<DebugExecutedNode>& nodes)
	{
		nodes.clear();
		if (state->execution)
			state->execution->Drain(nodes);
	}

	std::optional<DebugWatch> ParseDebugWatch(std::string_view text)
	{
		for (const auto& [prefix, kind] : {std::pair{"self.field.", DebugActorWatch::Kind::ScriptField},
			std::pair{"self.native.", DebugActorWatch::Kind::NativeProperty}})
		{
			if (text.starts_with(prefix))
			{
				Id member = 0;
				if (!ParseDebugIndex(text.substr(std::string_view(prefix).size()), member) || member == 0)
					return std::nullopt;
				return DebugActorWatch{kind, member};
			}
		}
		DebugFrameWatch watch{};
		if (const auto separator = text.find('.'); separator != std::string_view::npos)
		{
			if (!ParseDebugIndex(text.substr(0, separator), watch.frame_from_top))
				return std::nullopt;
			text.remove_prefix(separator + 1);
		}
		const auto slot = ParseDebugSlot(text);
		if (!slot)
			return std::nullopt;
		watch.slot = *slot;
		return watch;
	}

	std::optional<DebugCondition> ParseBreakpointCondition(std::string_view text)
	{
		const auto colon = text.find(':');
		const auto equals = text.find('=');
		if (colon == std::string_view::npos || equals == std::string_view::npos || equals < colon)
			return std::nullopt;
		const auto slot = ParseDebugSlot(text.substr(0, colon));
		const auto type = ParseScalarType(text.substr(colon + 1, equals - colon - 1));
		Scalar value;
		if (!slot || !type || !ParseScalarLiteral(*type, text.substr(equals + 1), value))
			return std::nullopt;
		return DebugCondition{*slot, *type, value};
	}

	void DebugSession::SetBreakpoint(FunctionId graph, Id node, bool enabled, std::optional<DebugCondition> condition)
	{
		if (!enabled)
			state->breakpoints.erase({graph, node});
		else if (graph.asset && graph.graph && node)
			state->breakpoints.insert_or_assign({graph, node}, condition);
		state->debug_routes_dirty = true;
	}

	bool DebugSession::Paused() const noexcept { return bool(state->paused_update); }

	std::optional<BytecodeFrameView> DebugSession::InspectPaused(std::size_t from_top) const noexcept
	{
		return state->paused_update ? state->paused_update->Inspect(from_top) : std::nullopt;
	}

	Id DebugSession::ResolvePausedActor(const ScriptWorld& world) const
	{
		const auto& s = *state;
		if (!Paused() || s.update_world != &world || !world.running || world.backend.context != this ||
			s.update_actor >= world.entries.size() || world.entries[s.update_actor].actor != s.paused_actor)
			return wi::ecs::INVALID_ENTITY;
		const auto entity = world.objects->Resolve(s.paused_actor);
		const auto* script = entity != wi::ecs::INVALID_ENTITY ? world.scene.actor_scripts.GetComponent(entity) : nullptr;
		return script && script->asset == world.entries[s.update_actor].asset ? entity : wi::ecs::INVALID_ENTITY;
	}

	std::optional<DebugValue> DebugSession::ReadActorWatch(const ScriptWorld& world, Id entity, DebugActorWatch watch) const
	{
		const auto handle = state->paused_actor;
		if (watch.kind == DebugActorWatch::Kind::NativeProperty)
		{
			const wi::ecs::Entity actor_entity = world.objects->Resolve(handle);
			const auto* actor = actor_entity != wi::ecs::INVALID_ENTITY ? world.scene.gameplay_actors.GetComponent(actor_entity) : nullptr;
			const auto* actor_type = actor ? world.registry.FindType(actor->type_id) : nullptr;
			const auto* property = actor_type ? world.registry.FindProperty(actor_type->id, watch.member) : nullptr;
			const auto value_type = property ? ScriptPropertyValueType(property->type) : std::nullopt;
			uint64_t payload = 0;
			if (property && value_type && world.objects->ReadProperty(handle, property->id, property->type, payload))
			{
				const Scalar value = FromStoredScriptValue(*value_type, payload);
				if (ValidScalar(*value_type, value))
					return DebugValue{*value_type, value};
			}
			return std::nullopt;
		}
		auto* script = world.scene.actor_scripts.GetComponent(entity);
		if (!script || script->asset != world.entries[state->update_actor].asset)
			return std::nullopt;
		const auto schema = state->active_variables.find(script->asset);
		if (schema == state->active_variables.end())
			return std::nullopt;
		const auto field = std::ranges::find(schema->second, watch.member, &ScriptVariableDefinition::member);
		if (field == schema->second.end())
			return std::nullopt;
		if (field->type == ValueType::String)
		{
			std::string_view text;
			if (!script->ReadString(field->member, text))
				return std::nullopt;
			return DebugValue{ValueType::String, 0, std::string(text)};
		}
		if (IsStructType(field->type))
		{
			std::span<const wi::gameplay::ActorScriptComponent::StructField> stored;
			Id invalid_field = 0;
			if (!script->ReadStruct(field->member, StructTypeId(field->type), stored) ||
				!StoredStructMatches(stored, field->type, MakeStructSchema(*field), invalid_field))
				return std::nullopt;
			DebugValue result{field->type, 0};
			if (!ReadDebugStruct(stored, result.fields, world.scene, world.registry, world.objects.get(),
				state->paused_objects ? state->paused_objects->Access() : StrongObjectAccess{}))
				return std::nullopt;
			return result;
		}
		ActorBinding binding{*world.objects, handle, world.registry, script, script->asset};
		if (const auto native_type = state->active_class_native_types.find(script->asset);
			native_type != state->active_class_native_types.end())
			binding.required_native_type = native_type->second;
		binding.objects = MakeObjectAccess(*world.objects);
		if (state->paused_objects)
			binding.strong_objects = state->paused_objects->Access();
		const auto host = binding.Host();
		const BindingId id{ScriptVariableBindingTypeId(script->asset), ScriptVariableReadBindingMemberId(field->member, field->type)};
		Scalar value = 0;
		if (!host.call(host.context, id, {}, value))
			return std::nullopt;
		if (IsEnumType(field->type) && !std::ranges::binary_search(field->cases, DecodeU64(value)))
			return std::nullopt;
		DebugValue result{field->type, value};
		if (IsObjectType(field->type))
		{
			Scalar object = value;
			if (field->type == ValueType::StrongObject &&
				(!state->paused_objects || !state->paused_objects->Access().ToObject(value, object)))
				return std::nullopt;
			const auto description = DescribeObjectValue(world.scene, world.registry, *world.objects, object);
			if (!description)
				return std::nullopt;
			result.text = *description;
		}
		return result;
	}

	std::optional<std::string_view> DebugSession::ReadPausedString(Scalar value) const noexcept
	{
		std::string_view text;
		return Paused() && state->paused_strings.Access().Read(value, text) ? std::optional{text} : std::nullopt;
	}

	std::span<const StructField> DebugSession::ReadPausedStruct(ValueType type, Scalar value) const noexcept
	{
		std::span<const StructField> fields;
		if (Paused())
			state->paused_structs.Access().Read(type, value, fields);
		return fields;
	}

	std::optional<DebugValue> DebugSession::InspectWatch(DebugWatch watch, const ScriptWorld* world) const
	{
		if (const auto* slot = std::get_if<DebugFrameWatch>(&watch))
		{
			const auto frame = InspectPaused(slot->frame_from_top);
			return frame ? ReadDebugSlot(*frame, slot->slot) : std::nullopt;
		}
		const auto entity = world ? ResolvePausedActor(*world) : wi::ecs::INVALID_ENTITY;
		return entity != wi::ecs::INVALID_ENTITY ?
			ReadActorWatch(*world, entity, std::get<DebugActorWatch>(watch)) : std::nullopt;
	}

	std::optional<DebugActorInspection> DebugSession::InspectActor(const ScriptWorld& world) const
	{
		const auto entity = ResolvePausedActor(world);
		if (entity == wi::ecs::INVALID_ENTITY)
			return std::nullopt;
		const Id asset = world.entries[state->update_actor].asset;
		DebugActorInspection result{entity, asset};
		if (const auto* name = world.scene.names.GetComponent(entity))
			result.name = name->name;
		const auto append = [&](DebugActorWatch::Kind kind, Id member, std::string name = {})
		{
			const DebugActorWatch watch{kind, member};
			result.properties.push_back({watch, std::move(name), ReadActorWatch(world, entity, watch)});
		};
		if (const auto* actor = world.scene.gameplay_actors.GetComponent(entity))
			if (const auto* type = world.registry.FindType(actor->type_id))
			{
				result.native_type = type->name;
				for (const auto& property : type->properties)
					append(DebugActorWatch::Kind::NativeProperty, property.id, property.name);
			}
		if (const auto schema = state->active_variables.find(asset); schema != state->active_variables.end())
			for (const auto& field : schema->second)
				append(DebugActorWatch::Kind::ScriptField, field.member);
		return result;
	}

	std::optional<DebugActorInspection> DebugSession::InspectObject(const ScriptWorld& world, Scalar value) const
	{
		return InspectObject(world, ValueType::Object, value);
	}

	std::optional<DebugActorInspection> DebugSession::InspectObject(const ScriptWorld& world, ValueType value_type, Scalar value) const
	{
		if (!IsObjectType(value_type) || !value || !world.objects)
			return std::nullopt;
		if (value_type == ValueType::StrongObject)
		{
			Scalar weak = 0;
			if (!Paused() || !state->paused_objects || !state->paused_objects->Access().ToObject(value, weak))
				return std::nullopt;
			value = weak;
		}
		const auto handle = world.objects->ResolveObjectValue(DecodeU64(value));
		const auto entity = world.objects->Resolve(handle);
		const auto* actor = entity != wi::ecs::INVALID_ENTITY ? world.scene.gameplay_actors.GetComponent(entity) : nullptr;
		const auto* type = actor ? world.registry.FindType(actor->type_id) : nullptr;
		if (!handle || !type)
			return std::nullopt;
		auto* script = world.scene.actor_scripts.GetComponent(entity);
		const Id asset = script ? script->asset : 0;
		DebugActorInspection result{entity, asset};
		if (const auto* name = world.scene.names.GetComponent(entity))
			result.name = name->name;
		result.native_type = type->name;
		for (const auto& property : type->properties)
		{
			const auto value_type = ScriptPropertyValueType(property.type);
			uint64_t payload = 0;
			std::optional<DebugValue> inspected;
			if (value_type && world.objects->ReadProperty(handle, property.id, property.type, payload))
			{
				const Scalar value = FromStoredScriptValue(*value_type, payload);
				if (ValidScalar(*value_type, value))
					inspected = DebugValue{*value_type, value};
			}
			result.properties.push_back({{DebugActorWatch::Kind::NativeProperty, property.id}, property.name, inspected});
		}
		if (!script)
			return result;
		const auto schema = state->active_variables.find(asset);
		if (schema == state->active_variables.end())
			return result;
		for (const auto& field : schema->second)
		{
			std::optional<DebugValue> inspected;
			if (field.type == ValueType::String)
			{
				std::string_view text;
				if (script->ReadString(field.member, text))
					inspected = DebugValue{ValueType::String, 0, std::string(text)};
			}
			else if (IsStructType(field.type))
			{
				std::span<const wi::gameplay::ActorScriptComponent::StructField> stored;
				Id invalid_field = 0;
				if (script->ReadStruct(field.member, StructTypeId(field.type), stored) &&
					StoredStructMatches(stored, field.type, MakeStructSchema(field), invalid_field))
				{
					inspected.emplace(DebugValue{field.type, 0});
					if (!ReadDebugStruct(stored, inspected->fields, world.scene, world.registry, world.objects.get(),
						state->paused_objects ? state->paused_objects->Access() : StrongObjectAccess{}))
						inspected.reset();
				}
			}
			else
			{
				ActorBinding binding{*world.objects, handle, world.registry, script, asset};
				if (const auto native_type = state->active_class_native_types.find(asset);
					native_type != state->active_class_native_types.end())
					binding.required_native_type = native_type->second;
				binding.objects = MakeObjectAccess(*world.objects);
				if (state->paused_objects)
					binding.strong_objects = state->paused_objects->Access();
				const auto host = binding.Host();
				const BindingId id{ScriptVariableBindingTypeId(asset),
					ScriptVariableReadBindingMemberId(field.member, field.type)};
				Scalar payload = 0;
				if (host.call(host.context, id, {}, payload) &&
					(!IsEnumType(field.type) || std::ranges::binary_search(field.cases, DecodeU64(payload))))
				{
					inspected.emplace(DebugValue{field.type, payload});
					if (IsObjectType(field.type))
					{
						Scalar object = payload;
						if (field.type == ValueType::StrongObject &&
							(!state->paused_objects || !state->paused_objects->Access().ToObject(payload, object)))
							inspected.reset();
						else
							inspected->text = DescribeObjectValue(world.scene, world.registry, *world.objects, object);
					}
				}
			}
			result.properties.push_back({{DebugActorWatch::Kind::ScriptField, field.member}, {}, std::move(inspected)});
		}
		return result;
	}

	void DebugSession::DiscardPausedUpdate() noexcept
	{
		state->paused_update.reset();
		state->paused_strings.Reset();
		state->paused_structs.Reset();
		state->paused_objects.reset();
		state->resumable_profile.Clear();
		state->paused_actor = {};
		state->update_world = nullptr;
		state->update_actor = 0;
	}

	void DebugSession::WorldStopping(void* context) noexcept
	{
		auto& session = *static_cast<DebugSession*>(context);
		session.state->stop_world = nullptr;
		session.state->stop_handler_id = 0;
		session.DiscardPausedUpdate();
	}

	bool DebugSession::UpdateWorld(ScriptWorld& world, float dt, DebugResume action)
	{
		auto& s = *state;
		if (!s.running || !world.running || world.backend.context != this)
		{
			DiscardPausedUpdate();
			return false;
		}
		if (s.task_world != &world || !s.task_scope || !s.task_scope->Valid())
		{
			s.task_scope.reset();
			s.task_scope = std::make_unique<ScriptWorldTaskScope>(world);
			s.task_world = s.task_scope->Valid() ? &world : nullptr;
			if (!s.task_scope->Valid())
			{
				s.task_scope.reset();
				DiscardPausedUpdate();
				return false;
			}
		}
		if (s.stop_world != &world)
		{
			if (s.stop_world && s.stop_handler_id != 0)
				s.stop_world->RemoveStopHandler(s.stop_handler_id);
			s.stop_world = &world;
			s.stop_handler_id = world.AddStopHandler(this, WorldStopping);
			if (s.stop_handler_id == 0)
			{
				s.stop_world = nullptr;
				DiscardPausedUpdate();
				return false;
			}
		}
		if (s.update_world && s.update_world != &world)
			DiscardPausedUpdate();
		if (s.mode == DebugMode::NativeOnly)
			return world.Update(dt);
		if (Paused() && action == DebugResume::Wait)
			return true;
		s.RefreshDebugRoutes();
		if (!s.update_world && s.debug_routes.empty())
			return world.Update(dt);

		const auto fail = [&](RunResult result, std::size_t fault_callers_written = 0)
		{
			auto& trace = s.lifecycle_trace;
			if (trace.fault == Fault::None)
			{
				trace.fault = result.fault;
				trace.location = result.location;
				trace.count = fault_callers_written;
			}
			world.failure = result;
			DiscardPausedUpdate();
			world.Stop();
			return false;
		};
		if (!s.update_world)
		{
			world.objects->Update(dt);
			s.update_world = &world;
		}
		for (; s.update_actor < world.entries.size(); ++s.update_actor)
		{
			const auto& entry = world.entries[s.update_actor];
			const FunctionId id{entry.asset, entry.update};
			if (!Paused() && !s.debug_routes.contains(id))
			{
				if (!world.Run(entry.actor, entry.asset, entry.update))
					return fail(world.failure);
				continue;
			}
			const auto entity = world.objects->Resolve(entry.actor);
			if (!Paused() && (!entry.update || entity == wi::ecs::INVALID_ENTITY))
				continue;
			auto* attachment = entity == wi::ecs::INVALID_ENTITY ? nullptr : world.scene.actor_scripts.GetComponent(entity);
			if (!attachment || attachment->asset != entry.asset || (Paused() && s.paused_actor != entry.actor))
				return fail({Fault::Native, 0, {id, 0, 0}});

			StepProbe probe{s.breakpoints, {}, action == DebugResume::StepNode};
			if (const auto resume = InspectPaused())
				probe.skip = NodeVisit{resume->location, resume->instruction, resume->depth};
			else
			{
				s.paused_objects = std::make_unique<StrongObjectStorage>(*world.objects);
				s.paused_update = std::make_unique<BytecodeExecution>(s.debugger_code, id,
					std::span<const Scalar>{}, Limits{}, s.paused_strings.Access(), s.paused_structs.Access(s.paused_objects->Access()),
					MakeObjectAccess(*world.objects), s.paused_objects->Access());
				s.paused_actor = entry.actor;
				probe.step_node = false;
			}
			ActorBinding binding{*world.objects, entry.actor, world.registry, attachment, entry.asset,
					s.paused_strings.Access(), s.paused_structs.Access(s.paused_objects->Access()), MakeObjectAccess(*world.objects)};
			binding.strong_objects = s.paused_objects->Access();
			if (const auto native_type = s.active_class_native_types.find(entry.asset);
				native_type != s.active_class_native_types.end())
				binding.required_native_type = native_type->second;
			const auto capture = s.profile;
			Invocation observer;
			observer.profile = capture.get();
			observer.execution = s.execution.get();
			auto& trace = s.lifecycle_trace;
			const auto fault_callers = trace.fault == Fault::None ?
				std::span<SourceLocation>(trace.callers) : std::span<SourceLocation>{};
			const auto frame_hooks = capture ? s.resumable_profile.Begin(*capture, *s.paused_update) : BytecodeFrameHooks{};
			const auto result = s.paused_update->Resume(binding.Host(), SIZE_MAX,
				{&probe, StepProbe::Pause}, {observer.Operations(false), fault_callers, frame_hooks});
			if (capture)
				s.resumable_profile.End(result.state == BytecodeRunState::Complete ? result.result.fault : Fault::None);
			if (result.state == BytecodeRunState::Paused)
				return true;
			s.paused_update.reset();
			s.paused_strings.Reset();
			s.paused_structs.Reset();
			s.paused_objects.reset();
			if (result.result.fault != Fault::None)
				return fail(result.result, result.fault_callers_written);
			action = DebugResume::Wait;
		}
		DiscardPausedUpdate();
		return true;
	}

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

	const DebugFaultTrace& DebugSession::LifecycleFaultTrace() const noexcept { return state->lifecycle_trace; }

	LifecycleBackend DebugSession::Lifecycle() noexcept
	{
		state->lifecycle_trace.fault = Fault::None;
		state->lifecycle_trace.count = 0;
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
				auto& session = *static_cast<DebugSession*>(context);
				auto& trace = session.state->lifecycle_trace;
				return session.RunLifecycle(id, {}, host, trace.fault == Fault::None ? &trace : nullptr);
			},
			[](void* context, Id asset, VariableInitializer initializer) noexcept
			{
				auto& session = *static_cast<DebugSession*>(context);
				const auto& variables = session.state->active_variables;
				const auto found = variables.find(asset);
				if (found == variables.end())
					return true;
				for (const auto& definition : found->second)
				{
					if (!InitializeField(initializer, definition))
						return false;
				}
				return true;
			},
			[](void* context, Id actor_asset, Id binding_type) noexcept
			{
				const auto& session = *static_cast<DebugSession*>(context);
				const auto found = session.state->active_class_bases.find(actor_asset);
				return found != session.state->active_class_bases.end() &&
					std::ranges::any_of(found->second, [binding_type](Id base)
					{
						return ScriptVariableBindingTypeId(base) == binding_type;
					});
			},
			[](void* context, Id asset) noexcept -> std::uint64_t
			{
				const auto& native_types = static_cast<DebugSession*>(context)->state->active_class_native_types;
				const auto found = native_types.find(asset);
				return found == native_types.end() ? 0 : found->second;
			}
		};
	}

	RunResult DebugSession::RunLifecycle(FunctionId id, std::span<const Scalar> parameters, NativeHost native,
		DebugFaultTrace* trace) const
	{
		if (trace)
		{
			trace->count = 0;
			trace->fault = Fault::None;
		}
		std::unique_lock gate(state->invocation_gate);
		const auto snapshot = state->active.load(std::memory_order_acquire);
		if (!snapshot)
		{
			const RunResult result{Fault::InvalidEntry, 0, {id, 0, 0}};
			if (trace)
			{
				trace->fault = result.fault;
				trace->location = result.location;
			}
			return result;
		}
		struct CountInvocation
		{
			std::atomic_size_t& count;
			explicit CountInvocation(std::atomic_size_t& count) : count(count) { ++count; }
			~CountInvocation() { --count; }
		} counted(state->invocation_count);
		const auto capture = state->profile;
		const auto execution = state->execution;
		gate.unlock();
		Invocation invocation{snapshot, native, 0, trace, capture.get(), execution.get()};
		return Invocation::Call(&invocation, id, parameters.data(), parameters.size(), {});
	}
}
