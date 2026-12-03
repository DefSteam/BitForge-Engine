#include "BitForgeGraphs.h"
#include "EngineBinding.h"
#include "NativeModule.h"
#include "StringStorage.h"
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
	if (registry.HasModule(StableId("OptionalGameplay"), "OptionalGameplay"))
		return 17;

	wi::scene::Scene scene;
	scene.Entity_CreateTransform("Non-actor query target");
	ObjectRuntime runtime(scene, registry);
	const auto actor = runtime.CreateActor(native_actor_type, "Module-backed actor");
	if (!actor)
		return 3;
	ActorBinding binding{runtime, actor, registry};
	binding.objects = MakeObjectAccess(runtime);
	StringStorage strings;
	binding.strings = strings.Access();
	const auto set_result = generated::graph_6187382519971469249_6187382519971469280(binding.Host(), 3);
	if (set_result.fault != Fault::None)
		return 5;
	if (DecodeU32(set_result.value) != 3)
		return 6;
	const auto result = generated::graph_6187382519971469249_6187382519971469260(binding.Host());
	if (result.fault != Fault::None)
		return 7;
	const auto entity = runtime.Resolve(actor);
	const auto* component = scene.gameplay_actors.GetComponent(entity);
	if (DecodeU32(result.value) != 10)
		return 8;
	if (component == nullptr || component->score != 10)
		return 9;
	const auto reset_score = generated::graph_6187382519971469249_6187382519971469280(binding.Host(), 0);
	const auto overloaded_points = generated::graph_6187382519971469249_6187382519971469440(binding.Host());
	if (reset_score.fault != Fault::None || DecodeU32(reset_score.value) != 0 ||
		overloaded_points.fault != Fault::None || DecodeU32(overloaded_points.value) != 4 ||
		component->score != 4)
		return 15;
	const auto query_result = generated::graph_6187382519971469249_6187382519971469310(binding.Host());
	if (query_result.fault != Fault::None || DecodeU32(query_result.value) != 1)
		return 10;
	const auto entity_query_result = generated::graph_6187382519971469249_6187382519971469470(binding.Host());
	if (entity_query_result.fault != Fault::None || DecodeU32(entity_query_result.value) != 1)
		return 16;
	const auto actor_object = generated::graph_6187382519971469249_6187382519971469330(binding.Host());
	if (actor_object.fault != Fault::None ||
		runtime.ResolveObjectEntity(DecodeU64(actor_object.value)) != runtime.Resolve(actor))
		return 11;
	const auto verified_actor = generated::graph_6187382519971469249_6187382519971469350(binding.Host());
	if (verified_actor.fault != Fault::None || verified_actor.value != 1)
		return 12;
	const auto self_object = EncodeU64(runtime.ObjectValue(actor));
	const auto supplied_actor = generated::graph_6187382519971469249_6187382519971469400(
		binding.Host(), self_object);
	const auto supplied_null = generated::graph_6187382519971469249_6187382519971469400(
		binding.Host(), EncodeU64(0));
	if (supplied_actor.fault != Fault::None || supplied_actor.value != 1 ||
		supplied_null.fault != Fault::None || supplied_null.value != 0)
		return 13;
	const auto normalized_label = generated::graph_6187382519971469249_6187382519971469420(binding.Host());
	std::string_view normalized_text;
	if (normalized_label.fault != Fault::None ||
		!strings.Access().Read(normalized_label.value, normalized_text) || normalized_text != "campaign!")
		return 14;
	if (!runtime.DestroyActor(actor))
		return 4;
	return 0;
}
