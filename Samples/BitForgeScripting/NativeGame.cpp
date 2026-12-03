#include "BitForgeGraphs.h"
#include "EngineBinding.h"
#include "NativeModule.h"
#include "ScriptObjectStorage.h"
#include "ScriptWorld.h"
#include "StringStorage.h"
#include "StructStorage.h"
#include "wiScene.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>

namespace
{
	bool CheckInheritedClassDefaults(const wi::gameplay::TypeRegistry& registry)
	{
		using namespace bitforge::scripting;
		using namespace wi::gameplay;
		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Inherited script actor"));
		if (entity == wi::ecs::INVALID_ENTITY)
			return false;
		auto& script = scene.actor_scripts.Create(entity);
		script.asset = 8000;
		script.start = 8060;
		script.update = 8010;
		ScriptWorld world(scene, registry);
		if (!world.Start(generated::ActorLifecycle()))
			return false;
		uint64_t inherited = 0, local = 0;
		auto* runtime = world.Objects();
		auto* instance = scene.actor_scripts.GetComponent(entity);
		if (runtime == nullptr || instance == nullptr ||
			!instance->ReadVariable(350, ActorScriptComponent::VariableType::F32, inherited) ||
			!instance->ReadVariable(8500, ActorScriptComponent::VariableType::I32, local))
		{
			world.Stop();
			return false;
		}
		ActorBinding binding{*runtime, runtime->TrackActor(entity), registry, instance, 8000};
		const auto read = generated::graph_8000_8020(binding.Host());
		if (read.fault != Fault::None || read.value != inherited || inherited != EncodeF32(1.5f) || local != 3 ||
			!instance->WriteVariable(350, ActorScriptComponent::VariableType::F32,
				static_cast<uint32_t>(EncodeF32(4.75f))) ||
			!instance->WriteVariable(8500, ActorScriptComponent::VariableType::I32, 9))
		{
			world.Stop();
			return false;
		}
		world.Stop();

		wi::Archive archive;
		archive.SetReadModeAndResetPos(false);
		scene.Serialize(archive);
		archive.SetReadModeAndResetPos(true);
		wi::scene::Scene restored_scene;
		restored_scene.Serialize(archive);
		if (restored_scene.actor_scripts.GetCount() != 1)
			return false;
		ScriptWorld restored(restored_scene, registry);
		if (!restored.Start(generated::ActorLifecycle()))
			return false;
		auto* restored_instance = restored_scene.actor_scripts.GetComponent(
			restored_scene.actor_scripts.GetEntity(0));
		uint64_t restored_inherited = 0, restored_local = 0;
		auto* restored_runtime = restored.Objects();
		if (restored_instance == nullptr || restored_runtime == nullptr ||
			!restored_instance->ReadVariable(350, ActorScriptComponent::VariableType::F32, restored_inherited) ||
			!restored_instance->ReadVariable(8500, ActorScriptComponent::VariableType::I32, restored_local))
		{
			restored.Stop();
			return false;
		}
		const auto restored_entity = restored_scene.actor_scripts.GetEntity(0);
		ActorBinding restored_binding{*restored_runtime, restored_runtime->TrackActor(restored_entity), registry,
			restored_instance, 8000};
		const auto restored_read = generated::graph_8000_8020(restored_binding.Host());
		const bool valid = restored.Update(0) && restored_read.fault == Fault::None &&
			restored_read.value == EncodeF32(4.75f) &&
			restored_inherited == EncodeF32(4.75f) && restored_local == 9;
		restored.Stop();
		return valid;
	}

	bool CheckActorField(const wi::gameplay::TypeRegistry& registry, bitforge::scripting::FunctionId event,
		bitforge::scripting::Id field, wi::gameplay::ActorScriptComponent::VariableType type,
		uint64_t default_value, uint64_t override_value)
	{
		using namespace bitforge::scripting;
		using namespace wi::gameplay;
		wi::scene::Scene source;
		ObjectRuntime setup(source, registry);
		const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Scalar counter"));
		if (entity == wi::ecs::INVALID_ENTITY)
			return false;
		auto& script = source.actor_scripts.Create(entity);
		script.asset = event.asset;
		script.start = script.update = event.graph;
		ScriptWorld original(source, registry);
		uint64_t stored = 0;
		if (!original.Start(generated::ActorLifecycle()) || !original.Update(0) ||
			!script.ReadVariable(field, type, stored) || stored != default_value)
			return false;
		original.Stop();
		if (!script.WriteVariable(field, type, override_value))
			return false;

		wi::Archive archive;
		archive.SetReadModeAndResetPos(false);
		source.Serialize(archive);
		archive.SetReadModeAndResetPos(true);
		wi::scene::Scene round_trip;
		round_trip.Serialize(archive);
		ScriptWorld restored(round_trip, registry);
		return restored.Start(generated::ActorLifecycle()) && restored.Update(0) &&
			round_trip.actor_scripts.GetCount() == 1 &&
			round_trip.actor_scripts[0].ReadVariable(field, type, stored) &&
			stored == override_value;
	}

	bool CheckStringField(const wi::gameplay::TypeRegistry& registry)
	{
		using namespace bitforge::scripting;
		using namespace wi::gameplay;
		wi::scene::Scene source;
		ObjectRuntime setup(source, registry);
		const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "String field actor"));
		if (entity == wi::ecs::INVALID_ENTITY)
			return false;
		auto& instance = source.actor_scripts.Create(entity);
		instance.asset = 4600;
		instance.update = 4601;
		ScriptWorld world(source, registry);
		std::string_view text;
		uint64_t enabled = 0;
		if (!world.Start(generated::ActorLifecycle()) || !instance.ReadString(4690, text) || text != "Café" ||
			!instance.ReadVariable(4691, ActorScriptComponent::VariableType::Bool, enabled) || enabled != 1 ||
			!world.Update(0) || !instance.ReadString(4690, text) || text != "Café λ")
			return false;
		world.Stop();
		const std::string saved("a\0b", 3);
		if (!instance.WriteString(4690, saved))
			return false;

		wi::Archive archive;
		source.Serialize(archive);
		archive.SetReadModeAndResetPos(true);
		wi::scene::Scene loaded;
		loaded.Serialize(archive);
		ScriptWorld restored(loaded, registry);
		return loaded.actor_scripts.GetCount() == 1 && restored.Start(generated::ActorLifecycle()) &&
			loaded.actor_scripts[0].ReadString(4690, text) && text == saved &&
			restored.Update(0) && loaded.actor_scripts[0].ReadString(4690, text) && text == saved + " λ";
	}

	bool CheckEnumField(const wi::gameplay::TypeRegistry& registry)
	{
		using namespace bitforge::scripting;
		using namespace wi::gameplay;
		constexpr Id member = 5090, type = 4890;
		wi::scene::Scene source;
		ObjectRuntime setup(source, registry);
		const auto actor = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Enum state actor"));
		if (actor == wi::ecs::INVALID_ENTITY)
			return false;
		auto& component = source.actor_scripts.Create(actor);
		component.asset = 5000;
		component.update = 5001;
		ScriptWorld original(source, registry);
		uint64_t value = 0;
		if (!original.Start(generated::ActorLifecycle()) || !component.ReadEnum(member, type, value) ||
			value != 123 || !original.Update(0) || !component.ReadEnum(member, type, value) || value != UINT64_MAX)
			return false;
		original.Stop();

		wi::Archive archive;
		source.Serialize(archive);
		archive.SetReadModeAndResetPos(true);
		wi::scene::Scene loaded;
		loaded.Serialize(archive);
		if (loaded.actor_scripts.GetCount() != 1)
			return false;
		auto& persisted = loaded.actor_scripts[0];
		ScriptWorld restored(loaded, registry);
		if (persisted.ReadEnum(member, 4891, value) || !restored.Start(generated::ActorLifecycle()) ||
			!restored.Update(0) || !persisted.ReadEnum(member, type, value) || value != UINT64_MAX)
			return false;

		// Raw scene edits lack a schema. Both startup and executable reads
		// validate against the compiled case set.
		if (!persisted.WriteEnum(member, type, 124) || restored.Update(0) || restored.FaultResult().fault != Fault::Native)
			return false;
		restored.Stop();
		ScriptWorld invalid(loaded, registry);
		return !invalid.Start(generated::ActorLifecycle()) && persisted.ReadEnum(member, type, value) && value == 124;
	}
	bool CheckStructField(const wi::gameplay::TypeRegistry& registry, bool nested)
	{
		using namespace bitforge::scripting;
		using namespace wi::gameplay;
		using Component = ActorScriptComponent;
		const Id member = nested ? 5690 : 5490, type = nested ? 5292 : 5290;
		const auto read = [&](const Component& component, std::span<const Component::StructField>& fields) {
			if (!component.ReadStruct(member, type, fields))
				return false;
			if (nested)
			{
				if (fields.size() != 1 || fields[0].id != 1 ||
					fields[0].type != Component::VariableType::Struct || fields[0].struct_type != 5290)
					return false;
				fields = fields[0].fields;
			}
			return fields.size() == 3;
		};
		const auto write = [&](Component& component, const std::vector<Component::StructField>& fields) {
			if (!nested)
				return component.WriteStruct(member, type, fields);
			std::vector<Component::StructField> parent;
			parent.push_back({1, Component::VariableType::Struct, 0, {}, 0, 5290, fields});
			return component.WriteStruct(member, type, std::move(parent));
		};
		wi::scene::Scene source;
		ObjectRuntime setup(source, registry);
		const auto actor = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Struct field actor"));
		if (actor == wi::ecs::INVALID_ENTITY)
			return false;
		auto& component = source.actor_scripts.Create(actor);
		component.asset = nested ? 5600 : 5400;
		component.update = nested ? 5601 : 5401;
		ScriptWorld original(source, registry);
		std::span<const Component::StructField> fields;
		if (!original.Start(generated::ActorLifecycle()) || !read(component, fields) ||
			fields[0].value != 0 || !fields[1].text.empty() || fields[2].value != 123 ||
			!original.Update(0) || !read(component, fields) ||
			fields[0].value != 42 || fields[1].text != "Café" || fields[2].value != UINT64_MAX)
			return false;
		original.Stop();

		auto override = std::vector(fields.begin(), fields.end());
		override[1].text = std::string("saved\0item", 10);
		if (!write(component, override))
			return false;
		wi::Archive archive;
		source.Serialize(archive);
		archive.SetReadModeAndResetPos(true);
		wi::scene::Scene loaded;
		loaded.Serialize(archive);
		if (loaded.actor_scripts.GetCount() != 1)
			return false;
		auto& restored = loaded.actor_scripts[0];
		ScriptWorld play(loaded, registry);
		if (!play.Start(generated::ActorLifecycle()) || !play.Update(0) || !read(restored, fields) ||
			!std::ranges::equal(fields, override))
			return false;

		override[2].value = 99;
		if (!write(restored, override) || play.Update(0) || play.FaultResult().fault != Fault::Native)
			return false;
		ScriptWorld invalid(loaded, registry);
		return !invalid.Start(generated::ActorLifecycle());
	}

	bool CheckStrongActorField(const wi::gameplay::TypeRegistry& registry)
	{
		using namespace bitforge::scripting;
		using namespace wi::gameplay;
		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const auto owner = setup.CreateActor(ACTOR_COMPONENT_TYPE, "Strong field native owner");
		if (!owner)
			return false;
		const auto owner_entity = setup.Resolve(owner);
		auto& component = scene.actor_scripts.Create(owner_entity);
		component.asset = 390;
		component.update = 720;
		ScriptWorld world(scene, registry);
		if (!world.Start(generated::ActorLifecycle()))
			return false;
		auto* objects = world.Objects();
		const auto actor = objects->TrackActor(owner_entity);
		auto target = objects->CreateManagedActor(ACTOR_COMPONENT_TYPE, "Strong field native target");
		const auto target_handle = target.Handle();
		const auto target_entity = objects->Resolve(target_handle);
		const auto weak = EncodeU64(objects->ObjectValue(target_handle));
		StrongObjectStorage write_storage(*objects);
		ActorBinding binding{*objects, actor, registry, &component, component.asset};
		binding.objects = MakeObjectAccess(*objects);
		binding.strong_objects = write_storage.Access();
		const auto retained = generated::graph_390_730(binding.Host(), weak);
		wi::ecs::Entity stored_target = wi::ecs::INVALID_ENTITY;
		if (!target.IsValid() || target_entity == wi::ecs::INVALID_ENTITY || !actor || weak == 0 ||
			retained.fault != Fault::None || !write_storage.Access().Valid(retained.value) ||
			generated::graph_390_760(binding.Host(), retained.value).fault != Fault::None ||
			!component.ReadStrongObject(392, stored_target) || stored_target != target_entity)
			return false;
		target.Reset();
		write_storage.Reset();
		if (!world.Update(0) || objects->Resolve(target_handle) != target_entity)
			return false;

		StrongObjectStorage read_storage(*objects);
		binding.strong_objects = read_storage.Access();
		const auto loaded = generated::graph_390_770(binding.Host());
		Scalar loaded_weak = 0;
		if (loaded.fault != Fault::None || !read_storage.Access().Valid(loaded.value) ||
			!read_storage.Access().ToObject(loaded.value, loaded_weak) || loaded_weak != weak)
			return false;
		read_storage.Reset();
		binding.strong_objects = write_storage.Access();
		if (generated::graph_390_760(binding.Host(), 0).fault != Fault::None ||
			!world.Update(0) || objects->Resolve(target_handle) != wi::ecs::INVALID_ENTITY)
			return false;

		auto nested_target = objects->CreateManagedActor(ACTOR_COMPONENT_TYPE, "Nested strong field native target");
		const auto nested_handle = nested_target.Handle();
		const auto nested_weak = EncodeU64(objects->ObjectValue(nested_handle));
		StrongObjectStorage nested_write_roots(*objects);
		binding.strong_objects = nested_write_roots.Access();
		StructStorage nested_write_values;
		binding.structs = nested_write_values.Access(nested_write_roots.Access());
		const auto nested_retained = generated::graph_390_730(binding.Host(), nested_weak);
		Scalar nested_link = 0;
		if (!nested_target.IsValid() || nested_weak == 0 || nested_retained.fault != Fault::None ||
			!binding.structs.Create(StructType(5394),
				std::array{StructField{1, ValueType::StrongObject, nested_retained.value}}, nested_link) ||
			generated::graph_390_780(binding.Host(), nested_link).fault != Fault::None)
			return false;
		nested_target.Reset();
		nested_write_roots.Reset();
		if (!world.Update(0) || objects->Resolve(nested_handle) == wi::ecs::INVALID_ENTITY)
			return false;

		StrongObjectStorage nested_read_roots(*objects);
		StructStorage nested_read_values;
		binding.strong_objects = nested_read_roots.Access();
		binding.structs = nested_read_values.Access(nested_read_roots.Access());
		const auto nested_value = generated::graph_390_790(binding.Host());
		std::span<const StructField> nested_fields;
		Scalar nested_strong = 0, nested_read_weak = 0;
		if (nested_value.fault != Fault::None ||
			!binding.structs.Read(StructType(5394), nested_value.value, nested_fields) || nested_fields.size() != 1 ||
			(nested_strong = nested_fields[0].value) == 0 || !nested_read_roots.Access().Valid(nested_strong) ||
			!nested_read_roots.Access().ToObject(nested_strong, nested_read_weak) || nested_read_weak != nested_weak)
			return false;
		Scalar empty_link = 0;
		if (!binding.structs.Create(StructType(5394), std::array{StructField{1, ValueType::StrongObject, 0}}, empty_link) ||
			generated::graph_390_780(binding.Host(), empty_link).fault != Fault::None)
			return false;
		nested_read_values.Reset();
		nested_read_roots.Reset();
		if (!world.Update(0) || objects->Resolve(nested_handle) != wi::ecs::INVALID_ENTITY)
			return false;
		world.Stop();
		return true;
	}

}

int main()
{
	using namespace bitforge::scripting;
	using namespace wi::gameplay;
	TypeRegistry registry;
	if (!RegisterExampleActorType(registry) || !RegisterAllProjectNativeModules(registry) || !registry.Freeze())
		return 1;

	// The authored scene owns the attachment. Its archive contains stable
	// asset/graph IDs and the engine remaps its entity into a play scene.
	wi::scene::Scene source;
	ObjectRuntime setup(source, registry);
	const auto actor = setup.CreateActor(ACTOR_COMPONENT_TYPE, "Native sample actor");
	if (!actor)
		return 1;
	constexpr FunctionId boost{300, 301};
	auto& attachment = source.actor_scripts.Create(setup.Resolve(actor));
	attachment.asset = boost.asset;
	attachment.start = boost.graph;
	attachment.update = boost.graph;
	attachment.stop = boost.graph;
	if (!attachment.variables.empty())
		return 1; // The native package must initialize this from the compiled class default.
	const auto overridden_actor = setup.CreateActor(ACTOR_COMPONENT_TYPE, "Native sample override actor");
	if (!overridden_actor)
		return 1;
	auto& overridden_attachment = source.actor_scripts.Create(setup.Resolve(overridden_actor));
	overridden_attachment.asset = boost.asset;
	overridden_attachment.start = boost.graph;
	overridden_attachment.update = boost.graph;
	overridden_attachment.stop = boost.graph;
	if (!overridden_attachment.InitializeVariable(350, ActorScriptComponent::VariableType::F32,
		static_cast<uint32_t>(EncodeF32(2.0f))))
		return 1;
	wi::Archive archive;
	archive.SetReadModeAndResetPos(false);
	source.Serialize(archive);
	archive.SetReadModeAndResetPos(true);

	wi::scene::Scene play;
	play.Serialize(archive);
	ScriptWorld world(play, registry);
	if (!world.Start(generated::ActorLifecycle()))
		return 1;
	uint64_t default_member = 0;
	const auto actor_entity = play.gameplay_actors.GetEntity(0);
	const auto* actor_script = play.actor_scripts.GetComponent(actor_entity);
	uint64_t override_member = 0;
	const auto override_entity = play.gameplay_actors.GetEntity(1);
	const auto* override_script = play.actor_scripts.GetComponent(override_entity);
	if (actor_script == nullptr || !actor_script->ReadVariable(350,
		ActorScriptComponent::VariableType::F32, default_member) ||
		std::bit_cast<float>(static_cast<uint32_t>(default_member)) != 1.5f ||
		override_script == nullptr || !override_script->ReadVariable(350,
			ActorScriptComponent::VariableType::F32, override_member) ||
		std::bit_cast<float>(static_cast<uint32_t>(override_member)) != 2.0f ||
		!world.Update(1.0f / 60.0f))
		return 1;
	world.Stop();
	ObjectRuntime inspect(play, registry);
	const auto play_actor = inspect.TrackActor(play.gameplay_actors.GetEntity(0));
	if (!play_actor)
		return 1;
	auto* instance = play.actor_scripts.GetComponent(play.gameplay_actors.GetEntity(0));
	ActorBinding actor_binding{inspect, play_actor, registry, instance, boost.asset};
	const auto script_speed = generated::graph_300_320(actor_binding.Host());
	const auto member_initial = generated::graph_300_360(actor_binding.Host());
	const auto member_write = generated::graph_300_380(actor_binding.Host(), 3.25f);
	const auto member_updated = generated::graph_300_360(actor_binding.Host());
	const auto health_initial = generated::graph_300_500(actor_binding.Host());
	const auto health_write = generated::graph_300_520(actor_binding.Host(), -75);
	const auto health_updated = generated::graph_300_500(actor_binding.Host());
	const auto enabled_initial = generated::graph_300_540(actor_binding.Host());
	const auto enabled_write = generated::graph_300_560(actor_binding.Host(), false);
	const auto enabled_updated = generated::graph_300_540(actor_binding.Host());

	const auto answer = generated::graph_100_101({});
	const auto sum = generated::graph_200_201({}, 10);
	const auto factorial = generated::graph_200_240({}, 10);
	const auto float_add = generated::graph_500_501({});
	const auto float_less = generated::graph_500_520({}, 1.5f, 2.0f);
	const auto float_scale = generated::graph_500_540({}, 1.25f);
	const auto float_divide = generated::graph_500_560({}, 1.0f, 0.0f);
	const auto float_call = generated::graph_500_580({}, 1.25f);
	const auto unsigned_call = generated::graph_700_840({}, 4294967294u, 1u);
	const auto converted = generated::graph_1000_1101({}, 1.75f);
	const auto default_args = generated::graph_1300_1341({});
	const auto double_call = generated::graph_1700_1780({}, 1.0000000000000002);
	const auto signed_min = generated::graph_2000_2461({});
	const auto unsigned_max = generated::graph_2000_2321({}, UINT64_MAX - 1, 1);
	const auto widening = generated::graph_3000_3141({});
	const auto fallback = generated::graph_3300_3301({}, 1e20);
	const auto shift = generated::graph_3400_3441({}, INT64_MIN, 63);
	const auto predicate = generated::graph_3700_3921({}, true, 2);
	const auto remainder = generated::graph_4000_4021({}, INT64_MIN, -1);
	const auto negate = generated::graph_4000_4101({}, INT64_MAX);
	StringStorage strings;
	const auto access = strings.Access();
	const auto string_result = generated::graph_4400_4421({.strings = access});
	const auto concatenated_length = generated::graph_4400_4521({.strings = access});
	const auto enum_result = generated::graph_4900_4901({});
	StructStorage structs;
	const auto copied = generated::graph_5200_5301({.strings = access, .structs = structs.Access()}, 42);
	const auto replaced = generated::graph_5200_5381({.strings = access, .structs = structs.Access()});
	const auto nested = generated::graph_5200_5534({.strings = access, .structs = structs.Access()});
	const NativeHost struct_host{.strings = access, .structs = structs.Access()};
	const auto expanded_input = generated::graph_5200_5514(struct_host);
	const auto expanded = generated::graph_5200_5570(struct_host, expanded_input.value);
	const auto expanded_count = generated::graph_5200_5501(struct_host, expanded.value);
	const auto macro_choice = generated::graph_6200_6201({}, 1, 1, 32);
	const auto macro_skip = generated::graph_6200_6201({}, 0, 1, INT64_MAX);
	const auto generic_integer = generated::graph_6400_6450({}, 7);
	const auto generic_float = generated::graph_6400_6470({}, 1.25);
	const auto generic_function_integer = generated::graph_6400_6490({}, 37);
	const auto generic_function_float = generated::graph_6400_6510({}, 1.0000000000000002);
	const auto generic_function_in_macro = generated::graph_6400_6570({}, 83);
	std::string_view string_text;
	using FieldType = ActorScriptComponent::VariableType;
	if (answer.fault != Fault::None || answer.value != 42 ||
		sum.fault != Fault::None || sum.value != 45 ||
		factorial.fault != Fault::None || factorial.value != 3628800 ||
		float_add.fault != Fault::None || DecodeF32(float_add.value) != 3.5f ||
		float_less.fault != Fault::None || float_less.value != 1 ||
		float_scale.fault != Fault::None || DecodeF32(float_scale.value) != 2.5f ||
		float_divide.fault != Fault::None || !std::isinf(DecodeF32(float_divide.value)) ||
		float_call.fault != Fault::None || DecodeF32(float_call.value) != 2.5f ||
		unsigned_call.fault != Fault::None || DecodeU32(unsigned_call.value) != 4294967295u ||
		converted.fault != Fault::None || DecodeU32(converted.value) != 1u ||
		default_args.fault != Fault::None || DecodeU32(default_args.value) != 42u ||
		double_call.fault != Fault::None || DecodeF64(double_call.value) != 2.0000000000000004 ||
		signed_min.fault != Fault::None || signed_min.value != INT64_MIN ||
		unsigned_max.fault != Fault::None || DecodeU64(unsigned_max.value) != UINT64_MAX ||
		widening.fault != Fault::None || widening.value != UINT32_MAX ||
		fallback.fault != Fault::None || fallback.value != -17 ||
		shift.fault != Fault::None || shift.value != -1 ||
		predicate.fault != Fault::None || predicate.value != 1 ||
		remainder.fault != Fault::None || remainder.value != 0 ||
		negate.fault != Fault::None || negate.value != -INT64_MAX ||
		string_result.fault != Fault::None || !access.Read(string_result.value, string_text) ||
		concatenated_length.fault != Fault::None || concatenated_length.value != 8 ||
		enum_result.fault != Fault::None || DecodeU64(enum_result.value) != UINT64_MAX ||
		copied.fault != Fault::None || copied.value != 42 ||
		replaced.fault != Fault::None || replaced.value != 57 ||
		nested.fault != Fault::None || nested.value != 17 ||
		expanded_input.fault != Fault::None || expanded.fault != Fault::None ||
		expanded_count.fault != Fault::None || expanded_count.value != 17 ||
		macro_choice.fault != Fault::None || macro_choice.value != 42 ||
		macro_skip.fault != Fault::None || macro_skip.value != -1 ||
		generic_integer.fault != Fault::None || generic_integer.value != 28 ||
		generic_float.fault != Fault::None || DecodeF64(generic_float.value) != 5.0 ||
		generic_function_integer.fault != Fault::None || generic_function_integer.value != 37 ||
		generic_function_float.fault != Fault::None ||
		DecodeF64(generic_function_float.value) != 1.0000000000000002 ||
		generic_function_in_macro.fault != Fault::None || generic_function_in_macro.value != 83 ||
		string_text != "Café \"quote\" \\ path" ||
		!CheckStringField(registry) ||
		!CheckEnumField(registry) ||
		!CheckStructField(registry, false) || !CheckStructField(registry, true) ||
		!CheckActorField(registry, {900, 901}, 950, FieldType::U32, std::numeric_limits<uint32_t>::max(), uint32_t{1} << 31) ||
		!CheckActorField(registry, {1800, 1801}, 1850, FieldType::F64, std::bit_cast<uint64_t>(1.0000000000000002),
			std::bit_cast<uint64_t>(-0.0)) ||
		!CheckActorField(registry, {2600, 2601}, 2650, FieldType::U64, UINT64_MAX, uint64_t{1} << 63) ||
		!CheckActorField(registry, {2600, 2621}, 2651, FieldType::I64, uint64_t{1} << 63,
			DecodeU64(-INT64_C(9007199254740993))) ||
		!CheckStrongActorField(registry) ||
		!CheckInheritedClassDefaults(registry) ||
		script_speed.fault != Fault::None || DecodeF32(script_speed.value) != 4.0f ||
		member_initial.fault != Fault::None || DecodeF32(member_initial.value) != 1.5f ||
		member_write.fault != Fault::None || member_updated.fault != Fault::None ||
		DecodeF32(member_updated.value) != 3.25f ||
		health_initial.fault != Fault::None || health_initial.value != 100 ||
		health_write.fault != Fault::None || health_updated.fault != Fault::None || health_updated.value != -75 ||
		enabled_initial.fault != Fault::None || enabled_initial.value != 1 ||
		enabled_write.fault != Fault::None || enabled_updated.fault != Fault::None || enabled_updated.value != 0 ||
		world.FaultResult().fault != Fault::None || play.gameplay_actors.GetCount() != 2 ||
		play.gameplay_actors[0].move_speed != 4.0f || play.gameplay_actors[0].health != -75 ||
		play.gameplay_actors[0].enabled || source.gameplay_actors[0].move_speed != 1.0f ||
		source.gameplay_actors[0].health != 100 || !source.gameplay_actors[0].enabled)
		return 1;
	std::cout << "Answer " << answer.value << ", sum " << sum.value <<
		", factorial " << factorial.value << ", f32 " << DecodeF32(float_scale.value) <<
		", actor speed " << play.gameplay_actors[0].move_speed << '\n';
}
