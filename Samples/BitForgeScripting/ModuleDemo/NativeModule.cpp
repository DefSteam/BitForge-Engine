#include "NativeModule.h"
#include "wiScene.h"

#include <limits>

namespace
{
	constexpr wi::gameplay::TypeId sample_native_actor_type =
		wi::gameplay::StableId("bitforge.samples.NativeActor");
	constexpr wi::gameplay::MemberId add_campaign_points_function =
		wi::gameplay::StableId("bitforge.samples.NativeActor.AddCampaignPoints");
	constexpr wi::gameplay::MemberId count_campaign_actors_function =
		wi::gameplay::StableId("bitforge.samples.NativeActor.CountCampaignActors");
	constexpr wi::gameplay::MemberId campaign_points_property =
		wi::gameplay::StableId("bitforge.samples.NativeActor.CampaignPoints");

	void* GetSampleNativeActor(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept
	{
		auto* actor = scene.gameplay_actors.GetComponent(entity);
		return actor != nullptr && actor->type_id == sample_native_actor_type ? actor : nullptr;
	}

	void* CastSampleNativeActorToActor(void* component) noexcept
	{
		return component;
	}

	bool AddCampaignPoints(void* component, std::span<const uint64_t> arguments, uint64_t& result) noexcept
	{
		if (component == nullptr || arguments.size() != 1 ||
			arguments.front() > std::numeric_limits<uint32_t>::max())
			return false;
		auto& score = static_cast<wi::gameplay::ActorComponent*>(component)->score;
		const auto points = static_cast<uint32_t>(arguments.front());
		if (score > std::numeric_limits<uint32_t>::max() - points)
			return false;
		score += points;
		result = score;
		return true;
	}

	bool CountCampaignActors(wi::gameplay::NativeCallContext& context,
		std::span<const uint64_t> arguments, uint64_t& result) noexcept
	{
		std::size_t total = 0;
		std::size_t written = 0;
		if (!arguments.empty() || !context.objects.QueryActors(sample_native_actor_type, {}, total, written) ||
			written != 0 || total > std::numeric_limits<uint32_t>::max())
			return false;
		result = total;
		return true;
	}

	bool ReadCampaignPoints(void* component, uint64_t& value) noexcept
	{
		if (component == nullptr)
			return false;
		value = static_cast<wi::gameplay::ActorComponent*>(component)->score;
		return true;
	}

	bool WriteCampaignPoints(void* component, uint64_t value) noexcept
	{
		if (component == nullptr || value > std::numeric_limits<uint32_t>::max())
			return false;
		static_cast<wi::gameplay::ActorComponent*>(component)->score = static_cast<uint32_t>(value);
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
	wi::gameplay::PropertyDescriptor property;
	property.id = campaign_points_property;
	property.name = "campaign_points";
	property.type = wi::gameplay::PropertyType::U32;
	property.read = ReadCampaignPoints;
	property.write = WriteCampaignPoints;
	if (!registry.RegisterProperty(sample_native_actor_type, std::move(property)))
		return false;

	wi::gameplay::FunctionDescriptor function;
	function.id = add_campaign_points_function;
	function.name = "AddCampaignPoints";
	function.parameters = {wi::gameplay::PropertyType::U32};
	function.has_result = true;
	function.result_type = wi::gameplay::PropertyType::U32;
	function.invoke_component_with_args = AddCampaignPoints;
	if (!registry.RegisterFunction(sample_native_actor_type, std::move(function)))
		return false;

	wi::gameplay::FunctionDescriptor count;
	count.id = count_campaign_actors_function;
	count.name = "CountCampaignActors";
	count.has_result = true;
	count.result_type = wi::gameplay::PropertyType::U32;
	count.invoke_with_context = CountCampaignActors;
	return registry.RegisterFunction(sample_native_actor_type, std::move(count));
}
