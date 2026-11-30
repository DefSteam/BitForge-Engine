#include "ScriptWorld.h"

#include "EngineBinding.h"
#include "wiScene.h"

namespace bitforge::scripting
{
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
			entries.push_back({actor, script});
		}

		objects = std::move(runtime);
		backend = implementation;
		running = true;
		objects->Start();
		for (const auto& entry : entries)
		{
			if (!Run(entry.actor, entry.script.asset, entry.script.start))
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
			if (!Run(entry.actor, entry.script.asset, entry.script.update))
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
			Run(entry.actor, entry.script.asset, entry.script.stop);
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
		ActorBinding receiver{*objects, actor, registry};
		const auto result = backend.invoke(backend.context, {asset, graph}, receiver.Host());
		if (failure.fault == Fault::None && result.fault != Fault::None)
			failure = result;
		return result.fault == Fault::None;
	}
}
