#include "ScriptWorld.h"
#include "ScriptObjectStorage.h"
#include "StringStorage.h"
#include "StructStorage.h"

#include "EngineBinding.h"
#include "wiScene.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace bitforge::scripting
{
	bool ScriptWorld::InitializeActorScriptVariable(void* context, Id member, ValueType type, Scalar value) noexcept
	{
		auto* component = static_cast<wi::gameplay::ActorScriptComponent*>(context);
		if (component == nullptr)
			return false;
		const auto component_type = StoredScriptType(type);
		if (!component_type || !ValidScalar(type, value))
			return false;
		if (type == ValueType::Object)
			return component->InitializeObject(member, wi::ecs::INVALID_ENTITY);
		if (type == ValueType::StrongObject)
			return component->InitializeStrongObject(member);
		const auto payload = ToStoredScriptValue(type, value);
		return component->InitializeVariable(member, *component_type, payload);
	}

	bool ScriptWorld::InitializeActorScriptString(void* context, Id member, std::string_view value) noexcept
	{
		using Component = wi::gameplay::ActorScriptComponent;
		static_assert(Component::MaxStringBytes == MaxScriptStringBytes);
		auto* component = static_cast<Component*>(context);
		if (component == nullptr || value.size() > Component::MaxStringBytes)
			return false;
		try
		{
			return component->InitializeString(member, std::string(value));
		}
		catch (...)
		{
			return false;
		}
	}

	bool ScriptWorld::InitializeActorScriptEnum(void* context, Id member, Id type, Id initial,
		std::span<const Id> cases) noexcept
	{
		using Component = wi::gameplay::ActorScriptComponent;
		auto* component = static_cast<Component*>(context);
		if (!component || type == 0 || type >= EnumTypeBit || !std::ranges::binary_search(cases, initial))
			return false;
		try
		{
			Id stored = 0;
			return component->InitializeEnum(member, type, initial) && component->ReadEnum(member, type, stored) &&
				std::ranges::binary_search(cases, stored);
		}
		catch (...)
		{
			return false;
		}
	}

	bool ScriptWorld::InitializeActorScriptStruct(void* context, Id member, Id type, StructSchema schema) noexcept
	{
		using Component = wi::gameplay::ActorScriptComponent;
		auto* component = static_cast<Component*>(context);
		if (!component || type == 0 || type >= StructTypeBit || !schema.layout)
			return false;
		try
		{
			std::span<const Component::StructField> stored;
			Id invalid_field = 0;
			if (component->ReadStruct(member, type, stored))
				return StoredStructMatches(stored, StructType(type), schema, invalid_field);
			auto budget = MaxExpandedStructFields;
			Component::StructField root;
			return StoreStructDefault({member, StructType(type), 0}, schema, {}, root, budget, 0) &&
				component->InitializeStruct(member, type, std::move(root.fields));
		}
		catch (...)
		{
			return false;
		}
	}

	ScriptWorld::ScriptWorld(wi::scene::Scene& scene, const wi::gameplay::TypeRegistry& registry)
		: scene(scene), registry(registry)
	{
	}

	ScriptWorld::~ScriptWorld()
	{
		Stop();
	}

	bool ScriptWorld::Start(LifecycleBackend implementation)
	{
		if (running)
			return false;

		failure = {};
		entries.clear();
		auto runtime = std::make_unique<wi::gameplay::ObjectRuntime>(scene, registry);
		auto& scripts = scene.actor_scripts;
		entries.reserve(scripts.GetCount());
		for (std::size_t i = 0; i < scripts.GetCount(); ++i)
		{
			const auto& script = scripts[i];
			if (script.asset == 0 || !(script.start || script.update || script.stop) ||
				!implementation.contains || !implementation.invoke)
			{
				failure = {Fault::InvalidEntry, 0, {{script.asset, 0}, 0, 0}};
				return false;
			}

			for (const auto graph : {script.start, script.update, script.stop})
			{
				if (graph && !implementation.contains(implementation.context, {script.asset, graph}))
				{
					failure = {Fault::InvalidEntry, 0, {{script.asset, graph}, 0, 0}};
					return false;
				}
			}

			const auto actor = runtime->TrackActor(scripts.GetEntity(i));
			if (!actor)
			{
				failure = {Fault::Native, 0, {{script.asset, 0}, 0, 0}};
				return false;
			}
			const auto required_native_type = implementation.native_base_type ?
				implementation.native_base_type(implementation.context, script.asset) : 0;
			if (required_native_type != 0 && !runtime->IsInstanceOf(actor, required_native_type))
			{
				failure = {Fault::Native, 0, {{script.asset, 0}, 0, 0}};
				return false;
			}
			entries.push_back({actor, script.asset, script.start, script.update, script.stop});
		}

		if (implementation.initialize)
		{
			std::vector<std::pair<wi::ecs::Entity, wi::gameplay::ActorScriptComponent>> prepared;
			prepared.reserve(entries.size());
			for (const auto& entry : entries)
			{
				const auto entity = runtime->Resolve(entry.actor);
				auto* current = scene.actor_scripts.GetComponent(entity);
				if (entity == wi::ecs::INVALID_ENTITY || current == nullptr || current->asset != entry.asset)
				{
					failure = {Fault::Runtime, 0, {{entry.asset, 0}, 0, 0}};
					return false;
				}
				auto initialized = *current;
				VariableInitializer initializer{&initialized, InitializeActorScriptVariable,
					InitializeActorScriptString, InitializeActorScriptEnum, InitializeActorScriptStruct};
				if (!implementation.initialize(implementation.context, entry.asset, initializer))
				{
					failure = {Fault::Runtime, 0, {{entry.asset, 0}, 0, 0}};
					return false;
				}
				prepared.emplace_back(entity, std::move(initialized));
			}
			for (auto& [entity, initialized] : prepared)
				*scene.actor_scripts.GetComponent(entity) = std::move(initialized);
		}

		objects = std::move(runtime);
		backend = implementation;
		running = true;
		if (!RefreshPersistentStrongFields())
		{
			failure = {Fault::Runtime, 0, {}};
			Stop();
			return false;
		}
		objects->Start();
		for (const auto& entry : entries)
		{
			if (!Run(entry.actor, entry.asset, entry.start))
			{
				Stop();
				return false;
			}
			++started;
		}
		return true;
	}

	bool ScriptWorld::Update(float delta_seconds)
	{
		if (!running)
			return false;
		if (!RefreshPersistentStrongFields())
		{
			failure = {Fault::Runtime, 0, {}};
			Stop();
			return false;
		}
		objects->Update(delta_seconds);
		for (const auto& entry : entries)
		{
			if (!Run(entry.actor, entry.asset, entry.update))
			{
				Stop();
				return false;
			}
		}
		return true;
	}

	ScriptWorld::StopHandlerId ScriptWorld::AddStopHandler(void* context, StopHandler handler)
	{
		if (!running || !objects || !objects->IsOwnerThread() || !context || !handler ||
			next_stop_handler_id == 0 || next_stop_handler_id == UINT64_MAX)
			return 0;
		const auto id = next_stop_handler_id++;
		stop_handlers.push_back({id, context, handler});
		return id;
	}

	bool ScriptWorld::RemoveStopHandler(StopHandlerId id) noexcept
	{
		if (!running || !objects || !objects->IsOwnerThread() || id == 0)
			return false;
		const auto found = std::ranges::find(stop_handlers, id, &RegisteredStopHandler::id);
		if (found == stop_handlers.end())
			return false;
		stop_handlers.erase(found);
		return true;
	}

	void ScriptWorld::Stop()
	{
		if (!running)
			return;
		running = false;
		auto handlers = std::move(stop_handlers);
		stop_handlers.clear();
		for (const auto& registered : handlers)
			registered.handler(registered.context);
		while (started)
		{
			const auto& entry = entries[--started];
			Run(entry.actor, entry.asset, entry.stop);
		}
		objects->Stop();
		RefreshPersistentStrongFields();
		for (const auto& [key, reference] : persistent_strong_fields)
		{
			(void)key;
			for (const auto& target : reference)
				objects->PreserveManagedActorInScene(target);
		}
		persistent_strong_fields.clear();
		objects.reset();
		entries.clear();
		backend = {};
	}

	bool ScriptWorld::Run(wi::gameplay::ObjectHandle actor, Id asset, Id graph)
	{
		if (!graph || objects->Resolve(actor) == wi::ecs::INVALID_ENTITY)
			return true;
		auto* script = scene.actor_scripts.GetComponent(objects->Resolve(actor));
		if (script == nullptr || script->asset != asset)
		{
			if (failure.fault == Fault::None)
				failure = {Fault::Native, 0, {{asset, graph}, 0, 0}};
			return false;
		}
		StringStorage strings;
		StructStorage structs;
		StrongObjectStorage strong_objects(*objects);
		ActorBinding receiver{*objects, actor, registry, script, asset, strings.Access(), structs.Access(strong_objects.Access()),
			MakeObjectAccess(*objects)};
		receiver.strong_objects = strong_objects.Access();
		receiver.variable_binding_context = backend.context;
		receiver.accepts_variable_binding = backend.accepts_variable_binding;
		receiver.required_native_type = backend.native_base_type ? backend.native_base_type(backend.context, asset) : 0;
		if (receiver.required_native_type != 0 && !objects->IsInstanceOf(actor, receiver.required_native_type))
		{
			if (failure.fault == Fault::None)
				failure = {Fault::Native, 0, {{asset, graph}, 0, 0}};
			return false;
		}
		const auto result = backend.invoke(backend.context, {asset, graph}, receiver.Host());
		if (failure.fault == Fault::None && result.fault != Fault::None)
			failure = result;
		const bool roots_valid = RefreshPersistentStrongFields();
		if (!roots_valid && failure.fault == Fault::None)
			failure = {Fault::Runtime, 0, {{asset, graph}, 0, 0}};
		return result.fault == Fault::None && roots_valid;
	}

	bool ScriptWorld::RefreshPersistentStrongFields()
	{
		if (!objects || !objects->IsOwnerThread())
			return false;
		try
		{
			std::map<std::pair<wi::ecs::Entity, Id>, std::vector<wi::gameplay::StrongObjectRef>> next;
			const auto& scripts = scene.actor_scripts;
			for (std::size_t index = 0; index < scripts.GetCount(); ++index)
			{
				const auto owner = scripts.GetEntity(index);
				const auto& script = scripts[index];
				for (const auto& variable : script.variables)
				{
					std::vector<wi::gameplay::StrongObjectRef> references;
					const auto retain = [&](wi::ecs::Entity target) {
						if (target == wi::ecs::INVALID_ENTITY)
							return true;
						auto reference = objects->TrackManagedActor(target);
						if (!reference.IsValid())
							return false;
						references.push_back(std::move(reference));
						return true;
					};
					const auto visit_fields = [&](auto&& self,
						std::span<const wi::gameplay::ActorScriptComponent::StructField> fields) -> bool {
						using Stored = wi::gameplay::ActorScriptComponent::VariableType;
						for (const auto& field : fields)
						{
							if (field.type == Stored::StrongObject && !retain(field.value))
								return false;
							if (field.type == Stored::Struct && !self(self, field.fields))
								return false;
						}
						return true;
					};
					using Stored = wi::gameplay::ActorScriptComponent::VariableType;
					if (variable.type == Stored::StrongObject)
					{
						wi::ecs::Entity target = wi::ecs::INVALID_ENTITY;
						if (!script.ReadStrongObject(variable.id, target) || !retain(target))
							return false;
					}
					else if (variable.type == Stored::Struct && !visit_fields(visit_fields, variable.fields))
						return false;
					if (!references.empty() && !next.emplace(std::pair{owner, variable.id}, std::move(references)).second)
						return false;
				}
			}
			persistent_strong_fields.swap(next);
			return true;
		}
		catch (...)
		{
			return false;
		}
	}
}
