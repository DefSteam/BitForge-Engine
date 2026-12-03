#include "wiGameplay.h"
#include "wiScene.h"

#include <iostream>
#include <limits>
#include <thread>

namespace
{
	int start_count = 0;
	int update_count = 0;
	int stop_count = 0;
	float last_delta_time = 0;

	bool Check(bool condition, const char* message)
	{
		if (!condition)
			std::cerr << "Gameplay foundation test failed: " << message << '\n';
		return condition;
	}

	void* GetActorComponent(wi::scene::Scene& scene, wi::ecs::Entity entity)
	{
		return scene.gameplay_actors.GetComponent(entity);
	}

	void OnStart(wi::scene::Scene&, wi::ecs::Entity)
	{
		++start_count;
	}

	void OnUpdate(wi::scene::Scene&, wi::ecs::Entity, float dt)
	{
		++update_count;
		last_delta_time = dt;
	}

	void OnStop(wi::scene::Scene&, wi::ecs::Entity)
	{
		++stop_count;
	}
}

int main()
{
	using namespace wi::gameplay;

	TypeRegistry registry;
	if (!Check(RegisterExampleActorType(registry), "example actor registration failed"))
		return 1;

	TypeDescriptor lifecycle_type;
	lifecycle_type.id = StableId("bitforge.tests.LifecycleActor");
	lifecycle_type.name = "bitforge.tests.LifecycleActor";
	lifecycle_type.get_component = GetActorComponent;
	lifecycle_type.lifecycle = { OnStart, OnUpdate, OnStop };
	TypeDescriptor prepopulated_type = lifecycle_type;
	prepopulated_type.name = "bitforge.tests.PrepopulatedType";
	prepopulated_type.id = StableId(prepopulated_type.name);
	prepopulated_type.properties.emplace_back();
	TypeDescriptor duplicate_name = lifecycle_type;
	duplicate_name.id = StableId("bitforge.tests.DuplicateName");
	if (!Check(registry.RegisterType(lifecycle_type), "lifecycle type registration failed") ||
		!Check(!registry.RegisterType(lifecycle_type), "duplicate type registration succeeded") ||
		!Check(!registry.RegisterType(duplicate_name), "duplicate type name registration succeeded") ||
		!Check(!registry.RegisterType(prepopulated_type), "prepopulated type bypassed member validation") ||
		!Check(registry.Freeze(), "registry freeze failed") ||
		!Check(!registry.RegisterType(lifecycle_type), "registration succeeded after freeze"))
		return 1;

	wi::scene::Scene scene;
	ObjectRuntime runtime(scene, registry);
	const ObjectHandle actor = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Test Actor");
	if (!Check(actor.IsValid(), "actor creation failed") ||
		!Check(runtime.Resolve(actor) != wi::ecs::INVALID_ENTITY, "new handle did not resolve"))
		return 1;

	bool off_thread_rejected = false;
	std::thread worker([&] {
		float worker_value = 0;
		off_thread_rejected = !runtime.IsOwnerThread() &&
			runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Worker Actor") == ObjectHandle{} &&
			runtime.Resolve(actor) == wi::ecs::INVALID_ENTITY &&
			!runtime.ReadFloat(actor, ACTOR_MOVE_SPEED_PROPERTY, worker_value) &&
			!runtime.WriteFloat(actor, ACTOR_MOVE_SPEED_PROPERTY, 8.0f) &&
			!runtime.Invoke(actor, ACTOR_BOOST_SPEED_FUNCTION) &&
			!runtime.DestroyActor(actor);
		runtime.Start();
		runtime.Update(1.0f);
		runtime.Stop();
	});
	worker.join();
	if (!Check(off_thread_rejected, "scene runtime accepted off-thread object operations") ||
		!Check(scene.gameplay_actors.GetCount() == 1, "off-thread actor creation mutated the scene"))
		return 1;

	float speed = 0;
	if (!Check(runtime.ReadFloat(actor, ACTOR_MOVE_SPEED_PROPERTY, speed) && speed == 1.0f, "default property read failed") ||
		!Check(runtime.WriteFloat(actor, ACTOR_MOVE_SPEED_PROPERTY, 2.5f), "property write failed") ||
		!Check(runtime.ReadFloat(actor, ACTOR_MOVE_SPEED_PROPERTY, speed) && speed == 2.5f, "written property read failed") ||
		!Check(runtime.Invoke(actor, ACTOR_BOOST_SPEED_FUNCTION), "registered native function failed") ||
		!Check(runtime.ReadFloat(actor, ACTOR_MOVE_SPEED_PROPERTY, speed) && speed == 3.5f, "native function did not update property") ||
		!Check(!runtime.WriteFloat(actor, ACTOR_MOVE_SPEED_PROPERTY, std::numeric_limits<float>::infinity()), "non-finite property value was accepted") ||
		!Check(!runtime.Invoke(actor, StableId("bitforge.tests.MissingFunction")), "unknown function was invoked"))
		return 1;

	wi::scene::Scene other_scene;
	ObjectRuntime other_runtime(other_scene, registry);
	if (!Check(other_runtime.Resolve(actor) == wi::ecs::INVALID_ENTITY, "handle resolved in another runtime"))
		return 1;
	const uint64_t actor_value = runtime.ObjectValue(actor);
	const auto other_actor = other_runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Other runtime actor");
	const uint64_t other_actor_value = other_runtime.ObjectValue(other_actor);
	if (!Check(actor_value != 0 && runtime.ResolveObjectValue(actor_value) == actor &&
		runtime.ResolveObjectEntity(actor_value) == runtime.Resolve(actor), "opaque object value did not resolve in its owner runtime") ||
		!Check(other_actor_value != 0 && other_actor_value != actor_value &&
			!other_runtime.IsObjectValueValid(actor_value) && !runtime.IsObjectValueValid(other_actor_value),
			"opaque object value escaped its owning runtime"))
		return 1;

	runtime.Start();
	const TypeId lifecycle_id = StableId("bitforge.tests.LifecycleActor");
	const ObjectHandle lifecycle_actor = runtime.CreateActor(lifecycle_id, "Lifecycle Actor");
	runtime.Update(0.125f);
	if (!Check(start_count == 1, "start lifecycle callback count was wrong") ||
		!Check(update_count == 1 && last_delta_time == 0.125f, "update lifecycle callback was not called") ||
		!Check(runtime.DestroyActor(lifecycle_actor), "lifecycle actor destruction failed") ||
		!Check(stop_count == 1, "stop lifecycle callback was not called"))
		return 1;

	const uint32_t old_index = actor.index;
	const uint32_t old_generation = actor.generation;
	if (!Check(runtime.DestroyActor(actor), "actor destruction failed") ||
		!Check(runtime.Resolve(actor) == wi::ecs::INVALID_ENTITY, "destroyed handle still resolved"))
		return 1;
	const ObjectHandle reused = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Reused Slot");
	if (!Check(reused.IsValid() && reused.index == old_index && reused.generation != old_generation, "reused slot did not advance its generation") ||
		!Check(runtime.Resolve(actor) == wi::ecs::INVALID_ENTITY && !runtime.IsObjectValueValid(actor_value),
			"stale generation or object value resolved after slot reuse"))
		return 1;

	const ObjectHandle externally_removed = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Externally Removed");
	const uint64_t externally_removed_value = runtime.ObjectValue(externally_removed);
	const wi::ecs::Entity external_entity = runtime.Resolve(externally_removed);
	scene.Entity_Remove(external_entity);
	if (!Check(runtime.Resolve(externally_removed) == wi::ecs::INVALID_ENTITY, "external scene removal left a resolvable handle") ||
		!Check(!runtime.DestroyActor(externally_removed), "destroy accepted an entity already removed by Scene") ||
		!Check(externally_removed_value != 0 && !runtime.IsObjectValueValid(externally_removed_value),
			"external scene removal left an opaque object value valid"))
		return 1;

	StrongObjectRef managed = runtime.CreateManagedActor(ACTOR_COMPONENT_TYPE, "Managed Actor");
	const ObjectHandle managed_handle = managed.Handle();
	WeakObjectRef weak = runtime.Weaken(managed);
	StrongObjectRef retained = runtime.Lock(weak);
	StrongObjectRef retained_by_handle = runtime.Retain(managed_handle);
	if (!Check(managed.IsValid() && weak.IsValid() && retained.IsValid() && retained_by_handle.IsValid(),
		"managed actor strong and weak references could not be acquired") ||
		!Check(!runtime.Retain(actor).IsValid(), "a tracked scene actor was incorrectly treated as runtime-owned") ||
		!Check(runtime.Resolve(managed_handle) != wi::ecs::INVALID_ENTITY, "managed actor did not resolve"))
		return 1;

	bool off_thread_promotion_rejected = false;
	std::thread weak_worker([&] { off_thread_promotion_rejected = !runtime.Lock(weak).IsValid(); });
	weak_worker.join();
	if (!Check(off_thread_promotion_rejected, "weak reference promotion was allowed off the scene thread"))
		return 1;

	std::thread release_worker([reference = std::move(retained)]() mutable { reference.Reset(); });
	release_worker.join();
	managed.Reset();
	if (!Check(runtime.CollectManagedActors() == 0 && runtime.Resolve(managed_handle) != wi::ecs::INVALID_ENTITY,
		"an outstanding strong reference did not retain its managed actor"))
		return 1;
	retained_by_handle.Reset();
	if (!Check(runtime.CollectManagedActors() == 1 && runtime.Resolve(managed_handle) == wi::ecs::INVALID_ENTITY,
		"owner-thread collection did not destroy an unreferenced managed actor") ||
		!Check(!weak.IsValid() && !runtime.Lock(weak).IsValid(), "collected weak reference remained promotable"))
		return 1;

	StrongObjectRef cycle_root = runtime.CreateManagedActor(ACTOR_COMPONENT_TYPE, "Strong Cycle Root");
	StrongObjectRef cycle_leaf = runtime.CreateManagedActor(ACTOR_COMPONENT_TYPE, "Strong Cycle Leaf");
	const ObjectHandle cycle_root_handle = cycle_root.Handle();
	const ObjectHandle cycle_leaf_handle = cycle_leaf.Handle();
	WeakObjectRef cycle_root_weak = runtime.Weaken(cycle_root);
	WeakObjectRef cycle_leaf_weak = runtime.Weaken(cycle_leaf);
	wi::scene::Scene foreign_scene;
	ObjectRuntime foreign_runtime(foreign_scene, registry);
	StrongObjectRef foreign_target = foreign_runtime.CreateManagedActor(ACTOR_COMPONENT_TYPE, "Foreign Managed Actor");
	if (!Check(runtime.SetManagedReference(cycle_root_handle, 101, cycle_leaf) &&
		runtime.SetManagedReference(cycle_leaf_handle, 102, cycle_root) &&
		runtime.GetManagedReference(cycle_root_handle, 101).Handle() == cycle_leaf_handle,
		"managed strong fields did not retain and return a same-runtime target") ||
		!Check(!runtime.SetManagedReference(cycle_root_handle, 103, foreign_target) &&
			!runtime.GetManagedReference(cycle_root_handle, 103).IsValid(),
			"managed strong field accepted a target from another runtime"))
		return 1;
	cycle_leaf.Reset();
	if (!Check(runtime.CollectManagedActors() == 0 &&
		runtime.Resolve(cycle_leaf_handle) != wi::ecs::INVALID_ENTITY,
		"an externally rooted actor did not retain its strong-reference cycle"))
		return 1;
	cycle_root.Reset();
	if (!Check(runtime.CollectManagedActors() == 2 &&
		runtime.Resolve(cycle_root_handle) == wi::ecs::INVALID_ENTITY &&
		runtime.Resolve(cycle_leaf_handle) == wi::ecs::INVALID_ENTITY &&
		!cycle_root_weak.IsValid() && !cycle_leaf_weak.IsValid(),
		"owner-thread cycle collection did not reclaim an unreachable actor cycle"))
		return 1;
	StrongObjectRef clear_owner = runtime.CreateManagedActor(ACTOR_COMPONENT_TYPE, "Managed Field Owner");
	StrongObjectRef clear_target = runtime.CreateManagedActor(ACTOR_COMPONENT_TYPE, "Managed Field Target");
	const ObjectHandle clear_owner_handle = clear_owner.Handle();
	const ObjectHandle clear_target_handle = clear_target.Handle();
	if (!Check(runtime.SetManagedReference(clear_owner_handle, 104, clear_target) &&
		runtime.SetManagedReference(clear_owner_handle, 104, StrongObjectRef{}) &&
		!runtime.GetManagedReference(clear_owner_handle, 104).IsValid(),
		"an empty strong field value did not clear the prior target"))
		return 1;
	clear_target.Reset();
	if (!Check(runtime.CollectManagedActors() == 1 &&
		runtime.Resolve(clear_target_handle) == wi::ecs::INVALID_ENTITY &&
		runtime.Resolve(clear_owner_handle) != wi::ecs::INVALID_ENTITY,
		"clearing a strong field did not release the target independently"))
		return 1;
	clear_owner.Reset();
	if (!Check(runtime.CollectManagedActors() == 1, "unreferenced managed field owner was not collected"))
		return 1;

	StrongObjectRef externally_removed_managed = runtime.CreateManagedActor(ACTOR_COMPONENT_TYPE, "Externally Removed Managed Actor");
	WeakObjectRef externally_removed_weak = runtime.Weaken(externally_removed_managed);
	const wi::ecs::Entity externally_removed_managed_entity = runtime.Resolve(externally_removed_managed.Handle());
	scene.Entity_Remove(externally_removed_managed_entity);
	runtime.CollectManagedActors();
	if (!Check(!externally_removed_managed.IsValid() && !externally_removed_weak.IsValid(),
		"external scene removal did not invalidate managed actor references"))
		return 1;
	const wi::ecs::Entity serialized_source = runtime.Resolve(reused);
	const wi::ecs::Entity serialized_target = scene.Entity_CreateTransform("Serialized Reference Target");
	scene.gameplay_actors.Create(serialized_target).type_id = ACTOR_COMPONENT_TYPE;
	auto& serialized_script = scene.actor_scripts.Create(serialized_source);
	serialized_script.asset = StableId("bitforge.tests.ReferenceSerialization");
	const std::vector<ActorScriptComponent::StructField> object_fields{
		{1, ActorScriptComponent::VariableType::Object, serialized_target}};
	if (!Check(serialized_script.InitializeObject(900, serialized_target) &&
		serialized_script.InitializeObject(901, wi::ecs::INVALID_ENTITY) &&
		serialized_script.WriteObject(900, serialized_target) &&
		serialized_script.InitializeStruct(902, StableId("bitforge.tests.ReferenceHolder"), object_fields),
		"initialize nullable actor object fields"))
		return 1;

	wi::Archive archive;
	wi::ecs::EntitySerializer write_serializer;
	archive.SetReadModeAndResetPos(false);
	scene.componentLibrary.Serialize(archive, write_serializer);
	archive.SetReadModeAndResetPos(true);
	wi::scene::Scene loaded_scene;
	wi::ecs::EntitySerializer read_serializer;
	loaded_scene.componentLibrary.Serialize(archive, read_serializer);
	const auto loaded_reference_source = loaded_scene.actor_scripts.GetEntity(0);
	wi::ecs::Entity loaded_target = wi::ecs::INVALID_ENTITY;
	wi::ecs::Entity loaded_null = 99;
	std::span<const ActorScriptComponent::StructField> loaded_fields;
	if (!Check(loaded_scene.gameplay_actors.GetCount() == 2, "gameplay components were not serialized") ||
		!Check(loaded_scene.gameplay_actors[0].type_id == ACTOR_COMPONENT_TYPE, "serialized type ID changed") ||
		!Check(loaded_scene.gameplay_actors[0].move_speed == 1.0f, "serialized component property changed") ||
		!Check(loaded_scene.actor_scripts.GetCount() == 1 &&
			loaded_reference_source != serialized_source &&
			loaded_scene.gameplay_actors.GetComponent(loaded_reference_source) != nullptr &&
			loaded_scene.actor_scripts[0].ReadObject(900, loaded_target) && loaded_target != serialized_target &&
			loaded_scene.gameplay_actors.GetComponent(loaded_target) != nullptr,
			"serialized object reference was remapped to the loaded target entity") ||
		!Check(loaded_scene.actor_scripts[0].ReadObject(901, loaded_null) && loaded_null == wi::ecs::INVALID_ENTITY,
			"serialized null object reference remained null") ||
		!Check(loaded_scene.actor_scripts[0].ReadStruct(902, StableId("bitforge.tests.ReferenceHolder"), loaded_fields) &&
			loaded_fields.size() == 1 && loaded_fields.front().type == ActorScriptComponent::VariableType::Object &&
			loaded_fields.front().value == loaded_target,
			"nested struct object reference was remapped with its parent actor"))
		return 1;
	wi::Archive legacy_archive;
	legacy_archive.SetReadModeAndResetPos(false);
	wi::ecs::EntitySerializer legacy_writer;
	legacy_writer.version = 6;
	serialized_script.Serialize(legacy_archive, legacy_writer);
	legacy_archive.SetReadModeAndResetPos(true);
	wi::ecs::EntitySerializer legacy_reader;
	legacy_reader.version = 6;
	ActorScriptComponent legacy_script;
	legacy_script.Serialize(legacy_archive, legacy_reader);
	if (!Check(!legacy_script.ReadObject(900, loaded_target) && !legacy_script.ReadObject(901, loaded_null) &&
		!legacy_script.ReadStruct(902, StableId("bitforge.tests.ReferenceHolder"), loaded_fields),
		"version-six serialization omitted unsupported object reference fields"))
		return 1;

	runtime.Stop();
	StrongObjectRef surviving_world_reference;
	WeakObjectRef invalidated_world_reference;
	{
		ObjectRuntime temporary_runtime(scene, registry);
		surviving_world_reference = temporary_runtime.CreateManagedActor(ACTOR_COMPONENT_TYPE, "World-Owned Actor");
		invalidated_world_reference = temporary_runtime.Weaken(surviving_world_reference);
		if (!Check(surviving_world_reference.IsValid() && invalidated_world_reference.IsValid(),
			"world teardown test could not create managed references"))
			return 1;
	}
	if (!Check(!surviving_world_reference.IsValid() && !invalidated_world_reference.IsValid(),
		"world teardown did not invalidate managed references") ||
		!Check(scene.gameplay_actors.GetCount() == 2, "world teardown retained its managed ECS actor"))
		return 1;

	std::cout << "Gameplay foundation test passed\n";
	return 0;
}
