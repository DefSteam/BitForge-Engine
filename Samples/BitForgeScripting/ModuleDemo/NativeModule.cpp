#include "NativeModule.h"
#include "wiScene.h"

#include <array>
#include <bit>
#include <limits>
#include <string_view>

namespace
{
	constexpr wi::gameplay::TypeId sample_native_actor_type =
		wi::gameplay::StableId("bitforge.samples.NativeActor");
	constexpr wi::gameplay::MemberId add_campaign_points_function =
		wi::gameplay::StableId("bitforge.samples.NativeActor.AddCampaignPoints");
	constexpr wi::gameplay::MemberId add_campaign_points_signed_function =
		wi::gameplay::StableId("bitforge.samples.NativeActor.AddCampaignPoints.i32");
	constexpr wi::gameplay::MemberId count_campaign_actors_function =
		wi::gameplay::StableId("bitforge.samples.NativeActor.CountCampaignActors");
	constexpr wi::gameplay::MemberId count_non_actor_entities_function =
		wi::gameplay::StableId("bitforge.samples.NativeActor.CountNonActorSceneEntities");
	constexpr wi::gameplay::MemberId find_campaign_actor_function =
		wi::gameplay::StableId("bitforge.samples.NativeActor.FindCampaignActor");
	constexpr wi::gameplay::MemberId is_campaign_actor_function =
		wi::gameplay::StableId("bitforge.samples.NativeActor.IsCampaignActor");
	constexpr wi::gameplay::MemberId normalize_campaign_label_function =
		wi::gameplay::StableId("bitforge.samples.NativeActor.NormalizeCampaignLabel");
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

	bool AddCampaignPointsSigned(void* component, std::span<const uint64_t> arguments, uint64_t& result) noexcept
	{
		if (component == nullptr || arguments.size() != 1 ||
			arguments.front() > std::numeric_limits<uint32_t>::max())
			return false;
		auto& score = static_cast<wi::gameplay::ActorComponent*>(component)->score;
		const int64_t delta = std::bit_cast<int32_t>(static_cast<uint32_t>(arguments.front()));
		const int64_t next = static_cast<int64_t>(score) + delta;
		if (next < 0 || next > std::numeric_limits<int32_t>::max())
			return false;
		score = static_cast<uint32_t>(next);
		result = score;
		return true;
	}

	bool CountCampaignActors(wi::gameplay::NativeCallContext& context,
		std::span<const uint64_t> arguments, uint64_t& result) noexcept
	{
		constexpr std::array<std::string_view, 1> required_components{
			"wi::scene::Scene::transforms"};
		std::size_t total = 0;
		std::size_t written = 0;
		if (!arguments.empty() || !context.objects.QueryActors(sample_native_actor_type,
			required_components, {}, {}, total, written) ||
			written != 0 || total > std::numeric_limits<uint32_t>::max())
			return false;
		result = total;
		return true;
	}

	bool CountNonActorSceneEntities(wi::gameplay::NativeCallContext& context,
		std::span<const uint64_t> arguments, uint64_t& result) noexcept
	{
		constexpr std::array<std::string_view, 1> required{"wi::scene::Scene::transforms"};
		constexpr std::array<std::string_view, 1> excluded{"bitforge::scene::Scene::gameplay_actors"};
		std::array<wi::gameplay::SceneEntityHandle, 4> entities{};
		std::size_t total = 0;
		std::size_t written = 0;
		if (!arguments.empty() || !context.objects.QueryEntities(required, excluded, entities, total, written) ||
			total != written || total > std::numeric_limits<uint32_t>::max())
			return false;
		for (std::size_t i = 0; i < written; ++i)
		{
			const auto entity = context.objects.ResolveEntity(entities[i]);
			if (entity == wi::ecs::INVALID_ENTITY || context.scene.gameplay_actors.Contains(entity))
				return false;
		}
		result = total;
		return true;
	}

	bool FindCampaignActor(wi::gameplay::NativeCallContext& context,
		std::span<const uint64_t> arguments, uint64_t& result) noexcept
	{
		constexpr std::array<std::string_view, 1> required_components{
			"wi::scene::Scene::transforms"};
		std::array<wi::gameplay::ObjectHandle, 1> actors{};
		std::size_t total = 0;
		std::size_t written = 0;
		if (!arguments.empty() || !context.objects.QueryActors(sample_native_actor_type,
			required_components, {}, actors, total, written))
			return false;
		if (written == 0)
		{
			if (total != 0)
				return false;
			result = 0;
			return true;
		}
		result = context.objects.ObjectValue(actors.front());
		return result != 0 && context.objects.IsObjectValueValid(result);
	}

	bool IsCampaignActor(wi::gameplay::NativeCallContext& context,
		std::span<const uint64_t> arguments, uint64_t& result) noexcept
	{
		if (arguments.size() != 1)
			return false;
		const auto actor = context.objects.ResolveObjectValue(arguments.front());
		result = actor && context.objects.IsInstanceOf(actor, sample_native_actor_type) ? 1 : 0;
		return true;
	}

	bool NormalizeCampaignLabel(wi::gameplay::NativeCallContext& context,
		std::span<const uint64_t> arguments, uint64_t& result) noexcept
	{
		if (arguments.size() != 1)
			return false;
		std::string_view input;
		if (!context.strings.Read(arguments.front(), input) || input != "campaign")
			return false;
		constexpr std::string_view normalized = "campaign!";
		return context.strings.Intern(normalized, result);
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

	wi::gameplay::FunctionDescriptor signed_function;
	signed_function.id = add_campaign_points_signed_function;
	signed_function.name = "AddCampaignPoints";
	signed_function.parameters = {wi::gameplay::PropertyType::I32};
	signed_function.has_result = true;
	signed_function.result_type = wi::gameplay::PropertyType::I32;
	signed_function.invoke_component_with_args = AddCampaignPointsSigned;
	if (!registry.RegisterFunction(sample_native_actor_type, std::move(signed_function)))
		return false;

	wi::gameplay::FunctionDescriptor count;
	count.id = count_campaign_actors_function;
	count.name = "CountCampaignActors";
	count.has_result = true;
	count.result_type = wi::gameplay::PropertyType::U32;
	count.invoke_with_context = CountCampaignActors;
	if (!registry.RegisterFunction(sample_native_actor_type, std::move(count)))
		return false;

	wi::gameplay::FunctionDescriptor count_entities;
	count_entities.id = count_non_actor_entities_function;
	count_entities.name = "CountNonActorSceneEntities";
	count_entities.has_result = true;
	count_entities.result_type = wi::gameplay::PropertyType::U32;
	count_entities.invoke_with_context = CountNonActorSceneEntities;
	if (!registry.RegisterFunction(sample_native_actor_type, std::move(count_entities)))
		return false;

	wi::gameplay::FunctionDescriptor find;
	find.id = find_campaign_actor_function;
	find.name = "FindCampaignActor";
	find.has_result = true;
	find.result_type = wi::gameplay::PropertyType::Object;
	find.invoke_with_context = FindCampaignActor;
	if (!registry.RegisterFunction(sample_native_actor_type, std::move(find)))
		return false;

	wi::gameplay::FunctionDescriptor is_actor;
	is_actor.id = is_campaign_actor_function;
	is_actor.name = "IsCampaignActor";
	is_actor.parameters = {wi::gameplay::PropertyType::Object};
	is_actor.has_result = true;
	is_actor.result_type = wi::gameplay::PropertyType::Bool;
	is_actor.invoke_with_context = IsCampaignActor;
	if (!registry.RegisterFunction(sample_native_actor_type, std::move(is_actor)))
		return false;

	wi::gameplay::FunctionDescriptor normalize;
	normalize.id = normalize_campaign_label_function;
	normalize.name = "NormalizeCampaignLabel";
	normalize.parameters = {wi::gameplay::PropertyType::String};
	normalize.has_result = true;
	normalize.result_type = wi::gameplay::PropertyType::String;
	normalize.invoke_with_context = NormalizeCampaignLabel;
	return registry.RegisterFunction(sample_native_actor_type, std::move(normalize));
}
