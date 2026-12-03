#pragma once

#include "wiECS.h"
#include "wiAllocator.h"

#include <atomic>
#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace wi::scene
{
	struct Scene;
}

namespace wi::gameplay
{
	using TypeId = uint64_t;
	using MemberId = uint64_t;
	using ModuleId = uint64_t;
	inline constexpr std::size_t MAX_NATIVE_FUNCTION_PARAMETERS = 32;
	inline constexpr std::size_t MAX_QUERY_COMPONENT_FILTERS = 32;
	inline constexpr std::size_t MAX_NATIVE_STRING_BYTES = 4 * 1024 * 1024;

	// IDs are derived from stable, explicitly named identifiers. Registration
	// rejects collisions within each registry instead of silently replacing data.
	constexpr uint64_t StableId(std::string_view name)
	{
		uint64_t value = 14695981039346656037ull;
		for (char character : name)
		{
			value ^= static_cast<uint8_t>(character);
			value *= 1099511628211ull;
		}
		return value;
	}

	struct ObjectHandle
	{
		uint32_t index = ~0u;
		uint32_t generation = 0;
		uint64_t runtime = 0;

		constexpr bool IsValid() const { return index != ~0u && generation != 0 && runtime != 0; }
		constexpr explicit operator bool() const { return IsValid(); }
		constexpr bool operator==(const ObjectHandle&) const = default;
	};

	struct ObjectHandleHash
	{
		std::size_t operator()(const ObjectHandle& handle) const noexcept
		{
			const auto mixed = handle.runtime ^ (static_cast<uint64_t>(handle.index) << 32) ^ handle.generation;
			return static_cast<std::size_t>(mixed ^ (mixed >> 32));
		}
	};

	// Scene entity identity scoped to one ObjectRuntime. ECS entity IDs are
	// monotonic and are not recycled; runtime validation also rejects cross-world
	// handles and identities whose components have been removed.
	struct SceneEntityHandle
	{
		wi::ecs::Entity entity = wi::ecs::INVALID_ENTITY;
		uint64_t runtime = 0;

		constexpr bool IsValid() const noexcept { return entity != wi::ecs::INVALID_ENTITY && runtime != 0; }
		constexpr explicit operator bool() const noexcept { return IsValid(); }
		constexpr bool operator==(const SceneEntityHandle&) const = default;
	};

	class StrongObjectRef;
	class WeakObjectRef;
	class ObjectRuntime;

	namespace detail
	{
		struct ManagedObjectState
		{
		private:
			friend class ::wi::gameplay::StrongObjectRef;
			friend class ::wi::gameplay::WeakObjectRef;
			friend class ::wi::gameplay::ObjectRuntime;
			ObjectHandle handle{};
			std::atomic_bool alive = true;
			std::unordered_map<MemberId, wi::allocator::shared_ptr<ManagedObjectState>> strong_fields;
		};
	}

	// Strong references retain a runtime-managed actor until the owner-thread
	// collector observes that the last strong reference was released. ECS still
	// owns the actor's components and storage.
	class StrongObjectRef
	{
	public:
		StrongObjectRef() = default;
		bool IsValid() const noexcept;
		ObjectHandle Handle() const noexcept;
		void Reset() noexcept { state.reset(); }

	private:
		friend class ObjectRuntime;
		explicit StrongObjectRef(wi::allocator::shared_ptr<detail::ManagedObjectState> state)
			: state(std::move(state)) {}
		wi::allocator::shared_ptr<detail::ManagedObjectState> state;
	};

	// Weak references never keep a managed actor alive. Promotion is validated
	// against the owning ObjectRuntime and is restricted to its owner thread.
	class WeakObjectRef
	{
	public:
		WeakObjectRef() = default;
		bool IsValid() const noexcept;
		void Reset() noexcept { state.reset(); }

	private:
		friend class ObjectRuntime;
		explicit WeakObjectRef(const wi::allocator::shared_ptr<detail::ManagedObjectState>& state)
			: state(state) {}
		mutable wi::allocator::weak_ptr<detail::ManagedObjectState> state;
	};

	// Stored by Scene's existing ComponentLibrary and serialized by the normal
	// scene format. Runtime handles and lifecycle state are deliberately absent.
	struct ActorComponent
	{
		TypeId type_id = 0;
		float move_speed = 1.0f;
		int32_t health = 100;
		bool enabled = true;
		uint32_t score = 0;
		double multiplier = 1.0;
		int64_t lifetime_ticks = 0;
		uint64_t flags = 0;

		void Serialize(wi::Archive& archive, wi::ecs::EntitySerializer& serializer);
	};

	// Persistent references to source assets and graph entries. Runtime
	// handles and compiled code are owned by the active play world.
	struct ActorScriptComponent
	{
		uint64_t asset = 0;
		uint64_t start = 0;
		uint64_t update = 0;
		uint64_t stop = 0;
		enum class VariableType : uint8_t { Bool, I32, F32, U32, F64, I64, U64, String, Enum, Struct, Object, StrongObject };
		static constexpr size_t MaxStringBytes = 4 * 1024 * 1024;
		static constexpr size_t MaxStructFields = 256;
		static constexpr size_t MaxStructDepth = 16;
		static constexpr size_t MaxExpandedStructFields = 4096;
		struct StructField
		{
			uint64_t id = 0;
			VariableType type = VariableType::I32;
			uint64_t value = 0;
			std::string text{};
			uint64_t enum_type = 0;
			uint64_t struct_type = 0;
			std::vector<StructField> fields{};
			bool operator==(const StructField&) const = default;
		};
		struct Variable
		{
			uint64_t id = 0;
			VariableType type = VariableType::I32;
			uint64_t value = 0; // canonical bool or the type's 32-bit or 64-bit payload
			std::string text{}; // owned scene bytes for String fields
			uint64_t enum_type = 0; // nominal type ID for an Enum field, whose value is a case ID
			uint64_t struct_type = 0;
			std::vector<StructField> fields{};
		};
		wi::vector<Variable> variables;

		// Values are keyed by stable source-member ID. Mutations are scene-thread-only.
		bool InitializeVariable(uint64_t id, VariableType type, uint64_t value);
		bool ReadVariable(uint64_t id, VariableType type, uint64_t& value) const;
		bool WriteVariable(uint64_t id, VariableType type, uint64_t value);
		bool InitializeString(uint64_t id, std::string value);
		bool ReadString(uint64_t id, std::string_view& value) const;
		bool WriteString(uint64_t id, std::string value);
		// Raw scene IDs are checked for membership by the active script schema.
		bool InitializeEnum(uint64_t id, uint64_t enum_type, uint64_t case_id);
		bool ReadEnum(uint64_t id, uint64_t enum_type, uint64_t& case_id) const;
		bool WriteEnum(uint64_t id, uint64_t enum_type, uint64_t case_id);
		// Stores a nullable ECS entity identity. Archive reads/writes remap it
		// through EntitySerializer; resolution into ObjectHandle remains runtime-scoped.
		bool InitializeObject(uint64_t id, wi::ecs::Entity entity);
		bool ReadObject(uint64_t id, wi::ecs::Entity& entity) const;
		bool WriteObject(uint64_t id, wi::ecs::Entity entity);
		bool InitializeStrongObject(uint64_t id, wi::ecs::Entity entity = wi::ecs::INVALID_ENTITY);
		bool ReadStrongObject(uint64_t id, wi::ecs::Entity& entity) const;
		bool WriteStrongObject(uint64_t id, wi::ecs::Entity entity);
		bool InitializeStruct(uint64_t id, uint64_t struct_type, std::vector<StructField> fields);
		// The view borrows scene storage until mutation of the component.
		bool ReadStruct(uint64_t id, uint64_t struct_type, std::span<const StructField>& fields) const;
		bool WriteStruct(uint64_t id, uint64_t struct_type, std::vector<StructField> fields);

		void Serialize(wi::Archive& archive, wi::ecs::EntitySerializer& serializer);
	};

	enum class PropertyType
	{
		Bool,
		I32,
		F32,
		U32,
		F64,
		I64,
		U64,
		// Function signatures may use nullable runtime-scoped object tokens.
		// Reflected PropertyDescriptor values remain Boolean/numeric only.
		Object,
		// Function signatures may use host-owned opaque string tokens. String
		// access is supplied only for the duration of a synchronous native call.
		String,
		Float = F32, // compatibility name for the original reflected float property
	};

	struct PropertyDescriptor
	{
		MemberId id = 0;
		std::string name;
		PropertyType type = PropertyType::F32;
		// Payloads use canonical scalar bits: Bool is 0/1, narrow values use
		// their low 32 bits, and wide values retain all 64 bits.
		bool (*read)(void* component, uint64_t& value) noexcept = nullptr;
		bool (*write)(void* component, uint64_t value) noexcept = nullptr;
	};

	class TypeRegistry;
	struct NativeStringAccess
	{
		void* context = nullptr;
		bool (*validate)(void*, uint64_t) noexcept = nullptr;
		bool (*read)(void*, uint64_t, const char*&, std::size_t&) noexcept = nullptr;
		bool (*intern)(void*, const char*, std::size_t, uint64_t&) noexcept = nullptr;

		bool Valid(uint64_t value) const noexcept
		{
			return value == 0 || (validate != nullptr && validate(context, value));
		}

		bool Read(uint64_t value, std::string_view& text) const noexcept
		{
			if (value == 0)
			{
				text = {};
				return true;
			}
			const char* bytes = nullptr;
			std::size_t length = 0;
			if (read == nullptr || !read(context, value, bytes, length) || bytes == nullptr || length == 0 ||
				length > MAX_NATIVE_STRING_BYTES)
				return false;
			text = {bytes, length};
			return true;
		}

		bool Intern(std::string_view text, uint64_t& value) const noexcept
		{
			if (text.empty())
			{
				value = 0;
				return true;
			}
			return text.size() <= MAX_NATIVE_STRING_BYTES && intern != nullptr &&
				intern(context, text.data(), text.size(), value);
		}
	};

	struct NativeCallContext
	{
		ObjectRuntime& objects;
		const TypeRegistry& registry;
		wi::scene::Scene& scene;
		wi::ecs::Entity entity = wi::ecs::INVALID_ENTITY;
		ObjectHandle self{};
		TypeId actor_type = 0;
		TypeId function_owner = 0;
		NativeStringAccess strings{};
	};

	struct FunctionDescriptor
	{
		MemberId id = 0;
		std::string name;
		bool (*invoke)(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept = nullptr;
		// Component-oriented bindings can share a base implementation safely
		// after TypeRegistry adjusts the pointer through the declared base chain.
		bool (*invoke_component)(void* component) noexcept = nullptr;
		// Typed native calls support bounded Boolean/numeric/string/object arguments
		// and results. String tokens are opaque to the engine and callbacks access
		// their bytes through NativeCallContext::strings. Callbacks remain synchronous
		// and scene-thread-bound.
		std::vector<PropertyType> parameters;
		bool has_result = false;
		PropertyType result_type = PropertyType::I32;
		bool (*invoke_with_args)(wi::scene::Scene& scene, wi::ecs::Entity entity,
			std::span<const uint64_t> arguments, uint64_t& result) noexcept = nullptr;
		bool (*invoke_component_with_args)(void* component,
			std::span<const uint64_t> arguments, uint64_t& result) noexcept = nullptr;
		// Context callbacks may use generation-checked object queries and other
		// runtime services. They still execute synchronously on the scene owner thread.
		bool (*invoke_with_context)(NativeCallContext& context,
			std::span<const uint64_t> arguments, uint64_t& result) noexcept = nullptr;
	};

	struct LifecycleCallbacks
	{
		void (*start)(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept = nullptr;
		void (*update)(wi::scene::Scene& scene, wi::ecs::Entity entity, float dt) noexcept = nullptr;
		void (*stop)(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept = nullptr;
	};

	struct ModuleDescriptor
	{
		ModuleId id = 0;
		std::string name;
		// A module callback registers all of its types, properties, functions, and
		// lifecycle hooks into a temporary registry snapshot. A false result rolls
		// back every change made by that callback.
		bool (*register_types)(TypeRegistry& registry) noexcept = nullptr;
	};

	struct TypeDescriptor
	{
		TypeId id = 0;
		std::string name;
		void* (*get_component)(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept = nullptr;
		LifecycleCallbacks lifecycle;
		std::vector<PropertyDescriptor> properties;
		std::vector<FunctionDescriptor> functions;
		TypeId base_type = 0;
		// Converts this type's component pointer to its immediate native base.
		void* (*cast_base)(void* component) noexcept = nullptr;
	};

	// Register types explicitly during startup, then Freeze() before runtime use.
	// The registry is immutable after freezing and safe for concurrent reads.
	class TypeRegistry
	{
	public:
		bool RegisterModule(ModuleDescriptor descriptor);
		bool HasModule(ModuleId module) const;
		bool HasModule(ModuleId module, std::string_view name) const;
		bool RegisterType(TypeDescriptor descriptor);
		bool RegisterProperty(TypeId type, PropertyDescriptor descriptor);
		bool RegisterFunction(TypeId type, FunctionDescriptor descriptor);
		bool Freeze();
		bool IsFrozen() const { return frozen; }
		const TypeDescriptor* FindType(TypeId type) const;
		bool IsA(TypeId actual_type, TypeId expected_base) const noexcept;
		const PropertyDescriptor* FindProperty(TypeId type, MemberId property) const;
		const TypeDescriptor* FindPropertyOwner(TypeId type, MemberId property) const;
		const FunctionDescriptor* FindFunction(TypeId type, MemberId function) const;
		const TypeDescriptor* FindFunctionOwner(TypeId type, MemberId function) const;
		// Returns the component adjusted to a registered ancestor type. The view
		// is borrowed from the Scene and must not outlive its component storage.
		void* GetComponentAs(wi::scene::Scene& scene, wi::ecs::Entity entity,
			TypeId actual_type, TypeId expected_type) const noexcept;

	private:
		bool frozen = false;
		bool registering_module = false;
		std::unordered_map<ModuleId, std::string> modules;
		std::unordered_map<TypeId, TypeDescriptor> types;
	};

	// A runtime-scoped adapter over wi::scene::Scene. Scene owns entities and
	// components; this class owns only its handle slots and lifecycle state.
	// It must be used on the thread that creates it and must not outlive Scene.
	// Calls from another thread fail closed; scene mutation stays on the owner thread.
	class ObjectRuntime
	{
	public:
		ObjectRuntime(wi::scene::Scene& scene, const TypeRegistry& registry);
		~ObjectRuntime();

		ObjectRuntime(const ObjectRuntime&) = delete;
		ObjectRuntime& operator=(const ObjectRuntime&) = delete;

		ObjectHandle CreateActor(TypeId type, const std::string& name);
		// Creates an actor owned by strong managed references. At a quiescent
		// owner-thread safe point, CollectManagedActors() removes unreachable actors,
		// including cycles formed by managed strong fields.
		StrongObjectRef CreateManagedActor(TypeId type, const std::string& name);
		// Reattaches a scene-serialized managed actor identity to this runtime.
		// The actor must carry a registered gameplay component.
		StrongObjectRef TrackManagedActor(wi::ecs::Entity entity);
		// Preserve an actor whose strong identity is serialized in the scene when
		// this runtime shuts down. The caller must retain the supplied reference.
		bool PreserveManagedActorInScene(const StrongObjectRef& reference);
		StrongObjectRef Retain(ObjectHandle handle) const;
		WeakObjectRef Weaken(const StrongObjectRef& reference) const;
		StrongObjectRef Lock(const WeakObjectRef& reference) const;
		// Managed strong fields retain their target. An empty value clears the field.
		// Both actors must belong to this runtime; field mutation is owner-thread-only.
		bool SetManagedReference(ObjectHandle owner, MemberId field, const StrongObjectRef& target);
		StrongObjectRef GetManagedReference(ObjectHandle owner, MemberId field) const;
		// Call only after worker jobs and external reference acquisition/release are
		// quiescent. This is the ownership safe point for mark-and-sweep collection.
		std::size_t CollectManagedActors();
		// Register an actor already present in the scene, such as after loading
		// its components from an archive. Tracking does not transfer ownership.
		ObjectHandle TrackActor(wi::ecs::Entity entity);
		SceneEntityHandle TrackEntity(wi::ecs::Entity entity) const;
		wi::ecs::Entity ResolveEntity(SceneEntityHandle handle) const;
		// Queries the union of entities in registered scene component managers.
		// Entities with no components are not included. Names are ComponentLibrary
		// serialization keys; filters are bounded and use all-of/none-of semantics.
		bool QueryEntities(std::span<const std::string_view> all_of,
			std::span<const std::string_view> none_of, std::span<SceneEntityHandle> output,
			std::size_t& total_count, std::size_t& written_count);
		// Queries registered gameplay actor components by native type, including
		// derived types. The operation runs on the owner thread and may track
		// returned actors (and invoke their start callback if already started).
		// total_count describes the scene snapshot; written_count reports handles
		// placed in output. Lifecycle callbacks may make a returned handle stale, so
		// resolve each handle again before use.
		bool QueryActors(TypeId expected_type, std::span<ObjectHandle> output,
			std::size_t& total_count, std::size_t& written_count);
		// Component names are the serialization keys registered in this scene's
		// ComponentLibrary. Every all_of component must be present and every none_of
		// component absent. Each filter list is bounded and unknown/duplicate names
		// reject the query. Results remain gameplay actors, not arbitrary entities.
		bool QueryActors(TypeId expected_type, std::span<const std::string_view> all_of,
			std::span<const std::string_view> none_of, std::span<ObjectHandle> output,
			std::size_t& total_count, std::size_t& written_count);
		// VM object payloads are opaque tokens scoped to this runtime. They are
		// validated against the full generation-checked handle before resolving.
		uint64_t ObjectValue(ObjectHandle handle);
		uint64_t ObjectValueForEntity(wi::ecs::Entity entity);
		ObjectHandle ResolveObjectValue(uint64_t value) const;
		wi::ecs::Entity ResolveObjectEntity(uint64_t value) const;
		bool IsObjectValueValid(uint64_t value) const;
		bool DestroyActor(ObjectHandle handle);
		wi::ecs::Entity Resolve(ObjectHandle handle) const;
		// Validates the actor's runtime native type against a registered base type.
		bool IsInstanceOf(ObjectHandle handle, TypeId expected_type) const;
		bool ReadFloat(ObjectHandle handle, MemberId property, float& value) const;
		bool ReadFloat(ObjectHandle handle, TypeId expected_type, MemberId property, float& value) const;
		bool WriteFloat(ObjectHandle handle, MemberId property, float value);
		bool WriteFloat(ObjectHandle handle, TypeId expected_type, MemberId property, float value);
		bool ReadProperty(ObjectHandle handle, MemberId property, PropertyType expected_property_type,
			uint64_t& value) const;
		bool ReadProperty(ObjectHandle handle, TypeId expected_type, MemberId property,
			PropertyType expected_property_type, uint64_t& value) const;
		bool WriteProperty(ObjectHandle handle, MemberId property, PropertyType expected_property_type,
			uint64_t value);
		bool WriteProperty(ObjectHandle handle, TypeId expected_type, MemberId property,
			PropertyType expected_property_type, uint64_t value);
		bool Invoke(ObjectHandle handle, MemberId function);
		// A binding resolves against its registered receiver type before dispatch.
		bool Invoke(ObjectHandle handle, TypeId expected_type, MemberId function);
		bool Invoke(ObjectHandle handle, TypeId expected_type, MemberId function,
			std::span<const uint64_t> arguments);
		bool Invoke(ObjectHandle handle, TypeId expected_type, MemberId function,
			std::span<const uint64_t> arguments, uint64_t& result, NativeStringAccess strings = {});
		bool IsOwnerThread() const noexcept { return std::this_thread::get_id() == owner_thread; }

		void Start();
		void Update(float dt);
		void Stop();

	private:
		struct Slot
		{
			wi::ecs::Entity entity = wi::ecs::INVALID_ENTITY;
			TypeId type = 0;
			uint32_t generation = 1;
			bool active = false;
			bool started = false;
			bool managed = false;
			bool destroy_on_runtime_shutdown = false;
			mutable wi::allocator::weak_ptr<detail::ManagedObjectState> managed_state;
		};

		wi::scene::Scene* scene = nullptr;
		const TypeRegistry* registry = nullptr;
		std::thread::id owner_thread;
		uint64_t runtime_id = 0;
		std::vector<Slot> slots;
		std::vector<uint32_t> free_slots;
		std::unordered_map<wi::ecs::Entity, uint32_t> tracked_entities;
		std::unordered_map<ObjectHandle, uint64_t, ObjectHandleHash> object_values;
		std::unordered_map<uint64_t, ObjectHandle> object_handles;
		bool started = false;
		bool querying_actors = false;
		bool querying_entities = false;

		bool Matches(ObjectHandle handle) const;
		bool ContainsEntity(wi::ecs::Entity entity) const;
		void Invalidate(uint32_t index);
		ObjectHandle TrackActorInternal(wi::ecs::Entity entity, bool invoke_start);
	};

	inline constexpr TypeId ACTOR_COMPONENT_TYPE = StableId("bitforge.gameplay.ActorComponent");
	inline constexpr ModuleId ACTOR_COMPONENT_MODULE = StableId("bitforge.gameplay.ActorComponentModule");
	inline constexpr MemberId ACTOR_MOVE_SPEED_PROPERTY = StableId("bitforge.gameplay.ActorComponent.move_speed");
	inline constexpr MemberId ACTOR_HEALTH_PROPERTY = StableId("bitforge.gameplay.ActorComponent.health");
	inline constexpr MemberId ACTOR_ENABLED_PROPERTY = StableId("bitforge.gameplay.ActorComponent.enabled");
	inline constexpr MemberId ACTOR_SCORE_PROPERTY = StableId("bitforge.gameplay.ActorComponent.score");
	inline constexpr MemberId ACTOR_MULTIPLIER_PROPERTY = StableId("bitforge.gameplay.ActorComponent.multiplier");
	inline constexpr MemberId ACTOR_LIFETIME_TICKS_PROPERTY = StableId("bitforge.gameplay.ActorComponent.lifetime_ticks");
	inline constexpr MemberId ACTOR_FLAGS_PROPERTY = StableId("bitforge.gameplay.ActorComponent.flags");
	inline constexpr MemberId ACTOR_BOOST_SPEED_FUNCTION = StableId("bitforge.gameplay.ActorComponent.BoostSpeed");

	// Explicitly registers the example native actor type, typed scalar properties,
	// and native function. Call before freezing the registry.
	bool RegisterExampleActorType(TypeRegistry& registry);
}
