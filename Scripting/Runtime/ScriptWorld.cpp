#include "ScriptWorld.h"

#include "EngineBinding.h"
#include "wiScene.h"

#include <bit>
#include <utility>
#include <vector>

namespace bitforge::scripting
{
	namespace
	{
		bool InitializeActorScriptVariable(void* context, Id member, ValueType type, Scalar value) noexcept
		{
			auto* component = static_cast<wi::gameplay::ActorScriptComponent*>(context);
			if (component == nullptr)
				return false;
			wi::gameplay::ActorScriptComponent::VariableType component_type;
			switch (type)
			{
			case ValueType::Bool: component_type = wi::gameplay::ActorScriptComponent::VariableType::Bool; break;
			case ValueType::I32: component_type = wi::gameplay::ActorScriptComponent::VariableType::I32; break;
			case ValueType::F32: component_type = wi::gameplay::ActorScriptComponent::VariableType::F32; break;
			default: return false;
			}
			const uint64_t payload = type == ValueType::Bool ? static_cast<uint64_t>(value) :
				static_cast<uint64_t>(std::bit_cast<uint32_t>(value));
			return component->InitializeVariable(member, component_type, payload);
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
				VariableInitializer initializer{&initialized, InitializeActorScriptVariable};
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

	void ScriptWorld::Stop()
	{
		if (!running)
			return;
		running = false;
		while (started)
		{
			const auto& entry = entries[--started];
			Run(entry.actor, entry.asset, entry.stop);
		}
		objects->Stop();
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
		ActorBinding receiver{*objects, actor, registry, script, asset};
		const auto result = backend.invoke(backend.context, {asset, graph}, receiver.Host());
		if (failure.fault == Fault::None && result.fault != Fault::None)
			failure = result;
		return result.fault == Fault::None;
	}
}
