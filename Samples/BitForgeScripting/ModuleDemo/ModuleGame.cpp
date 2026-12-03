#include "BitForgeGraphs.h"
#include "EngineBinding.h"
#include "NativeModule.h"
#include "wiGameplay.h"
#include "wiScene.h"

int main()
{
	using namespace bitforge::scripting;
	using namespace wi::gameplay;

	TypeRegistry registry;
	if (!RegisterExampleActorType(registry) || !RegisterAllProjectNativeModules(registry) || !registry.Freeze())
		return 1;
	constexpr TypeId native_actor_type = StableId("bitforge.samples.NativeActor");
	if (!registry.HasModule(StableId("SampleGameplay"), "SampleGameplay") ||
		registry.FindType(native_actor_type) == nullptr)
		return 2;

	wi::scene::Scene scene;
	ObjectRuntime runtime(scene, registry);
	const auto actor = runtime.CreateActor(native_actor_type, "Module-backed actor");
	if (!actor)
		return 3;
	ActorBinding binding{runtime, actor, registry};
	const auto result = generated::graph_6187382519971469249_6187382519971469250(binding.Host());
	const auto entity = runtime.Resolve(actor);
	const auto* component = scene.gameplay_actors.GetComponent(entity);
	const bool valid = result.fault == Fault::None && component != nullptr && component->score == 7;
	if (!runtime.DestroyActor(actor))
		return 4;
	return valid ? 0 : 5;
}
