#include "wiGameplay.h"

#include "wiScene.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>

namespace wi::gameplay
{
	namespace
	{
		bool ValidScriptVariableValue(ActorScriptComponent::VariableType type, uint64_t value)
		{
			if (static_cast<uint8_t>(type) > static_cast<uint8_t>(ActorScriptComponent::VariableType::U64))
				return false;
			if (type == ActorScriptComponent::VariableType::Bool)
				return value <= 1;
			return type == ActorScriptComponent::VariableType::F64 ||
				type == ActorScriptComponent::VariableType::I64 || type == ActorScriptComponent::VariableType::U64 ||
				value <= std::numeric_limits<uint32_t>::max();
		}
	}

	void ActorComponent::Serialize(wi::Archive& archive, wi::ecs::EntitySerializer&)
	{
		if (archive.IsReadMode())
		{
			archive >> type_id;
			archive >> move_speed;
		}
		else
		{
			archive << type_id;
			archive << move_speed;
		}
	}

	bool ActorScriptComponent::InitializeVariable(uint64_t id, VariableType type, uint64_t value)
	{
		if (id == 0 || !ValidScriptVariableValue(type, value))
			return false;
		const auto it = std::lower_bound(variables.begin(), variables.end(), id,
			[](const Variable& variable, uint64_t key) { return variable.id < key; });
		if (it != variables.end() && it->id == id)
			return it->type == type && ValidScriptVariableValue(it->type, it->value) &&
				(it + 1 == variables.end() || (it + 1)->id != id);
		variables.insert(it, {id, type, value});
		return true;
	}

	bool ActorScriptComponent::ReadVariable(uint64_t id, VariableType type, uint64_t& value) const
	{
		if (id == 0 || !ValidScriptVariableValue(type, 0))
			return false;
		const auto it = std::lower_bound(variables.begin(), variables.end(), id,
			[](const Variable& variable, uint64_t key) { return variable.id < key; });
		if (it == variables.end() || it->id != id || it->type != type ||
			!ValidScriptVariableValue(it->type, it->value) ||
			(it + 1 != variables.end() && (it + 1)->id == id))
			return false;
		value = it->value;
		return true;
	}

	bool ActorScriptComponent::WriteVariable(uint64_t id, VariableType type, uint64_t value)
	{
		if (id == 0 || !ValidScriptVariableValue(type, value))
			return false;
		const auto it = std::lower_bound(variables.begin(), variables.end(), id,
			[](const Variable& variable, uint64_t key) { return variable.id < key; });
		if (it == variables.end() || it->id != id || it->type != type ||
			!ValidScriptVariableValue(it->type, it->value) ||
			(it + 1 != variables.end() && (it + 1)->id == id))
			return false;
		it->value = value;
		return true;
	}

	void ActorScriptComponent::Serialize(wi::Archive& archive, wi::ecs::EntitySerializer& serializer)
	{
		if (archive.IsReadMode())
		{
			archive >> asset >> start >> update >> stop;
			variables.clear();
			if (serializer.GetVersion() >= 2)
			{
				size_t count = 0;
				archive >> count;
				variables.resize(count);
				for (auto& variable : variables)
				{
					uint8_t type = 0;
					archive >> variable.id >> type >> variable.value;
					variable.type = static_cast<VariableType>(type);
				}
				std::sort(variables.begin(), variables.end(),
					[](const Variable& left, const Variable& right) { return left.id < right.id; });
			}
		}
		else
		{
			archive << asset << start << update << stop;
			if (serializer.GetVersion() >= 2)
			{
				archive << variables.size();
				for (const auto& variable : variables)
				{
					archive << variable.id << static_cast<uint8_t>(variable.type) << variable.value;
				}
			}
		}
	}

	bool TypeRegistry::RegisterType(TypeDescriptor descriptor)
	{
		if (frozen || descriptor.id == 0 || descriptor.name.empty() || descriptor.get_component == nullptr
			|| !descriptor.properties.empty() || !descriptor.functions.empty())
			return false;
		for (const auto& entry : types)
		{
			if (entry.second.name == descriptor.name)
				return false;
		}
		return types.emplace(descriptor.id, std::move(descriptor)).second;
	}

	bool TypeRegistry::RegisterProperty(TypeId type, PropertyDescriptor descriptor)
	{
		if (frozen || descriptor.id == 0 || descriptor.name.empty() || descriptor.type != PropertyType::Float
			|| descriptor.read_float == nullptr || descriptor.write_float == nullptr)
			return false;

		auto it = types.find(type);
		if (it == types.end())
			return false;

		for (const auto& property : it->second.properties)
		{
			if (property.id == descriptor.id || property.name == descriptor.name)
				return false;
		}
		it->second.properties.push_back(std::move(descriptor));
		return true;
	}

	bool TypeRegistry::RegisterFunction(TypeId type, FunctionDescriptor descriptor)
	{
		if (frozen || descriptor.id == 0 || descriptor.name.empty() || descriptor.invoke == nullptr)
			return false;

		auto it = types.find(type);
		if (it == types.end())
			return false;

		for (const auto& function : it->second.functions)
		{
			if (function.id == descriptor.id || function.name == descriptor.name)
				return false;
		}
		it->second.functions.push_back(std::move(descriptor));
		return true;
	}

	bool TypeRegistry::Freeze()
	{
		if (frozen)
			return false;
		frozen = true;
		return true;
	}

	const TypeDescriptor* TypeRegistry::FindType(TypeId type) const
	{
		auto it = types.find(type);
		return it == types.end() ? nullptr : &it->second;
	}

	const PropertyDescriptor* TypeRegistry::FindProperty(TypeId type, MemberId property) const
	{
		const TypeDescriptor* descriptor = FindType(type);
		if (descriptor == nullptr)
			return nullptr;
		for (const PropertyDescriptor& candidate : descriptor->properties)
		{
			if (candidate.id == property)
				return &candidate;
		}
		return nullptr;
	}

	const FunctionDescriptor* TypeRegistry::FindFunction(TypeId type, MemberId function) const
	{
		const TypeDescriptor* descriptor = FindType(type);
		if (descriptor == nullptr)
			return nullptr;
		for (const FunctionDescriptor& candidate : descriptor->functions)
		{
			if (candidate.id == function)
				return &candidate;
		}
		return nullptr;
	}

	ObjectRuntime::ObjectRuntime(wi::scene::Scene& scene_in, const TypeRegistry& registry_in)
		: scene(&scene_in), registry(&registry_in)
	{
		static std::atomic<uint64_t> next_runtime_id{ 1 };
		if (registry_in.IsFrozen())
		{
			runtime_id = next_runtime_id.fetch_add(1, std::memory_order_relaxed);
			if (runtime_id == 0)
				runtime_id = next_runtime_id.fetch_add(1, std::memory_order_relaxed);
		}
	}

	ObjectRuntime::~ObjectRuntime()
	{
		Stop();
	}

	bool ObjectRuntime::Matches(ObjectHandle handle) const
	{
		return handle.IsValid() && handle.runtime == runtime_id && handle.index < slots.size()
			&& slots[handle.index].active && slots[handle.index].generation == handle.generation;
	}

	wi::ecs::Entity ObjectRuntime::Resolve(ObjectHandle handle) const
	{
		if (!Matches(handle) || scene == nullptr)
			return wi::ecs::INVALID_ENTITY;

		const Slot& slot = slots[handle.index];
		const ActorComponent* component = scene->gameplay_actors.GetComponent(slot.entity);
		if (component == nullptr || component->type_id != slot.type)
			return wi::ecs::INVALID_ENTITY;
		return slot.entity;
	}

	ObjectHandle ObjectRuntime::CreateActor(TypeId type, const std::string& name)
	{
		if (scene == nullptr || registry == nullptr || runtime_id == 0)
			return {};
		if (registry->FindType(type) == nullptr)
			return {};
		const wi::ecs::Entity entity = scene->Entity_CreateTransform(name);
		scene->gameplay_actors.Create(entity).type_id = type;

		const auto handle = TrackActor(entity);
		if (!handle)
			scene->Entity_Remove(entity);
		return handle;
	}

	ObjectHandle ObjectRuntime::TrackActor(wi::ecs::Entity entity)
	{
		if (scene == nullptr || registry == nullptr || runtime_id == 0)
			return {};

		const auto previous = tracked_entities.find(entity);
		if (previous != tracked_entities.end())
		{
			const uint32_t index = previous->second;
			const ObjectHandle handle{index, slots[index].generation, runtime_id};
			if (Resolve(handle) != wi::ecs::INVALID_ENTITY)
				return handle;
			Invalidate(index);
		}

		const ActorComponent* component = scene->gameplay_actors.GetComponent(entity);
		if (component == nullptr)
			return {};
		const TypeId type = component->type_id;
		const TypeDescriptor* descriptor = registry->FindType(type);
		if (descriptor == nullptr)
			return {};

		uint32_t index;
		if (free_slots.empty())
		{
			if (slots.size() >= std::numeric_limits<uint32_t>::max())
				return {};
			index = static_cast<uint32_t>(slots.size());
			slots.emplace_back();
		}
		else
		{
			index = free_slots.back();
			free_slots.pop_back();
		}

		tracked_entities.emplace(entity, index);
		Slot& slot = slots[index];
		slot.entity = entity;
		slot.type = type;
		slot.active = true;
		slot.started = false;
		const ObjectHandle handle{ index, slot.generation, runtime_id };

		if (started)
		{
			if (descriptor->lifecycle.start != nullptr)
				descriptor->lifecycle.start(*scene, entity);
			slots[index].started = true;
		}
		return handle;
	}

	void ObjectRuntime::Invalidate(uint32_t index)
	{
		Slot& slot = slots[index];
		tracked_entities.erase(slot.entity);
		slot.entity = wi::ecs::INVALID_ENTITY;
		slot.type = 0;
		slot.active = false;
		slot.started = false;
		++slot.generation;
		if (slot.generation == 0)
			++slot.generation;
		free_slots.push_back(index);
	}

	bool ObjectRuntime::DestroyActor(ObjectHandle handle)
	{
		if (!Matches(handle))
			return false;
		const wi::ecs::Entity entity = Resolve(handle);
		if (entity == wi::ecs::INVALID_ENTITY)
		{
			Invalidate(handle.index);
			return false;
		}

		Slot& slot = slots[handle.index];
		const TypeDescriptor* descriptor = registry->FindType(slot.type);
		if (slot.started && descriptor != nullptr && descriptor->lifecycle.stop != nullptr)
			descriptor->lifecycle.stop(*scene, entity);

		scene->Entity_Remove(entity);
		Invalidate(handle.index);
		return true;
	}

	bool ObjectRuntime::ReadFloat(ObjectHandle handle, MemberId property, float& value) const
	{
		return ReadFloat(handle, 0, property, value);
	}

	bool ObjectRuntime::ReadFloat(ObjectHandle handle, TypeId expected_type, MemberId property, float& value) const
	{
		const wi::ecs::Entity entity = Resolve(handle);
		if (entity == wi::ecs::INVALID_ENTITY)
			return false;
		const ActorComponent* actor = scene->gameplay_actors.GetComponent(entity);
		if (expected_type != 0 && actor->type_id != expected_type)
			return false;
		const PropertyDescriptor* descriptor = registry->FindProperty(actor->type_id, property);
		const TypeDescriptor* type = registry->FindType(actor->type_id);
		if (descriptor == nullptr || type == nullptr)
			return false;
		void* component = type->get_component(*scene, entity);
		return component != nullptr && descriptor->read_float(component, value);
	}

	bool ObjectRuntime::WriteFloat(ObjectHandle handle, MemberId property, float value)
	{
		return WriteFloat(handle, 0, property, value);
	}

	bool ObjectRuntime::WriteFloat(ObjectHandle handle, TypeId expected_type, MemberId property, float value)
	{
		const wi::ecs::Entity entity = Resolve(handle);
		if (entity == wi::ecs::INVALID_ENTITY)
			return false;
		const ActorComponent* actor = scene->gameplay_actors.GetComponent(entity);
		if (expected_type != 0 && actor->type_id != expected_type)
			return false;
		const PropertyDescriptor* descriptor = registry->FindProperty(actor->type_id, property);
		const TypeDescriptor* type = registry->FindType(actor->type_id);
		if (descriptor == nullptr || type == nullptr)
			return false;
		void* component = type->get_component(*scene, entity);
		return component != nullptr && descriptor->write_float(component, value);
	}

	bool ObjectRuntime::Invoke(ObjectHandle handle, MemberId function)
	{
		return Invoke(handle, 0, function);
	}

	bool ObjectRuntime::Invoke(ObjectHandle handle, TypeId expected_type, MemberId function)
	{
		const wi::ecs::Entity entity = Resolve(handle);
		if (entity == wi::ecs::INVALID_ENTITY)
			return false;
		const ActorComponent* actor = scene->gameplay_actors.GetComponent(entity);
		if (expected_type != 0 && actor->type_id != expected_type)
			return false;
		const FunctionDescriptor* descriptor = registry->FindFunction(actor->type_id, function);
		const TypeDescriptor* type = registry->FindType(actor->type_id);
		return descriptor != nullptr && type != nullptr && type->get_component(*scene, entity) != nullptr
			&& descriptor->invoke(*scene, entity);
	}

	void ObjectRuntime::Start()
	{
		if (started || scene == nullptr || registry == nullptr || runtime_id == 0)
			return;
		started = true;
		const size_t count = slots.size();
		for (uint32_t i = 0; i < count; ++i)
		{
			Slot& slot = slots[i];
			if (!slot.active || slot.started)
				continue;
			const wi::ecs::Entity entity = Resolve({ i, slot.generation, runtime_id });
			if (entity == wi::ecs::INVALID_ENTITY)
			{
				Invalidate(i);
				continue;
			}
			const TypeDescriptor* descriptor = registry->FindType(slot.type);
			if (descriptor != nullptr && descriptor->lifecycle.start != nullptr)
				descriptor->lifecycle.start(*scene, entity);
			slots[i].started = true;
		}
	}

	void ObjectRuntime::Update(float dt)
	{
		if (!started || scene == nullptr || registry == nullptr)
			return;
		const size_t count = slots.size();
		for (size_t i = 0; i < count; ++i)
		{
			Slot& slot = slots[i];
			if (!slot.active || !slot.started)
				continue;
			const uint32_t generation = slot.generation;
			const wi::ecs::Entity entity = Resolve({ static_cast<uint32_t>(i), generation, runtime_id });
			if (entity == wi::ecs::INVALID_ENTITY)
			{
				Invalidate(static_cast<uint32_t>(i));
				continue;
			}
			const TypeDescriptor* descriptor = registry->FindType(slot.type);
			if (descriptor != nullptr && descriptor->lifecycle.update != nullptr)
				descriptor->lifecycle.update(*scene, entity, dt);
		}
	}

	void ObjectRuntime::Stop()
	{
		if (!started || scene == nullptr || registry == nullptr)
			return;
		started = false;
		for (uint32_t i = 0; i < slots.size(); ++i)
		{
			Slot& slot = slots[i];
			if (!slot.active || !slot.started)
				continue;
			const wi::ecs::Entity entity = Resolve({ i, slot.generation, runtime_id });
			const TypeDescriptor* descriptor = registry->FindType(slot.type);
			slot.started = false;
			if (entity != wi::ecs::INVALID_ENTITY && descriptor != nullptr && descriptor->lifecycle.stop != nullptr)
				descriptor->lifecycle.stop(*scene, entity);
		}
	}

	namespace
	{
		void* GetActorComponent(wi::scene::Scene& scene, wi::ecs::Entity entity)
		{
			return scene.gameplay_actors.GetComponent(entity);
		}

		bool ReadMoveSpeed(void* component, float& value)
		{
			value = static_cast<ActorComponent*>(component)->move_speed;
			return true;
		}

		bool WriteMoveSpeed(void* component, float value)
		{
			if (!std::isfinite(value))
				return false;
			static_cast<ActorComponent*>(component)->move_speed = value;
			return true;
		}

		bool BoostMoveSpeed(wi::scene::Scene& scene, wi::ecs::Entity entity)
		{
			ActorComponent* component = scene.gameplay_actors.GetComponent(entity);
			if (component == nullptr || !std::isfinite(component->move_speed))
				return false;
			const float boosted_speed = component->move_speed + 1.0f;
			if (!std::isfinite(boosted_speed))
				return false;
			component->move_speed = boosted_speed;
			return true;
		}
	}

	bool RegisterExampleActorType(TypeRegistry& registry)
	{
		TypeDescriptor actor;
		actor.id = ACTOR_COMPONENT_TYPE;
		actor.name = "bitforge.gameplay.ActorComponent";
		actor.get_component = GetActorComponent;
		if (!registry.RegisterType(std::move(actor)))
			return false;

		PropertyDescriptor speed;
		speed.id = ACTOR_MOVE_SPEED_PROPERTY;
		speed.name = "move_speed";
		speed.read_float = ReadMoveSpeed;
		speed.write_float = WriteMoveSpeed;
		if (!registry.RegisterProperty(ACTOR_COMPONENT_TYPE, std::move(speed)))
			return false;

		FunctionDescriptor boost;
		boost.id = ACTOR_BOOST_SPEED_FUNCTION;
		boost.name = "BoostSpeed";
		boost.invoke = BoostMoveSpeed;
		return registry.RegisterFunction(ACTOR_COMPONENT_TYPE, std::move(boost));
	}
}
