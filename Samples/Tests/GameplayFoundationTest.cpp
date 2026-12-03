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
		!Check(runtime.Resolve(actor) == wi::ecs::INVALID_ENTITY, "stale generation resolved after slot reuse"))
		return 1;

	const ObjectHandle externally_removed = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Externally Removed");
	const wi::ecs::Entity external_entity = runtime.Resolve(externally_removed);
	scene.Entity_Remove(external_entity);
	if (!Check(runtime.Resolve(externally_removed) == wi::ecs::INVALID_ENTITY, "external scene removal left a resolvable handle") ||
		!Check(!runtime.DestroyActor(externally_removed), "destroy accepted an entity already removed by Scene"))
		return 1;

	wi::Archive archive;
	wi::ecs::EntitySerializer write_serializer;
	archive.SetReadModeAndResetPos(false);
	scene.componentLibrary.Serialize(archive, write_serializer);
	archive.SetReadModeAndResetPos(true);
	wi::scene::Scene loaded_scene;
	wi::ecs::EntitySerializer read_serializer;
	loaded_scene.componentLibrary.Serialize(archive, read_serializer);
	if (!Check(loaded_scene.gameplay_actors.GetCount() == 1, "gameplay component was not serialized") ||
		!Check(loaded_scene.gameplay_actors[0].type_id == ACTOR_COMPONENT_TYPE, "serialized type ID changed") ||
		!Check(loaded_scene.gameplay_actors[0].move_speed == 1.0f, "serialized component property changed"))
		return 1;

	runtime.Stop();
	std::cout << "Gameplay foundation test passed\n";
	return 0;
}
