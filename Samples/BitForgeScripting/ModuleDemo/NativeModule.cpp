#include "NativeModule.h"
#include "wiScene.h"

#include <limits>

namespace
{
	constexpr wi::gameplay::TypeId sample_native_actor_type =
		wi::gameplay::StableId("bitforge.samples.NativeActor");
	constexpr wi::gameplay::MemberId add_campaign_points_function =
		wi::gameplay::StableId("bitforge.samples.NativeActor.AddCampaignPoints");

	void* GetSampleNativeActor(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept
	{
		auto* actor = scene.gameplay_actors.GetComponent(entity);
		return actor != nullptr && actor->type_id == sample_native_actor_type ? actor : nullptr;
	}

	void* CastSampleNativeActorToActor(void* component) noexcept
	{
		return component;
	}

	bool AddCampaignPoints(void* component) noexcept
	{
		auto& score = static_cast<wi::gameplay::ActorComponent*>(component)->score;
		if (score > std::numeric_limits<uint32_t>::max() - 7u)
			return false;
		score += 7u;
		return true;
	}
}

BITFORGE_NATIVE_MODULE(SampleGameplay)
{
	wi::gameplay::TypeDescriptor actor;
	actor.id = sample_native_actor_type;
	actor.name = "bitforge.samples.NativeActor";
	actor.get_component = GetSampleNativeActor;
	actor.base_type = wi::gameplay::ACTOR_COMPONENT_TYPE;
	actor.cast_base = CastSampleNativeActorToActor;
	if (!registry.RegisterType(std::move(actor)))
		return false;

	wi::gameplay::FunctionDescriptor function;
	function.id = add_campaign_points_function;
	function.name = "AddCampaignPoints";
	function.invoke_component = AddCampaignPoints;
	return registry.RegisterFunction(sample_native_actor_type, std::move(function));
}
