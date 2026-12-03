#include "wiGameplay.h"
#include "wiScene.h"

#include <array>
#include <bit>
#include <iostream>
#include <limits>
#include <string_view>
#include <thread>

namespace
{
	constexpr wi::gameplay::TypeId INHERITANCE_BASE_TYPE = wi::gameplay::StableId("bitforge.tests.NativeBase");
	constexpr wi::gameplay::TypeId INHERITANCE_DERIVED_TYPE = wi::gameplay::StableId("bitforge.tests.NativeDerived");
	constexpr wi::gameplay::TypeId INHERITANCE_OTHER_TYPE = wi::gameplay::StableId("bitforge.tests.NativeOther");
	constexpr wi::gameplay::MemberId INHERITED_VALUE_PROPERTY = wi::gameplay::StableId("bitforge.tests.NativeBase.value");
	constexpr wi::gameplay::MemberId DERIVED_VALUE_PROPERTY = wi::gameplay::StableId("bitforge.tests.NativeDerived.value");
	constexpr wi::gameplay::MemberId INHERITED_CALL = wi::gameplay::StableId("bitforge.tests.NativeBase.Call");
	constexpr wi::gameplay::MemberId INHERITED_TYPED_CALL = wi::gameplay::StableId("bitforge.tests.NativeBase.AddPoints");
	constexpr wi::gameplay::MemberId INHERITED_SIGNED_TYPED_CALL =
		wi::gameplay::StableId("bitforge.tests.NativeBase.AddPoints.i32");
	constexpr wi::gameplay::MemberId INHERITED_QUERY_CALL = wi::gameplay::StableId("bitforge.tests.NativeBase.CountActors");
	constexpr wi::gameplay::MemberId INHERITED_OBJECT_ECHO_CALL = wi::gameplay::StableId("bitforge.tests.NativeBase.EchoObject");
	constexpr wi::gameplay::MemberId INHERITED_STRING_ECHO_CALL = wi::gameplay::StableId("bitforge.tests.NativeBase.EchoString");
	constexpr wi::gameplay::MemberId INHERITED_INVALID_STRING_RESULT_CALL =
		wi::gameplay::StableId("bitforge.tests.NativeBase.InvalidStringResult");
	constexpr wi::gameplay::MemberId INHERITED_BASE_ONLY_CALL = wi::gameplay::StableId("bitforge.tests.NativeBase.BaseOnlyCall");
	constexpr wi::gameplay::MemberId INHERITED_LEGACY_CALL = wi::gameplay::StableId("bitforge.tests.NativeBase.LegacyCall");
	constexpr wi::gameplay::ModuleId TRANSACTIONAL_TEST_MODULE = wi::gameplay::StableId("bitforge.tests.TransactionalModule");
	constexpr wi::gameplay::ModuleId REJECTED_TEST_MODULE = wi::gameplay::StableId("bitforge.tests.RejectedModule");
	constexpr wi::gameplay::TypeId MODULE_TEST_TYPE = wi::gameplay::StableId("bitforge.tests.ModuleType");
	constexpr wi::gameplay::TypeId REJECTED_MODULE_TYPE = wi::gameplay::StableId("bitforge.tests.RejectedModuleType");
	struct NativeBaseComponent
	{
		float value = 2.0f;
		int inherited_calls = 0;
		int overridden_calls = 0;
		uint32_t points = 0;
	};
	struct NativeDerivedComponent
	{
		uint64_t prefix = 0xB17F0A63ull;
		NativeBaseComponent base;
		float derived_value = 5.0f;
	};
	NativeDerivedComponent native_derived_component;
	int native_lifecycle_events[6]{};
	int native_lifecycle_event_count = 0;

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

	void* GetActorComponent(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept
	{
		return scene.gameplay_actors.GetComponent(entity);
	}

	bool RegisterTransactionalModule(wi::gameplay::TypeRegistry& registry) noexcept
	{
		wi::gameplay::TypeDescriptor type;
		type.id = MODULE_TEST_TYPE;
		type.name = "bitforge.tests.ModuleType";
		type.get_component = GetActorComponent;
		return registry.RegisterType(std::move(type));
	}

	bool RegisterRejectedModule(wi::gameplay::TypeRegistry& registry) noexcept
	{
		wi::gameplay::TypeDescriptor type;
		type.id = REJECTED_MODULE_TYPE;
		type.name = "bitforge.tests.RejectedModuleType";
		type.get_component = GetActorComponent;
		(void)registry.RegisterType(std::move(type));
		return false;
	}

	bool RegisterNestedModule(wi::gameplay::TypeRegistry& registry) noexcept
	{
		return registry.RegisterModule({REJECTED_TEST_MODULE, "bitforge.tests.NestedModule", RegisterRejectedModule});
	}

	void OnStart(wi::scene::Scene&, wi::ecs::Entity) noexcept
	{
		++start_count;
	}

	void OnUpdate(wi::scene::Scene&, wi::ecs::Entity, float dt) noexcept
	{
		++update_count;
		last_delta_time = dt;
	}

	void OnStop(wi::scene::Scene&, wi::ecs::Entity) noexcept
	{
		++stop_count;
	}

	void* GetNativeBase(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept
	{
		const auto* actor = scene.gameplay_actors.GetComponent(entity);
		return actor != nullptr && actor->type_id == INHERITANCE_DERIVED_TYPE ? &native_derived_component.base : nullptr;
	}

	void* GetNativeDerived(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept
	{
		const auto* actor = scene.gameplay_actors.GetComponent(entity);
		return actor != nullptr && actor->type_id == INHERITANCE_DERIVED_TYPE ? &native_derived_component : nullptr;
	}

	void* CastNativeDerivedToBase(void* component) noexcept
	{
		return &static_cast<NativeDerivedComponent*>(component)->base;
	}

	void* GetNativeOther(wi::scene::Scene&, wi::ecs::Entity) noexcept
	{
		return nullptr;
	}

	bool ReadNativeBaseValue(void* component, uint64_t& value) noexcept
	{
		value = std::bit_cast<uint32_t>(static_cast<NativeBaseComponent*>(component)->value);
		return true;
	}

	bool WriteNativeBaseValue(void* component, uint64_t value) noexcept
	{
		static_cast<NativeBaseComponent*>(component)->value = std::bit_cast<float>(static_cast<uint32_t>(value));
		return true;
	}

	bool ReadNativeDerivedValue(void* component, uint64_t& value) noexcept
	{
		value = std::bit_cast<uint32_t>(static_cast<NativeDerivedComponent*>(component)->derived_value);
		return true;
	}

	bool WriteNativeDerivedValue(void* component, uint64_t value) noexcept
	{
		static_cast<NativeDerivedComponent*>(component)->derived_value = std::bit_cast<float>(static_cast<uint32_t>(value));
		return true;
	}

	bool CallNativeBase(void* component) noexcept
	{
		++static_cast<NativeBaseComponent*>(component)->inherited_calls;
		return true;
	}

	bool CallNativeBaseLegacy(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept
	{
		auto* component = static_cast<NativeBaseComponent*>(GetNativeBase(scene, entity));
		if (component == nullptr)
			return false;
		++component->inherited_calls;
		return true;
	}

	bool OverrideNativeCall(void* component) noexcept
	{
		++static_cast<NativeDerivedComponent*>(component)->base.overridden_calls;
		return true;
	}

	bool AddNativeBasePoints(void* component, std::span<const uint64_t> arguments, uint64_t& result) noexcept
	{
		if (component == nullptr || arguments.size() != 1 || arguments.front() > std::numeric_limits<uint32_t>::max())
			return false;
		auto& points = static_cast<NativeBaseComponent*>(component)->points;
		const auto amount = static_cast<uint32_t>(arguments.front());
		if (points > std::numeric_limits<uint32_t>::max() - amount)
			return false;
		points += amount;
		result = points;
		return true;
	}

	bool AddNativeDerivedPoints(void* component, std::span<const uint64_t> arguments, uint64_t& result) noexcept
	{
		if (component == nullptr || arguments.size() != 1 ||
			arguments.front() > std::numeric_limits<uint32_t>::max() / 2u)
			return false;
		const auto amount = static_cast<uint32_t>(arguments.front()) * 2u;
		auto& points = static_cast<NativeDerivedComponent*>(component)->base.points;
		if (points > std::numeric_limits<uint32_t>::max() - amount)
			return false;
		points += amount;
		result = points;
		return true;
	}

	bool CountNativeBaseActors(wi::gameplay::NativeCallContext& context,
		std::span<const uint64_t> arguments, uint64_t& result) noexcept
	{
		std::size_t total = 0;
		std::size_t written = 0;
		if (!arguments.empty() || context.actor_type != INHERITANCE_DERIVED_TYPE ||
			context.function_owner != INHERITANCE_BASE_TYPE ||
			!context.objects.QueryActors(INHERITANCE_BASE_TYPE, {}, total, written) || written != 0)
			return false;
		result = total;
		return true;
	}

	bool EchoNativeObject(wi::gameplay::NativeCallContext&, std::span<const uint64_t> arguments,
		uint64_t& result) noexcept
	{
		if (arguments.size() != 1)
			return false;
		result = arguments.front();
		return true;
	}

	bool EchoNativeSigned(wi::gameplay::NativeCallContext& context, std::span<const uint64_t> arguments,
		uint64_t& result) noexcept
	{
		if (context.actor_type != INHERITANCE_DERIVED_TYPE || context.function_owner != INHERITANCE_DERIVED_TYPE ||
			arguments.size() != 1 || arguments.front() > std::numeric_limits<uint32_t>::max())
			return false;
		result = arguments.front();
		return true;
	}

	bool EchoNativeString(wi::gameplay::NativeCallContext& context, std::span<const uint64_t> arguments,
		uint64_t& result) noexcept
	{
		if (arguments.size() != 1)
			return false;
		std::string_view text;
		return context.strings.Read(arguments.front(), text) && context.strings.Intern(text, result);
	}

	bool ReturnInvalidNativeString(wi::gameplay::NativeCallContext&, std::span<const uint64_t> arguments,
		uint64_t& result) noexcept
	{
		if (!arguments.empty())
			return false;
		result = UINT64_MAX;
		return true;
	}

	bool TestStringValid(void*, uint64_t value) noexcept
	{
		return value == 1 || value == 2;
	}

	bool TestStringRead(void*, uint64_t value, const char*& bytes, std::size_t& length) noexcept
	{
		const std::string_view text = value == 1 ? "ready" : value == 2 ? "ready!" : std::string_view{};
		if (text.empty())
			return false;
		bytes = text.data();
		length = text.size();
		return true;
	}

	bool TestStringIntern(void*, const char* bytes, std::size_t length, uint64_t& value) noexcept
	{
		const std::string_view text{bytes, length};
		if (text == "ready")
			value = 1;
		else if (text == "ready!")
			value = 2;
		else
			return false;
		return true;
	}

	void PushNativeLifecycleEvent(int event) noexcept
	{
		if (native_lifecycle_event_count < 6)
			native_lifecycle_events[native_lifecycle_event_count++] = event;
	}

	void OnNativeBaseStart(wi::scene::Scene&, wi::ecs::Entity) noexcept { PushNativeLifecycleEvent(1); }
	void OnNativeDerivedStart(wi::scene::Scene&, wi::ecs::Entity) noexcept { PushNativeLifecycleEvent(2); }
	void OnNativeBaseUpdate(wi::scene::Scene&, wi::ecs::Entity, float) noexcept { PushNativeLifecycleEvent(3); }
	void OnNativeDerivedUpdate(wi::scene::Scene&, wi::ecs::Entity, float) noexcept { PushNativeLifecycleEvent(4); }
	void OnNativeBaseStop(wi::scene::Scene&, wi::ecs::Entity) noexcept { PushNativeLifecycleEvent(6); }
	void OnNativeDerivedStop(wi::scene::Scene&, wi::ecs::Entity) noexcept { PushNativeLifecycleEvent(5); }
}

int main()
{
	using namespace wi::gameplay;

	TypeRegistry module_registry;
	if (!Check(module_registry.RegisterModule({TRANSACTIONAL_TEST_MODULE, "bitforge.tests.TransactionalModule",
		RegisterTransactionalModule}), "native module registration failed") ||
		!Check(module_registry.HasModule(TRANSACTIONAL_TEST_MODULE), "registered module identity was not retained") ||
		!Check(module_registry.FindType(MODULE_TEST_TYPE) != nullptr, "module type was not published") ||
		!Check(!module_registry.RegisterModule({TRANSACTIONAL_TEST_MODULE, "bitforge.tests.RenamedModule",
			RegisterTransactionalModule}), "duplicate module ID was accepted") ||
		!Check(!module_registry.RegisterModule({StableId("bitforge.tests.OtherModule"),
			"bitforge.tests.TransactionalModule", RegisterTransactionalModule}), "duplicate module name was accepted"))
		return 1;

	TypeRegistry rejected_module_registry;
	if (!Check(!rejected_module_registry.RegisterModule({REJECTED_TEST_MODULE, "bitforge.tests.RejectedModule",
		RegisterRejectedModule}), "module failure was accepted") ||
		!Check(!rejected_module_registry.HasModule(REJECTED_TEST_MODULE) &&
			rejected_module_registry.FindType(REJECTED_MODULE_TYPE) == nullptr,
			"failed module left partial registry changes") ||
		!Check(!rejected_module_registry.RegisterModule({StableId("bitforge.tests.OuterModule"),
			"bitforge.tests.OuterModule", RegisterNestedModule}), "nested module registration was accepted"))
		return 1;

	TypeRegistry inheritance_registry;
	TypeDescriptor native_base;
	native_base.id = INHERITANCE_BASE_TYPE;
	native_base.name = "bitforge.tests.NativeBase";
	native_base.get_component = GetNativeBase;
	native_base.lifecycle = { OnNativeBaseStart, OnNativeBaseUpdate, OnNativeBaseStop };
	TypeDescriptor native_orphan;
	native_orphan.id = StableId("bitforge.tests.NativeOrphan");
	native_orphan.name = "bitforge.tests.NativeOrphan";
	native_orphan.get_component = GetNativeBase;
	native_orphan.base_type = StableId("bitforge.tests.MissingBase");
	native_orphan.cast_base = CastNativeDerivedToBase;
	if (!Check(!inheritance_registry.RegisterType(native_orphan), "unregistered native base type was accepted") ||
		!Check(inheritance_registry.RegisterType(native_base), "native base type registration failed"))
		return 1;
	PropertyDescriptor inherited_value;
	inherited_value.id = INHERITED_VALUE_PROPERTY;
	inherited_value.name = "value";
	inherited_value.read = ReadNativeBaseValue;
	inherited_value.write = WriteNativeBaseValue;
	if (!Check(inheritance_registry.RegisterProperty(INHERITANCE_BASE_TYPE, inherited_value),
		"native base property registration failed"))
		return 1;
	FunctionDescriptor inherited_call;
	inherited_call.id = INHERITED_CALL;
	inherited_call.name = "Call";
	inherited_call.invoke_component = CallNativeBase;
	FunctionDescriptor inherited_typed_call;
	inherited_typed_call.id = INHERITED_TYPED_CALL;
	inherited_typed_call.name = "AddPoints";
	inherited_typed_call.parameters = {PropertyType::U32};
	inherited_typed_call.has_result = true;
	inherited_typed_call.result_type = PropertyType::U32;
	inherited_typed_call.invoke_component_with_args = AddNativeBasePoints;
	FunctionDescriptor inherited_signed_typed_call;
	inherited_signed_typed_call.id = INHERITED_SIGNED_TYPED_CALL;
	inherited_signed_typed_call.name = "AddPoints";
	inherited_signed_typed_call.parameters = {PropertyType::I32};
	inherited_signed_typed_call.has_result = true;
	inherited_signed_typed_call.result_type = PropertyType::I32;
	inherited_signed_typed_call.invoke_with_context = EchoNativeSigned;
	FunctionDescriptor inherited_query_call;
	inherited_query_call.id = INHERITED_QUERY_CALL;
	inherited_query_call.name = "CountActors";
	inherited_query_call.has_result = true;
	inherited_query_call.result_type = PropertyType::U32;
	inherited_query_call.invoke_with_context = CountNativeBaseActors;
	FunctionDescriptor inherited_object_echo;
	inherited_object_echo.id = INHERITED_OBJECT_ECHO_CALL;
	inherited_object_echo.name = "EchoObject";
	inherited_object_echo.parameters = {PropertyType::Object};
	inherited_object_echo.has_result = true;
	inherited_object_echo.result_type = PropertyType::Object;
	inherited_object_echo.invoke_with_context = EchoNativeObject;
	FunctionDescriptor inherited_string_echo;
	inherited_string_echo.id = INHERITED_STRING_ECHO_CALL;
	inherited_string_echo.name = "EchoString";
	inherited_string_echo.parameters = {PropertyType::String};
	inherited_string_echo.has_result = true;
	inherited_string_echo.result_type = PropertyType::String;
	inherited_string_echo.invoke_with_context = EchoNativeString;
	FunctionDescriptor inherited_invalid_string_result;
	inherited_invalid_string_result.id = INHERITED_INVALID_STRING_RESULT_CALL;
	inherited_invalid_string_result.name = "InvalidStringResult";
	inherited_invalid_string_result.has_result = true;
	inherited_invalid_string_result.result_type = PropertyType::String;
	inherited_invalid_string_result.invoke_with_context = ReturnInvalidNativeString;
	FunctionDescriptor base_only_call;
	base_only_call.id = INHERITED_BASE_ONLY_CALL;
	base_only_call.name = "BaseOnlyCall";
	base_only_call.invoke_component = CallNativeBase;
	FunctionDescriptor legacy_base_call;
	legacy_base_call.id = INHERITED_LEGACY_CALL;
	legacy_base_call.name = "LegacyCall";
	legacy_base_call.invoke = CallNativeBaseLegacy;
	if (!Check(inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, inherited_call) &&
			inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, inherited_typed_call) &&
			inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, inherited_signed_typed_call) &&
			inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, inherited_query_call) &&
			inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, inherited_object_echo) &&
			inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, inherited_string_echo) &&
			inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, inherited_invalid_string_result) &&
		inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, base_only_call) &&
		inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, legacy_base_call),
		"native base function registration failed"))
		return 1;
	TypeDescriptor native_derived;
	native_derived.id = INHERITANCE_DERIVED_TYPE;
	native_derived.name = "bitforge.tests.NativeDerived";
	native_derived.get_component = GetNativeDerived;
	native_derived.lifecycle = { OnNativeDerivedStart, OnNativeDerivedUpdate, OnNativeDerivedStop };
	native_derived.base_type = INHERITANCE_BASE_TYPE;
	native_derived.cast_base = CastNativeDerivedToBase;
	if (!Check(inheritance_registry.RegisterType(native_derived), "native derived type registration failed"))
		return 1;
	PropertyDescriptor shadowed_property = inherited_value;
	PropertyDescriptor shadowed_property_id = inherited_value;
	shadowed_property_id.name = "renamed_value";
	PropertyDescriptor shadowed_property_name = inherited_value;
	shadowed_property_name.id = StableId("bitforge.tests.NativeDerived.shadowedValue");
	if (!Check(!inheritance_registry.RegisterProperty(INHERITANCE_DERIVED_TYPE, shadowed_property) &&
		!inheritance_registry.RegisterProperty(INHERITANCE_DERIVED_TYPE, shadowed_property_id) &&
		!inheritance_registry.RegisterProperty(INHERITANCE_DERIVED_TYPE, shadowed_property_name),
		"native derived property shadowed an inherited member ID or name"))
		return 1;
	PropertyDescriptor derived_value;
	derived_value.id = DERIVED_VALUE_PROPERTY;
	derived_value.name = "derived_value";
	derived_value.read = ReadNativeDerivedValue;
	derived_value.write = WriteNativeDerivedValue;
	FunctionDescriptor invalid_override = inherited_call;
	invalid_override.name = "OtherCall";
	invalid_override.invoke_component = OverrideNativeCall;
	FunctionDescriptor invalid_override_name = inherited_call;
	invalid_override_name.id = StableId("bitforge.tests.NativeDerived.OtherCall");
	invalid_override_name.invoke_component = OverrideNativeCall;
	FunctionDescriptor override_call = inherited_call;
	override_call.invoke_component = OverrideNativeCall;
	FunctionDescriptor invalid_typed_override = inherited_typed_call;
	invalid_typed_override.parameters = {PropertyType::I32};
	invalid_typed_override.invoke_component_with_args = AddNativeDerivedPoints;
	FunctionDescriptor invalid_typed_result_override = inherited_typed_call;
	invalid_typed_result_override.result_type = PropertyType::I32;
	invalid_typed_result_override.invoke_component_with_args = AddNativeDerivedPoints;
	FunctionDescriptor override_typed_call = inherited_typed_call;
	override_typed_call.invoke_component_with_args = AddNativeDerivedPoints;
	FunctionDescriptor override_signed_typed_call = inherited_signed_typed_call;
	override_signed_typed_call.invoke_with_context = EchoNativeSigned;
	FunctionDescriptor invalid_inherited_overload = inherited_signed_typed_call;
	invalid_inherited_overload.id = StableId("bitforge.tests.NativeDerived.AddPoints.I32Duplicate");
	FunctionDescriptor too_many_parameters = inherited_typed_call;
	too_many_parameters.parameters.resize(MAX_NATIVE_FUNCTION_PARAMETERS + 1, PropertyType::U32);
	FunctionDescriptor invalid_parameter_type = inherited_typed_call;
	invalid_parameter_type.parameters = {static_cast<PropertyType>(UINT8_MAX)};
	FunctionDescriptor invalid_contextless_string = inherited_typed_call;
	invalid_contextless_string.id = StableId("bitforge.tests.NativeBase.InvalidContextlessString");
	invalid_contextless_string.name = "InvalidContextlessString";
	invalid_contextless_string.parameters = {PropertyType::String};
	FunctionDescriptor duplicate_overload_signature = inherited_signed_typed_call;
	duplicate_overload_signature.id = StableId("bitforge.tests.NativeBase.AddPoints.I32Duplicate");
	if (!Check(!inheritance_registry.RegisterFunction(INHERITANCE_DERIVED_TYPE, invalid_override) &&
		!inheritance_registry.RegisterFunction(INHERITANCE_DERIVED_TYPE, invalid_override_name) &&
		!inheritance_registry.RegisterFunction(INHERITANCE_DERIVED_TYPE, invalid_typed_override) &&
		!inheritance_registry.RegisterFunction(INHERITANCE_DERIVED_TYPE, invalid_typed_result_override) &&
		!inheritance_registry.RegisterFunction(INHERITANCE_DERIVED_TYPE, invalid_inherited_overload) &&
		!inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, too_many_parameters) &&
		!inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, invalid_parameter_type) &&
		!inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, duplicate_overload_signature) &&
		!inheritance_registry.RegisterFunction(INHERITANCE_BASE_TYPE, invalid_contextless_string),
		"native override changed its stable identity") ||
		!Check(inheritance_registry.RegisterProperty(INHERITANCE_DERIVED_TYPE, derived_value),
			"native derived property registration failed") ||
		!Check(inheritance_registry.RegisterFunction(INHERITANCE_DERIVED_TYPE, override_call),
			"native function override registration failed") ||
		!Check(inheritance_registry.RegisterFunction(INHERITANCE_DERIVED_TYPE, override_typed_call),
			"native typed function override registration failed") ||
		!Check(inheritance_registry.RegisterFunction(INHERITANCE_DERIVED_TYPE, override_signed_typed_call),
			"native overloaded function override registration failed") ||
		!Check(inheritance_registry.IsA(INHERITANCE_DERIVED_TYPE, INHERITANCE_BASE_TYPE) &&
			!inheritance_registry.IsA(INHERITANCE_BASE_TYPE, INHERITANCE_DERIVED_TYPE),
			"native type ancestry check was incorrect"))
		return 1;
	TypeDescriptor unrelated_native;
	unrelated_native.id = INHERITANCE_OTHER_TYPE;
	unrelated_native.name = "bitforge.tests.NativeOther";
	unrelated_native.get_component = GetNativeOther;
	const TypeDescriptor* inherited_property_owner = inheritance_registry.FindPropertyOwner(
		INHERITANCE_DERIVED_TYPE, INHERITED_VALUE_PROPERTY);
	const TypeDescriptor* overridden_function_owner = inheritance_registry.FindFunctionOwner(
		INHERITANCE_DERIVED_TYPE, INHERITED_CALL);
	const TypeDescriptor* overridden_signed_function_owner = inheritance_registry.FindFunctionOwner(
		INHERITANCE_DERIVED_TYPE, INHERITED_SIGNED_TYPED_CALL);
	if (!Check(inheritance_registry.RegisterType(unrelated_native), "unrelated native type registration failed") ||
		!Check(inherited_property_owner != nullptr && inherited_property_owner->id == INHERITANCE_BASE_TYPE &&
			overridden_function_owner != nullptr && overridden_function_owner->id == INHERITANCE_DERIVED_TYPE &&
			overridden_signed_function_owner != nullptr && overridden_signed_function_owner->id == INHERITANCE_DERIVED_TYPE,
			"native inherited lookup or derived override resolution was incorrect") ||
		!Check(inheritance_registry.Freeze(), "native inheritance registry freeze failed"))
		return 1;
	wi::scene::Scene inheritance_scene;
	ObjectRuntime inheritance_runtime(inheritance_scene, inheritance_registry);
	native_derived_component = {};
	const ObjectHandle missing_native_component = inheritance_runtime.CreateActor(INHERITANCE_OTHER_TYPE,
		"Missing Native Component");
	if (!Check(!missing_native_component.IsValid() && inheritance_scene.gameplay_actors.GetCount() == 0,
		"actor creation accepted a registered type with no component instance"))
		return 1;
	const ObjectHandle derived_actor = inheritance_runtime.CreateActor(INHERITANCE_DERIVED_TYPE, "Derived Native Actor");
	const wi::ecs::Entity derived_entity = inheritance_runtime.Resolve(derived_actor);
	const wi::ecs::Entity queried_entity = inheritance_scene.Entity_CreateTransform("Queried Native Actor");
	inheritance_scene.gameplay_actors.Create(queried_entity).type_id = INHERITANCE_DERIVED_TYPE;
	float inherited_read = 0;
	float derived_read = 0;
	uint64_t points_result = 0;
	uint64_t signed_points_result = 0;
	uint64_t query_result = 0;
	uint64_t object_result = 0;
	const uint64_t derived_object_value = inheritance_runtime.ObjectValue(derived_actor);
	std::array<ObjectHandle, 1> truncated_query{};
	std::size_t truncated_total = 0;
	std::size_t truncated_written = 0;
	const bool truncated_query_valid = inheritance_runtime.QueryActors(INHERITANCE_BASE_TYPE, truncated_query,
		truncated_total, truncated_written) && truncated_total == 2 && truncated_written == 1 &&
		inheritance_runtime.Resolve(truncated_query[0]) != wi::ecs::INVALID_ENTITY;
	std::array<ObjectHandle, 2> queried_actors{};
	std::size_t query_total = 0;
	std::size_t query_written = 0;
	const bool query_handles_valid = inheritance_runtime.QueryActors(INHERITANCE_BASE_TYPE, queried_actors,
		query_total, query_written) && query_total == 2 && query_written == 2 &&
		((queried_actors[0] == derived_actor && inheritance_runtime.Resolve(queried_actors[1]) == queried_entity) ||
		 (queried_actors[1] == derived_actor && inheritance_runtime.Resolve(queried_actors[0]) == queried_entity));
	const ObjectHandle queried_actor = inheritance_runtime.Resolve(queried_actors[0]) == queried_entity ?
		queried_actors[0] : queried_actors[1];
	std::size_t count_only_total = 0;
	std::size_t count_only_written = 0;
	const bool count_only_valid = inheritance_runtime.QueryActors(INHERITANCE_BASE_TYPE, {},
		count_only_total, count_only_written) && count_only_total == 2 && count_only_written == 0;
	std::size_t unrelated_total = 0;
	std::size_t unrelated_written = 0;
	const bool unrelated_query_valid = inheritance_runtime.QueryActors(INHERITANCE_OTHER_TYPE, {},
		unrelated_total, unrelated_written) && unrelated_total == 0 && unrelated_written == 0;
	const NativeStringAccess test_string_access{nullptr, TestStringValid, TestStringRead, TestStringIntern};
	uint64_t string_result = UINT64_MAX;
	const bool native_string_validation =
		!inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_STRING_ECHO_CALL,
			std::array<uint64_t, 1>{1}, string_result) &&
		!inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_STRING_ECHO_CALL,
			std::array<uint64_t, 1>{3}, string_result, test_string_access) &&
		inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_STRING_ECHO_CALL,
			std::array<uint64_t, 1>{1}, string_result, test_string_access) && string_result == 1 &&
		inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_STRING_ECHO_CALL,
			std::array<uint64_t, 1>{0}, string_result, test_string_access) && string_result == 0 &&
		!inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_INVALID_STRING_RESULT_CALL,
			{}, string_result, test_string_access);
	if (!Check(derived_actor.IsValid() && inheritance_runtime.IsInstanceOf(derived_actor, INHERITANCE_BASE_TYPE) &&
			!inheritance_runtime.IsInstanceOf(derived_actor, INHERITANCE_OTHER_TYPE) &&
		inheritance_registry.GetComponentAs(inheritance_scene, derived_entity, INHERITANCE_DERIVED_TYPE,
			INHERITANCE_BASE_TYPE) == &native_derived_component.base,
		"native component type validation or pointer adjustment failed") ||
		!Check(truncated_query_valid && query_handles_valid && count_only_valid && unrelated_query_valid,
			"native actor queries did not filter types or return validated bounded results") ||
		!Check(inheritance_runtime.WriteFloat(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_VALUE_PROPERTY, 7.25f) &&
			inheritance_runtime.ReadFloat(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_VALUE_PROPERTY, inherited_read) &&
			inherited_read == 7.25f, "native inherited property dispatch failed") ||
		!Check(inheritance_runtime.WriteFloat(derived_actor, DERIVED_VALUE_PROPERTY, 8.5f) &&
			inheritance_runtime.ReadFloat(derived_actor, DERIVED_VALUE_PROPERTY, derived_read) && derived_read == 8.5f,
			"native derived property dispatch failed") ||
		!Check(inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_CALL) &&
			native_derived_component.base.inherited_calls == 0 &&
			native_derived_component.base.overridden_calls == 1,
			"native inherited function override did not dispatch through the derived type") ||
		!Check(!inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_TYPED_CALL) &&
			!inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_TYPED_CALL,
				std::array<uint64_t, 1>{uint64_t(UINT32_MAX) + 1}) &&
			native_derived_component.base.points == 0,
			"typed native calls must reject missing and out-of-range arguments") ||
		!Check(inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_TYPED_CALL,
				std::array<uint64_t, 1>{5}, points_result) && native_derived_component.base.points == 10 &&
			points_result == 10,
			"typed native calls must return values through the derived component adapter") ||
		!Check(inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_SIGNED_TYPED_CALL,
				std::array<uint64_t, 1>{UINT32_MAX - 2}, signed_points_result) &&
			signed_points_result == UINT32_MAX - 2,
			"overloaded native call did not resolve by its stable member ID and signature") ||
		!Check(inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_QUERY_CALL, {}, query_result) &&
			query_result == 2,
			"registered context callback did not query actors through the shared runtime") ||
		!Check(derived_object_value != 0 &&
			inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_OBJECT_ECHO_CALL,
				std::array<uint64_t, 1>{derived_object_value}, object_result) && object_result == derived_object_value &&
			inheritance_runtime.ResolveObjectValue(object_result) == derived_actor,
			"native object arguments and results did not preserve the validated actor handle") ||
		!Check(inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_OBJECT_ECHO_CALL,
				std::array<uint64_t, 1>{0}, object_result) && object_result == 0,
			"native object signatures did not preserve nullable object values") ||
		!Check(!inheritance_runtime.Invoke(derived_actor, INHERITANCE_BASE_TYPE, INHERITED_OBJECT_ECHO_CALL,
				std::array<uint64_t, 1>{UINT64_MAX}, object_result) && object_result == 0,
			"native object argument accepted an invalid runtime token") ||
		!Check(native_string_validation,
			"native string arguments/results were not validated in the host-owned string domain") ||
		!Check(inheritance_runtime.Invoke(derived_actor, INHERITED_BASE_ONLY_CALL) &&
			native_derived_component.base.inherited_calls == 1,
			"native inherited base-only function did not receive an adjusted component pointer") ||
		!Check(inheritance_runtime.Invoke(derived_actor, INHERITED_LEGACY_CALL) &&
			native_derived_component.base.inherited_calls == 2,
			"inherited scene/entity callback compatibility failed") ||
		!Check(!inheritance_runtime.ReadFloat(derived_actor, INHERITANCE_OTHER_TYPE,
			INHERITED_VALUE_PROPERTY, inherited_read), "unrelated native receiver type was accepted"))
		return 1;
	if (!Check(inheritance_runtime.DestroyActor(queried_actor), "queried scene actor could not be destroyed"))
		return 1;
	inheritance_runtime.Start();
	inheritance_runtime.Update(0.25f);
	const bool destroyed_derived_actor = inheritance_runtime.DestroyActor(derived_actor);
	if (!Check(destroyed_derived_actor && native_lifecycle_event_count == 6 &&
		native_lifecycle_events[0] == 1 && native_lifecycle_events[1] == 2 &&
		native_lifecycle_events[2] == 3 && native_lifecycle_events[3] == 4 &&
		native_lifecycle_events[4] == 5 && native_lifecycle_events[5] == 6,
		"native inherited lifecycle order was incorrect"))
		return 1;
	native_lifecycle_event_count = 0;
	const wi::ecs::Entity late_query_entity = inheritance_scene.Entity_CreateTransform("Late Queried Actor");
	inheritance_scene.gameplay_actors.Create(late_query_entity).type_id = INHERITANCE_DERIVED_TYPE;
	std::array<ObjectHandle, 1> late_query_handles{};
	std::size_t late_query_total = 0;
	std::size_t late_query_written = 0;
	const bool late_query_started = inheritance_runtime.QueryActors(INHERITANCE_BASE_TYPE, late_query_handles,
		late_query_total, late_query_written) && late_query_total == 1 && late_query_written == 1 &&
		native_lifecycle_event_count == 2 && native_lifecycle_events[0] == 1 && native_lifecycle_events[1] == 2;
	const bool repeated_query_kept_lifecycle_once = inheritance_runtime.QueryActors(INHERITANCE_BASE_TYPE,
		late_query_handles, late_query_total, late_query_written) && late_query_total == 1 && late_query_written == 1 &&
		native_lifecycle_event_count == 2;
	const bool late_query_destroyed = inheritance_runtime.DestroyActor(late_query_handles[0]) &&
		native_lifecycle_event_count == 4 && native_lifecycle_events[2] == 5 && native_lifecycle_events[3] == 6;
	if (!Check(late_query_started && repeated_query_kept_lifecycle_once && late_query_destroyed,
		"query tracking did not start new actors once and stop them in reverse order"))
		return 1;
	inheritance_runtime.Stop();

	wi::scene::Scene filtered_scene;
	ObjectRuntime filtered_runtime(filtered_scene, inheritance_registry);
	const ObjectHandle transformed_actor = filtered_runtime.CreateActor(INHERITANCE_DERIVED_TYPE,
		"Transformed Filter Actor");
	const wi::ecs::Entity bare_actor_entity = wi::ecs::CreateEntity();
	filtered_scene.gameplay_actors.Create(bare_actor_entity).type_id = INHERITANCE_DERIVED_TYPE;
	const std::array<std::string_view, 1> transform_component{"wi::scene::Scene::transforms"};
	std::array<ObjectHandle, 2> filtered_actors{};
	std::size_t filtered_total = 0;
	std::size_t filtered_written = 0;
	const bool all_of_filter_valid = filtered_runtime.QueryActors(INHERITANCE_BASE_TYPE, transform_component, {},
		filtered_actors, filtered_total, filtered_written) && filtered_total == 1 && filtered_written == 1 &&
		filtered_actors[0] == transformed_actor;
	const bool none_of_filter_valid = filtered_runtime.QueryActors(INHERITANCE_BASE_TYPE, {}, transform_component,
		filtered_actors, filtered_total, filtered_written) && filtered_total == 1 && filtered_written == 1 &&
		filtered_runtime.Resolve(filtered_actors[0]) == bare_actor_entity;
	const std::array<std::string_view, 1> unknown_component{"bitforge.tests.MissingComponent"};
	const bool invalid_filter_rejected = !filtered_runtime.QueryActors(INHERITANCE_BASE_TYPE, unknown_component, {},
		filtered_actors, filtered_total, filtered_written) && filtered_total == 0 && filtered_written == 0 &&
		filtered_actors[0] == ObjectHandle{};
	const std::array<std::string_view, 2> duplicate_components{
		"wi::scene::Scene::transforms", "wi::scene::Scene::transforms"};
	const bool duplicate_filter_rejected = !filtered_runtime.QueryActors(INHERITANCE_BASE_TYPE,
		duplicate_components, {}, filtered_actors, filtered_total, filtered_written) &&
		filtered_total == 0 && filtered_written == 0;
	const bool overlapping_filter_rejected = !filtered_runtime.QueryActors(INHERITANCE_BASE_TYPE,
		transform_component, transform_component, filtered_actors, filtered_total, filtered_written) &&
		filtered_total == 0 && filtered_written == 0;
	std::array<std::string_view, wi::gameplay::MAX_QUERY_COMPONENT_FILTERS + 1> oversized_filter{};
	oversized_filter.fill("wi::scene::Scene::transforms");
	const bool oversized_filter_rejected = !filtered_runtime.QueryActors(INHERITANCE_BASE_TYPE, oversized_filter, {},
		filtered_actors, filtered_total, filtered_written) && filtered_total == 0 && filtered_written == 0;
	if (!Check(transformed_actor.IsValid() && all_of_filter_valid && none_of_filter_valid &&
		invalid_filter_rejected && duplicate_filter_rejected && overlapping_filter_rejected &&
		oversized_filter_rejected,
		"component-filtered gameplay actor queries did not apply registered all-of/none-of predicates safely"))
		return 1;

	const auto transform_only_entity = filtered_scene.Entity_CreateTransform("Transform-only entity");
	const auto object_entity = filtered_scene.Entity_CreateTransform("Non-actor object entity");
	filtered_scene.objects.Create(object_entity);
	const std::array<std::string_view, 1> no_actor_component{"bitforge::scene::Scene::gameplay_actors"};
	const std::array<std::string_view, 2> transform_and_object{
		"wi::scene::Scene::transforms", "wi::scene::Scene::objects"};
	std::array<SceneEntityHandle, 2> entity_results{};
	std::size_t entity_total = 0;
	std::size_t entity_written = 0;
	const bool generic_query = filtered_runtime.QueryEntities(transform_component, no_actor_component,
		entity_results, entity_total, entity_written) && entity_total == 2 && entity_written == 2 &&
		filtered_runtime.ResolveEntity(entity_results[0]) == transform_only_entity &&
		filtered_runtime.ResolveEntity(entity_results[1]) == object_entity;
	std::array<SceneEntityHandle, 1> object_results{};
	const bool generic_all_of = filtered_runtime.QueryEntities(transform_and_object, {},
		object_results, entity_total, entity_written) && entity_total == 1 && entity_written == 1 &&
		filtered_runtime.ResolveEntity(object_results[0]) == object_entity;
	std::array<SceneEntityHandle, 1> truncated_entities{};
	const bool generic_truncation = filtered_runtime.QueryEntities(transform_component, no_actor_component,
		truncated_entities, entity_total, entity_written) && entity_total == 2 && entity_written == 1 &&
		filtered_runtime.ResolveEntity(truncated_entities[0]) == transform_only_entity;
	const bool generic_count_only = filtered_runtime.QueryEntities({}, {}, {}, entity_total, entity_written) &&
		entity_total == 4 && entity_written == 0;
	ObjectRuntime alternate_entity_runtime(filtered_scene, inheritance_registry);
	const bool generic_cross_runtime_rejected =
		alternate_entity_runtime.ResolveEntity(entity_results[0]) == wi::ecs::INVALID_ENTITY;
	const auto removed_entity_handle = filtered_runtime.TrackEntity(object_entity);
	filtered_scene.Entity_Remove(object_entity, false);
	const bool generic_removal_invalidated = removed_entity_handle.IsValid() &&
		filtered_runtime.ResolveEntity(removed_entity_handle) == wi::ecs::INVALID_ENTITY;
	const std::array<std::string_view, 1> unknown_entity_component{"bitforge.tests.MissingComponent"};
	const bool generic_unknown_rejected = !filtered_runtime.QueryEntities(unknown_entity_component, {},
		entity_results, entity_total, entity_written) && entity_total == 0 && entity_written == 0 &&
		!entity_results[0].IsValid();
	const std::array<std::string_view, 2> duplicate_entity_filters{
		"wi::scene::Scene::transforms", "wi::scene::Scene::transforms"};
	const bool generic_duplicate_rejected = !filtered_runtime.QueryEntities(duplicate_entity_filters, {},
		entity_results, entity_total, entity_written) && entity_total == 0 && entity_written == 0;
	std::array<std::string_view, wi::gameplay::MAX_QUERY_COMPONENT_FILTERS + 1> oversized_entity_filters{};
	oversized_entity_filters.fill("wi::scene::Scene::transforms");
	const bool generic_oversized_rejected = !filtered_runtime.QueryEntities(oversized_entity_filters, {},
		entity_results, entity_total, entity_written) && entity_total == 0 && entity_written == 0;
	if (!Check(generic_query && generic_all_of && generic_truncation && generic_count_only &&
		generic_cross_runtime_rejected && generic_removal_invalidated && generic_unknown_rejected &&
		generic_duplicate_rejected && generic_oversized_rejected,
		"runtime-scoped queries did not enumerate, filter, or invalidate general scene entities"))
		return 1;

	TypeRegistry registry;
	if (!Check(RegisterExampleActorType(registry), "example actor registration failed") ||
		!Check(registry.HasModule(ACTOR_COMPONENT_MODULE), "built-in actor module was not registered"))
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
		uint64_t worker_payload = 0;
		std::size_t query_total = 0;
		std::size_t query_written = 0;
		std::array<SceneEntityHandle, 1> worker_entities{};
		off_thread_rejected = !runtime.IsOwnerThread() &&
			runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Worker Actor") == ObjectHandle{} &&
			!runtime.QueryActors(ACTOR_COMPONENT_TYPE, {}, query_total, query_written) &&
			query_total == 0 && query_written == 0 &&
			!runtime.QueryEntities({}, {}, worker_entities, query_total, query_written) &&
			query_total == 0 && query_written == 0 && !worker_entities[0].IsValid() &&
			runtime.TrackEntity(scene.transforms.GetEntity(0)) == SceneEntityHandle{} &&
			runtime.Resolve(actor) == wi::ecs::INVALID_ENTITY &&
			!runtime.ReadFloat(actor, ACTOR_MOVE_SPEED_PROPERTY, worker_value) &&
			!runtime.WriteFloat(actor, ACTOR_MOVE_SPEED_PROPERTY, 8.0f) &&
			!runtime.ReadProperty(actor, ACTOR_HEALTH_PROPERTY, PropertyType::I32, worker_payload) &&
			!runtime.WriteProperty(actor, ACTOR_HEALTH_PROPERTY, PropertyType::I32, 4) &&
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
	uint64_t health = 0;
	uint64_t enabled = 0;
	if (!Check(runtime.ReadProperty(actor, ACTOR_HEALTH_PROPERTY, PropertyType::I32, health) &&
		std::bit_cast<int32_t>(static_cast<uint32_t>(health)) == 100, "default i32 property read failed") ||
		!Check(runtime.ReadProperty(actor, ACTOR_ENABLED_PROPERTY, PropertyType::Bool, enabled) && enabled == 1,
			"default bool property read failed") ||
		!Check(runtime.WriteProperty(actor, ACTOR_HEALTH_PROPERTY, PropertyType::I32,
			std::bit_cast<uint32_t>(int32_t{-35})), "i32 property write failed") ||
		!Check(runtime.ReadProperty(actor, ACTOR_HEALTH_PROPERTY, PropertyType::I32, health) &&
			std::bit_cast<int32_t>(static_cast<uint32_t>(health)) == -35, "written i32 property read failed") ||
		!Check(!runtime.ReadProperty(actor, ACTOR_HEALTH_PROPERTY, PropertyType::U32, health) &&
			!runtime.WriteProperty(actor, ACTOR_HEALTH_PROPERTY, PropertyType::U32, 4),
			"reflected property accepted a mismatched scalar type") ||
		!Check(!runtime.WriteProperty(actor, ACTOR_ENABLED_PROPERTY, PropertyType::Bool, 2),
			"reflected bool property accepted a non-canonical payload") ||
		!Check(runtime.WriteProperty(actor, ACTOR_ENABLED_PROPERTY, PropertyType::Bool, 0) &&
			runtime.ReadProperty(actor, ACTOR_ENABLED_PROPERTY, PropertyType::Bool, enabled) && enabled == 0,
			"bool property write failed") ||
		!Check(runtime.WriteProperty(actor, ACTOR_SCORE_PROPERTY, PropertyType::U32, UINT32_MAX) &&
			runtime.ReadProperty(actor, ACTOR_SCORE_PROPERTY, PropertyType::U32, health) && health == UINT32_MAX,
			"u32 property did not preserve its full range") ||
		!Check(runtime.WriteProperty(actor, ACTOR_MULTIPLIER_PROPERTY, PropertyType::F64,
			std::bit_cast<uint64_t>(-0.0)) &&
			runtime.ReadProperty(actor, ACTOR_MULTIPLIER_PROPERTY, PropertyType::F64, health) &&
			health == std::bit_cast<uint64_t>(-0.0), "f64 property did not preserve signed zero") ||
		!Check(runtime.WriteProperty(actor, ACTOR_LIFETIME_TICKS_PROPERTY, PropertyType::I64,
			std::bit_cast<uint64_t>(INT64_MIN)) &&
			runtime.ReadProperty(actor, ACTOR_LIFETIME_TICKS_PROPERTY, PropertyType::I64, health) &&
			health == std::bit_cast<uint64_t>(INT64_MIN), "i64 property did not preserve its minimum") ||
		!Check(runtime.WriteProperty(actor, ACTOR_FLAGS_PROPERTY, PropertyType::U64, UINT64_MAX) &&
			runtime.ReadProperty(actor, ACTOR_FLAGS_PROPERTY, PropertyType::U64, health) && health == UINT64_MAX,
			"u64 property did not preserve its maximum") ||
		!Check(!runtime.WriteProperty(actor, ACTOR_MULTIPLIER_PROPERTY, PropertyType::F64,
			std::bit_cast<uint64_t>(std::numeric_limits<double>::infinity())),
			"f64 property accepted a non-finite value"))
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
	scene.gameplay_actors.GetComponent(serialized_source)->health = -17;
	scene.gameplay_actors.GetComponent(serialized_source)->enabled = false;
	scene.gameplay_actors.GetComponent(serialized_source)->score = UINT32_MAX;
	scene.gameplay_actors.GetComponent(serialized_source)->multiplier = -0.0;
	scene.gameplay_actors.GetComponent(serialized_source)->lifetime_ticks = INT64_MIN;
	scene.gameplay_actors.GetComponent(serialized_source)->flags = UINT64_MAX;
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
	const auto* loaded_source_component = loaded_scene.gameplay_actors.GetComponent(loaded_reference_source);
	if (!Check(loaded_scene.gameplay_actors.GetCount() == 2, "gameplay components were not serialized") ||
		!Check(loaded_scene.gameplay_actors[0].type_id == ACTOR_COMPONENT_TYPE, "serialized type ID changed") ||
		!Check(loaded_scene.gameplay_actors[0].move_speed == 1.0f, "serialized component property changed") ||
		!Check(loaded_source_component != nullptr && loaded_source_component->health == -17 &&
			!loaded_source_component->enabled && loaded_source_component->score == UINT32_MAX &&
			std::bit_cast<uint64_t>(loaded_source_component->multiplier) ==
				std::bit_cast<uint64_t>(-0.0) &&
			loaded_source_component->lifetime_ticks == INT64_MIN && loaded_source_component->flags == UINT64_MAX,
			"typed native properties were not preserved by scene serialization") ||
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
	wi::Archive legacy_actor_archive;
	wi::ecs::EntitySerializer legacy_actor_writer;
	legacy_actor_writer.version = 1;
	ActorComponent legacy_actor;
	legacy_actor.type_id = ACTOR_COMPONENT_TYPE;
	legacy_actor.move_speed = 3.0f;
	legacy_actor.health = -10;
	legacy_actor.enabled = false;
	legacy_actor.Serialize(legacy_actor_archive, legacy_actor_writer);
	legacy_actor_archive.SetReadModeAndResetPos(true);
	wi::ecs::EntitySerializer legacy_actor_reader;
	legacy_actor_reader.version = 1;
	ActorComponent migrated_actor;
	migrated_actor.Serialize(legacy_actor_archive, legacy_actor_reader);
	if (!Check(migrated_actor.type_id == ACTOR_COMPONENT_TYPE && migrated_actor.move_speed == 3.0f &&
		migrated_actor.health == 100 && migrated_actor.enabled,
		"version-one actor components migrate typed properties to defaults"))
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
