#pragma once

#include "Execution.h"
#include "wiGameplay.h"

#include <memory>
#include <map>

namespace bitforge::scripting
{
	class ScriptWorld
	{
	public:
		ScriptWorld(wi::scene::Scene& scene, const wi::gameplay::TypeRegistry& registry);
		~ScriptWorld();
		ScriptWorld(const ScriptWorld&) = delete;
		ScriptWorld& operator=(const ScriptWorld&) = delete;

		// Start snapshots bindings from the scene before any lifecycle callback.
		// Runtime edits to attachments take effect at the next start. Engine
		// and backend owners must outlive the running world.
		bool Start(LifecycleBackend backend);
		// Borrowed owner-thread access for engine hosts that create or resolve actors
		// in this play world. The pointer is null before Start and after Stop.
		wi::gameplay::ObjectRuntime* Objects() noexcept { return objects.get(); }
		bool Update(float delta_seconds);
		void Stop();
		bool Running() const noexcept { return running; }
		const RunResult& FaultResult() const noexcept { return failure; }

	private:
		friend class DebugSession;
		static bool InitializeActorScriptVariable(void* context, Id member, ValueType type, Scalar value) noexcept;
		static bool InitializeActorScriptString(void* context, Id member, std::string_view value) noexcept;
		static bool InitializeActorScriptEnum(void* context, Id member, Id type, Id initial, std::span<const Id> cases) noexcept;
		static bool InitializeActorScriptStruct(void* context, Id member, Id type,
			StructSchema schema) noexcept;
		struct Entry
		{
			wi::gameplay::ObjectHandle actor;
			Id asset = 0;
			Id start = 0;
			Id update = 0;
			Id stop = 0;
		};

		bool Run(wi::gameplay::ObjectHandle actor, Id asset, Id graph);
		bool RefreshPersistentStrongFields();

		wi::scene::Scene& scene;
		const wi::gameplay::TypeRegistry& registry;
		std::unique_ptr<wi::gameplay::ObjectRuntime> objects;
		std::map<std::pair<wi::ecs::Entity, Id>, std::vector<wi::gameplay::StrongObjectRef>> persistent_strong_fields;
		LifecycleBackend backend;
		std::vector<Entry> entries;
		std::size_t started = 0;
		bool running = false;
		RunResult failure;
	};
}
