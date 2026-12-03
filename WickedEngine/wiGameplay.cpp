#include "wiGameplay.h"

#include "wiScene.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cassert>
#include <cmath>
#include <limits>
#include <utility>

namespace wi::gameplay
{
	namespace
	{
		constexpr size_t MAX_NATIVE_INHERITANCE_DEPTH = 64;

		bool BuildNativeTypeChain(const TypeRegistry& registry, TypeId type,
			std::array<const TypeDescriptor*, MAX_NATIVE_INHERITANCE_DEPTH>& chain, size_t& count) noexcept
		{
			count = 0;
			while (type != 0 && count < chain.size())
			{
				const TypeDescriptor* descriptor = registry.FindType(type);
				if (descriptor == nullptr)
					return false;
				chain[count++] = descriptor;
				type = descriptor->base_type;
			}
			return type == 0;
		}

		void InvokeLifecycleStart(const TypeRegistry& registry, wi::scene::Scene& scene,
			wi::ecs::Entity entity, TypeId actual_type) noexcept
		{
			std::array<const TypeDescriptor*, MAX_NATIVE_INHERITANCE_DEPTH> chain{};
			size_t count = 0;
			if (!BuildNativeTypeChain(registry, actual_type, chain, count))
				return;
			while (count > 0)
			{
				const TypeDescriptor* descriptor = chain[--count];
				if (registry.GetComponentAs(scene, entity, actual_type, descriptor->id) != nullptr &&
					descriptor->lifecycle.start != nullptr)
					descriptor->lifecycle.start(scene, entity);
			}
		}

		void InvokeLifecycleUpdate(const TypeRegistry& registry, wi::scene::Scene& scene,
			wi::ecs::Entity entity, TypeId actual_type, float dt) noexcept
		{
			std::array<const TypeDescriptor*, MAX_NATIVE_INHERITANCE_DEPTH> chain{};
			size_t count = 0;
			if (!BuildNativeTypeChain(registry, actual_type, chain, count))
				return;
			for (size_t i = count; i > 0; --i)
			{
				const TypeDescriptor* descriptor = chain[i - 1];
				if (registry.GetComponentAs(scene, entity, actual_type, descriptor->id) != nullptr &&
					descriptor->lifecycle.update != nullptr)
					descriptor->lifecycle.update(scene, entity, dt);
			}
		}

		void InvokeLifecycleStop(const TypeRegistry& registry, wi::scene::Scene& scene,
			wi::ecs::Entity entity, TypeId actual_type) noexcept
		{
			std::array<const TypeDescriptor*, MAX_NATIVE_INHERITANCE_DEPTH> chain{};
			size_t count = 0;
			if (!BuildNativeTypeChain(registry, actual_type, chain, count))
				return;
			for (size_t i = 0; i < count; ++i)
			{
				const TypeDescriptor* descriptor = chain[i];
				if (registry.GetComponentAs(scene, entity, actual_type, descriptor->id) != nullptr &&
					descriptor->lifecycle.stop != nullptr)
					descriptor->lifecycle.stop(scene, entity);
			}
		}

		std::atomic<uint64_t> next_object_value{ 1 };

		uint64_t AllocateObjectValue() noexcept
		{
			auto value = next_object_value.load(std::memory_order_relaxed);
			while (value != 0 && value != std::numeric_limits<uint64_t>::max())
			{
				if (next_object_value.compare_exchange_weak(value, value + 1,
					std::memory_order_relaxed, std::memory_order_relaxed))
					return value;
			}
			return 0;
		}

		template<typename Variables>
		auto ScriptVariablePosition(Variables& variables, uint64_t id)
		{
			return std::lower_bound(variables.begin(), variables.end(), id,
				[](const ActorScriptComponent::Variable& variable, uint64_t key) { return variable.id < key; });
		}

		template<typename Variables, typename Iterator>
		bool IsStringField(const Variables& variables, Iterator it, uint64_t id)
		{
			return id != 0 && it != variables.end() && it->id == id &&
				it->type == ActorScriptComponent::VariableType::String && it->value == 0 &&
				it->text.size() <= ActorScriptComponent::MaxStringBytes &&
				(it + 1 == variables.end() || (it + 1)->id != id);
		}

		template<typename Variables, typename Iterator>
		bool IsEnumField(const Variables& variables, Iterator it, uint64_t id, uint64_t type)
		{
			return id != 0 && type != 0 && it != variables.end() && it->id == id &&
				it->type == ActorScriptComponent::VariableType::Enum && it->enum_type == type && it->value != 0 &&
				(it + 1 == variables.end() || (it + 1)->id != id);
		}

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

		bool ValidPropertyPayload(PropertyType type, uint64_t value) noexcept
		{
			switch (type)
			{
			case PropertyType::Bool:
				return value <= 1;
			case PropertyType::I32:
			case PropertyType::U32:
				return value <= std::numeric_limits<uint32_t>::max();
			case PropertyType::F32:
				return value <= std::numeric_limits<uint32_t>::max() &&
					std::isfinite(std::bit_cast<float>(static_cast<uint32_t>(value)));
			case PropertyType::F64:
				return std::isfinite(std::bit_cast<double>(value));
			case PropertyType::I64:
			case PropertyType::U64:
				return true;
			default:
				return false;
			}
		}

		bool ValidFunctionPayload(const ObjectRuntime& runtime, PropertyType type, uint64_t value,
			NativeStringAccess strings) noexcept
		{
			if (type == PropertyType::Object)
				return value == 0 || runtime.IsObjectValueValid(value);
			if (type == PropertyType::String)
				return strings.Valid(value);
			return ValidPropertyPayload(type, value);
		}

		bool ValidStructFields(std::span<const ActorScriptComponent::StructField> fields,
			size_t depth, size_t& field_budget, size_t& string_budget)
		{
			using Type = ActorScriptComponent::VariableType;
			if (depth > ActorScriptComponent::MaxStructDepth || fields.empty() ||
				fields.size() > ActorScriptComponent::MaxStructFields || fields.size() > field_budget)
				return false;
			field_budget -= fields.size();
			uint64_t previous = 0;
			for (const auto& field : fields)
			{
				if (field.id <= previous)
					return false;
				previous = field.id;
				if (field.type == Type::Struct)
				{
					if (field.struct_type == 0 || field.value != 0 || field.enum_type != 0 || !field.text.empty() ||
						!ValidStructFields(field.fields, depth + 1, field_budget, string_budget))
						return false;
					continue;
				}
				if (field.struct_type != 0 || !field.fields.empty())
					return false;
				if (field.type == Type::String)
				{
					if (field.value != 0 || field.enum_type != 0 || field.text.size() > string_budget)
						return false;
					string_budget -= field.text.size();
				}
				else if (field.type == Type::Object)
				{
					if (field.enum_type != 0 || !field.text.empty())
						return false;
				}
				else if (field.type == Type::StrongObject)
				{
					if (field.enum_type != 0 || !field.text.empty())
						return false;
				}
				else if (!field.text.empty() ||
					(field.type == Type::Enum ? field.enum_type == 0 || field.value == 0 :
						field.enum_type != 0 || !ValidScriptVariableValue(field.type, field.value)))
					return false;
			}
			return true;
		}

		bool ValidStructFields(std::span<const ActorScriptComponent::StructField> fields)
		{
			size_t field_budget = ActorScriptComponent::MaxExpandedStructFields;
			size_t string_budget = ActorScriptComponent::MaxStringBytes;
			return ValidStructFields(fields, 1, field_budget, string_budget);
		}

		template<typename Variables, typename Iterator>
		bool IsStructField(const Variables& variables, Iterator it, uint64_t id, uint64_t type)
		{
			using Type = ActorScriptComponent::VariableType;
			return id != 0 && type != 0 && it != variables.end() && it->id == id &&
				it->type == Type::Struct && it->struct_type == type && ValidStructFields(it->fields) &&
				(it + 1 == variables.end() || (it + 1)->id != id);
		}

		template<typename Variables, typename Iterator>
		bool IsObjectField(const Variables& variables, Iterator it, uint64_t id)
		{
			using Type = ActorScriptComponent::VariableType;
			return id != 0 && it != variables.end() && it->id == id && it->type == Type::Object &&
				it->enum_type == 0 && it->struct_type == 0 && it->text.empty() && it->fields.empty() &&
				(it + 1 == variables.end() || (it + 1)->id != id);
		}

		template<typename Variables, typename Iterator>
		bool IsStrongObjectField(const Variables& variables, Iterator it, uint64_t id)
		{
			using Type = ActorScriptComponent::VariableType;
			return id != 0 && it != variables.end() && it->id == id && it->type == Type::StrongObject &&
				it->enum_type == 0 && it->struct_type == 0 && it->text.empty() && it->fields.empty() &&
				(it + 1 == variables.end() || (it + 1)->id != id);
		}

		bool ContainsObjectField(std::span<const ActorScriptComponent::StructField> fields)
		{
			for (const auto& field : fields)
				if (field.type == ActorScriptComponent::VariableType::Object || ContainsObjectField(field.fields))
					return true;
			return false;
		}

		bool ContainsStrongObjectField(std::span<const ActorScriptComponent::StructField> fields)
		{
			for (const auto& field : fields)
				if (field.type == ActorScriptComponent::VariableType::StrongObject || ContainsStrongObjectField(field.fields))
					return true;
			return false;
		}

	}

	void ActorComponent::Serialize(wi::Archive& archive, wi::ecs::EntitySerializer& serializer)
	{
		if (archive.IsReadMode())
		{
			archive >> type_id;
			archive >> move_speed;
			if (serializer.GetVersion() >= 2)
			{
				archive >> health;
				archive >> enabled;
				archive >> score;
				archive >> multiplier;
				archive >> lifetime_ticks;
				archive >> flags;
			}
			else
			{
				health = 100;
				enabled = true;
				score = 0;
				multiplier = 1.0;
				lifetime_ticks = 0;
				flags = 0;
			}
		}
		else
		{
			archive << type_id;
			archive << move_speed;
			if (serializer.GetVersion() >= 2)
			{
				archive << health;
				archive << enabled;
				archive << score;
				archive << multiplier;
				archive << lifetime_ticks;
				archive << flags;
			}
		}
	}

	bool ActorScriptComponent::InitializeVariable(uint64_t id, VariableType type, uint64_t value)
	{
		if (id == 0 || !ValidScriptVariableValue(type, value))
			return false;
		const auto it = ScriptVariablePosition(variables, id);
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
		const auto it = ScriptVariablePosition(variables, id);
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
		const auto it = ScriptVariablePosition(variables, id);
		if (it == variables.end() || it->id != id || it->type != type ||
			!ValidScriptVariableValue(it->type, it->value) ||
			(it + 1 != variables.end() && (it + 1)->id == id))
			return false;
		it->value = value;
		return true;
	}

	bool ActorScriptComponent::InitializeString(uint64_t id, std::string value)
	{
		if (id == 0 || value.size() > MaxStringBytes)
			return false;
		const auto it = ScriptVariablePosition(variables, id);
		if (it != variables.end() && it->id == id)
			return IsStringField(variables, it, id);
		variables.insert(it, {id, VariableType::String, 0, std::move(value)});
		return true;
	}

	bool ActorScriptComponent::ReadString(uint64_t id, std::string_view& value) const
	{
		const auto it = ScriptVariablePosition(variables, id);
		if (!IsStringField(variables, it, id))
			return false;
		value = it->text;
		return true;
	}

	bool ActorScriptComponent::WriteString(uint64_t id, std::string value)
	{
		const auto it = ScriptVariablePosition(variables, id);
		if (value.size() > MaxStringBytes || !IsStringField(variables, it, id))
			return false;
		it->text = std::move(value);
		return true;
	}

	bool ActorScriptComponent::InitializeEnum(uint64_t id, uint64_t enum_type, uint64_t case_id)
	{
		if (id == 0 || enum_type == 0 || case_id == 0)
			return false;
		const auto it = ScriptVariablePosition(variables, id);
		if (it != variables.end() && it->id == id)
			return IsEnumField(variables, it, id, enum_type);
		variables.insert(it, {id, VariableType::Enum, case_id, {}, enum_type});
		return true;
	}

	bool ActorScriptComponent::ReadEnum(uint64_t id, uint64_t enum_type, uint64_t& case_id) const
	{
		const auto it = ScriptVariablePosition(variables, id);
		if (!IsEnumField(variables, it, id, enum_type))
			return false;
		case_id = it->value;
		return true;
	}

	bool ActorScriptComponent::WriteEnum(uint64_t id, uint64_t enum_type, uint64_t case_id)
	{
		const auto it = ScriptVariablePosition(variables, id);
		if (case_id == 0 || !IsEnumField(variables, it, id, enum_type))
			return false;
		it->value = case_id;
		return true;
	}

	bool ActorScriptComponent::InitializeObject(uint64_t id, wi::ecs::Entity entity)
	{
		if (id == 0)
			return false;
		const auto it = ScriptVariablePosition(variables, id);
		if (it != variables.end() && it->id == id)
			return IsObjectField(variables, it, id);
		Variable variable;
		variable.id = id;
		variable.type = VariableType::Object;
		variable.value = entity;
		variables.insert(it, std::move(variable));
		return true;
	}

	bool ActorScriptComponent::ReadObject(uint64_t id, wi::ecs::Entity& entity) const
	{
		const auto it = ScriptVariablePosition(variables, id);
		if (!IsObjectField(variables, it, id))
			return false;
		entity = it->value;
		return true;
	}

	bool ActorScriptComponent::WriteObject(uint64_t id, wi::ecs::Entity entity)
	{
		const auto it = ScriptVariablePosition(variables, id);
		if (!IsObjectField(variables, it, id))
			return false;
		it->value = entity;
		return true;
	}

	bool ActorScriptComponent::InitializeStrongObject(uint64_t id, wi::ecs::Entity entity)
	{
		if (id == 0)
			return false;
		const auto it = ScriptVariablePosition(variables, id);
		if (it != variables.end() && it->id == id)
			return IsStrongObjectField(variables, it, id);
		Variable variable;
		variable.id = id;
		variable.type = VariableType::StrongObject;
		variable.value = entity;
		variables.insert(it, std::move(variable));
		return true;
	}

	bool ActorScriptComponent::ReadStrongObject(uint64_t id, wi::ecs::Entity& entity) const
	{
		const auto it = ScriptVariablePosition(variables, id);
		if (!IsStrongObjectField(variables, it, id))
			return false;
		entity = it->value;
		return true;
	}

	bool ActorScriptComponent::WriteStrongObject(uint64_t id, wi::ecs::Entity entity)
	{
		const auto it = ScriptVariablePosition(variables, id);
		if (!IsStrongObjectField(variables, it, id))
			return false;
		it->value = entity;
		return true;
	}

	bool ActorScriptComponent::InitializeStruct(uint64_t id, uint64_t type, std::vector<StructField> fields)
	{
		if (id == 0 || type == 0 || !ValidStructFields(fields))
			return false;
		const auto it = ScriptVariablePosition(variables, id);
		if (it != variables.end() && it->id == id)
			return IsStructField(variables, it, id, type);
		variables.insert(it, {id, VariableType::Struct, 0, {}, 0, type, std::move(fields)});
		return true;
	}

	bool ActorScriptComponent::ReadStruct(uint64_t id, uint64_t type, std::span<const StructField>& fields) const
	{
		const auto it = ScriptVariablePosition(variables, id);
		if (!IsStructField(variables, it, id, type))
			return false;
		fields = it->fields;
		return true;
	}

	bool ActorScriptComponent::WriteStruct(uint64_t id, uint64_t type, std::vector<StructField> fields)
	{
		const auto it = ScriptVariablePosition(variables, id);
		if (!ValidStructFields(fields) || !IsStructField(variables, it, id, type))
			return false;
		it->fields = std::move(fields);
		return true;
	}

	void ActorScriptComponent::Serialize(wi::Archive& archive, wi::ecs::EntitySerializer& serializer)
	{
		const auto version = serializer.GetVersion();
		constexpr size_t field_header = sizeof(uint64_t) + sizeof(uint8_t) + sizeof(uint64_t);
		if (archive.IsReadMode())
		{
			archive >> asset >> start >> update >> stop;
			variables.clear();
			if (version < 2)
				return;
			uint64_t end = archive.GetSize();
			if (version >= 3)
			{
				if (archive.GetPos() > end || end - archive.GetPos() < sizeof(end))
					return;
				archive >> end;
				if (end < archive.GetPos() || end > archive.GetSize())
					return;
			}
			const auto fail = [&] {
				variables.clear();
				archive.Jump(end);
			};
			uint64_t count = 0;
			if (end - archive.GetPos() < sizeof(count))
			{
				fail();
				return;
			}
			archive >> count;
			if (count > (end - archive.GetPos()) / field_header)
			{
				fail();
				return;
			}
			const auto read_record = [&](auto& field, uint64_t& payload) {
				if (end - archive.GetPos() < field_header)
					return false;
				uint8_t tag;
				archive >> field.id >> tag;
				field.type = static_cast<VariableType>(tag);
				if ((version >= 7 && field.type == VariableType::Object) ||
					(version >= 8 && field.type == VariableType::StrongObject))
				{
					wi::ecs::Entity entity = wi::ecs::INVALID_ENTITY;
					wi::ecs::SerializeEntity(archive, entity, serializer);
					payload = entity;
				}
				else
					archive >> payload;
				return true;
			};
			const auto read_leaf = [&](auto& field, uint64_t payload, size_t& string_budget) {
				if ((version < 3 && field.type == VariableType::String) ||
					(version < 4 && field.type == VariableType::Enum) ||
					(version < 5 && field.type == VariableType::Struct) ||
					(version < 7 && field.type == VariableType::Object) ||
					(version < 8 && field.type == VariableType::StrongObject))
					field.type = static_cast<VariableType>(UINT8_MAX);
				if (field.type == VariableType::String)
				{
					if (payload > string_budget || payload > end - archive.GetPos())
						return false;
					field.text.assign(reinterpret_cast<const char*>(archive.GetData() + archive.GetPos()),
						static_cast<size_t>(payload));
					archive.Jump(archive.GetPos() + payload);
					string_budget -= static_cast<size_t>(payload);
				}
				else
				{
					field.value = payload;
					if (field.type == VariableType::Enum)
					{
						if (end - archive.GetPos() < sizeof(field.enum_type))
							return false;
						archive >> field.enum_type;
					}
				}
				return true;
			};
			const auto read_struct = [&](auto&& self, auto& variable, uint64_t payload, size_t depth,
				size_t& fields_left, size_t& strings_left) -> bool {
				if (depth > MaxStructDepth || payload == 0 || end - archive.GetPos() < sizeof(uint64_t))
					return false;
				uint64_t size;
				archive >> size;
				if (size == 0 || size > MaxStructFields || size > fields_left ||
					size > (end - archive.GetPos()) / field_header)
					return false;
				fields_left -= static_cast<size_t>(size);
				variable.struct_type = payload;
				variable.fields.resize(static_cast<size_t>(size));
				for (auto& field : variable.fields)
				{
					uint64_t child_payload;
					if (!read_record(field, child_payload))
						return false;
					if (field.type == VariableType::Struct)
					{
						if (version < 6 || !self(self, field, child_payload, depth + 1, fields_left, strings_left))
							return false;
					}
					else if (!read_leaf(field, child_payload, strings_left))
						return false;
				}
				return true;
			};
			variables.resize(static_cast<size_t>(count));
			for (auto& variable : variables)
			{
				uint64_t payload;
				if (!read_record(variable, payload))
				{
					fail();
					return;
				}
				size_t string_budget = MaxStringBytes;
				size_t field_budget = MaxExpandedStructFields;
				const bool valid = version >= 5 && variable.type == VariableType::Struct ?
					read_struct(read_struct, variable, payload, 1, field_budget, string_budget) &&
						ValidStructFields(variable.fields) :
					read_leaf(variable, payload, string_budget);
				if (!valid)
				{
					fail();
					return;
				}
			}

			if (version >= 3 && archive.GetPos() != end)
			{
				fail();
				return;
			}
			std::sort(variables.begin(), variables.end(),
				[](const Variable& left, const Variable& right) { return left.id < right.id; });
		}
		else
		{
			archive << asset << start << update << stop;
			if (version >= 2)
			{
				const auto end_offset = version >= 3 ? archive.WriteUnknownJumpPosition() : 0;
				const auto supported = [&](const Variable& field) {
					return (version >= 3 || field.type != VariableType::String) &&
						(version >= 4 || field.type != VariableType::Enum) &&
						(version >= 7 || field.type != VariableType::Object) &&
						(version >= 8 || field.type != VariableType::StrongObject) &&
						(field.type != VariableType::Struct || (version >= 5 && ValidStructFields(field.fields) &&
							(version >= 6 || std::none_of(field.fields.begin(), field.fields.end(),
								[](const StructField& child) { return child.type == VariableType::Struct; })) &&
							(version >= 7 || !ContainsObjectField(field.fields)) &&
							(version >= 8 || !ContainsStrongObjectField(field.fields))));
				};
				const auto count = static_cast<uint64_t>(std::count_if(variables.begin(), variables.end(), supported));
				archive << count;
				const auto write_leaf = [&](const auto& field) {
					if (field.type == VariableType::Object || field.type == VariableType::StrongObject)
					{
						wi::ecs::Entity entity = field.value;
						wi::ecs::SerializeEntity(archive, entity, serializer);
					}
					else if (field.type == VariableType::String)
						archive << field.text;
					else
					{
						archive << field.value;
						if (field.type == VariableType::Enum)
							archive << field.enum_type;
					}
				};
				const auto write_field = [&](auto&& self, const auto& field) -> void {
					archive << field.id << static_cast<uint8_t>(field.type);
					if (field.type == VariableType::Struct)
					{
						archive << field.struct_type << static_cast<uint64_t>(field.fields.size());
						for (const auto& child : field.fields)
							self(self, child);
					}
					else
						write_leaf(field);
				};
				for (const auto& variable : variables)
					if (supported(variable))
						write_field(write_field, variable);

				if (version >= 3)
					archive.PatchUnknownJumpPosition(end_offset);
			}
		}
	}

	bool TypeRegistry::RegisterModule(ModuleDescriptor descriptor)
	{
		if (frozen || registering_module || descriptor.id == 0 || descriptor.name.empty() ||
			descriptor.register_types == nullptr || modules.contains(descriptor.id))
			return false;
		for (const auto& [id, name] : modules)
			if (name == descriptor.name)
				return false;

		// Stage into a copy so a rejected module cannot leave behind partially
		// registered types or callbacks. Registry setup is an owner-thread startup
		// operation; the published registry becomes immutable after Freeze().
		TypeRegistry staged = *this;
		staged.registering_module = true;
		if (!descriptor.register_types(staged) || staged.frozen)
			return false;
		staged.registering_module = false;
		if (!staged.modules.emplace(descriptor.id, std::move(descriptor.name)).second)
			return false;
		*this = std::move(staged);
		return true;
	}

	bool TypeRegistry::HasModule(ModuleId module) const
	{
		return modules.contains(module);
	}

	bool TypeRegistry::HasModule(ModuleId module, std::string_view name) const
	{
		const auto found = modules.find(module);
		return found != modules.end() && found->second == name;
	}

	bool TypeRegistry::RegisterType(TypeDescriptor descriptor)
	{
		if (frozen || descriptor.id == 0 || descriptor.name.empty() || descriptor.get_component == nullptr
			|| !descriptor.properties.empty() || !descriptor.functions.empty() ||
			(descriptor.base_type == 0) != (descriptor.cast_base == nullptr))
			return false;
		if (descriptor.base_type != 0)
		{
			if (FindType(descriptor.base_type) == nullptr)
				return false;
			// Base types must already be registered, which prevents inheritance cycles.
			size_t depth = 1;
			for (const TypeDescriptor* base = FindType(descriptor.base_type); base != nullptr && base->base_type != 0;
				base = FindType(base->base_type))
				if (++depth >= MAX_NATIVE_INHERITANCE_DEPTH)
					return false;
		}
		for (const auto& entry : types)
		{
			if (entry.first == descriptor.id || entry.second.name == descriptor.name)
				return false;
		}
		return types.emplace(descriptor.id, std::move(descriptor)).second;
	}

	bool TypeRegistry::RegisterProperty(TypeId type, PropertyDescriptor descriptor)
	{
		if (frozen || descriptor.id == 0 || descriptor.name.empty() ||
			static_cast<uint8_t>(descriptor.type) > static_cast<uint8_t>(PropertyType::U64) ||
			descriptor.read == nullptr || descriptor.write == nullptr)
			return false;

		auto it = types.find(type);
		if (it == types.end())
			return false;
		if (it->second.base_type != 0)
		{
			const TypeDescriptor* inherited = FindPropertyOwner(it->second.base_type, descriptor.id);
			const TypeDescriptor* inherited_name_owner = nullptr;
			for (TypeId base = it->second.base_type; base != 0;)
			{
				const TypeDescriptor* base_descriptor = FindType(base);
				if (base_descriptor == nullptr)
					return false;
				for (const PropertyDescriptor& property : base_descriptor->properties)
					if (property.name == descriptor.name)
						inherited_name_owner = base_descriptor;
				base = base_descriptor->base_type;
			}
			if (inherited != nullptr || inherited_name_owner != nullptr)
				return false;
		}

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
		const auto same_signature = [](const FunctionDescriptor& left, const FunctionDescriptor& right) {
			return left.parameters == right.parameters && left.has_result == right.has_result &&
				(!left.has_result || left.result_type == right.result_type);
		};
		const unsigned callbacks = static_cast<unsigned>(descriptor.invoke != nullptr) +
			static_cast<unsigned>(descriptor.invoke_component != nullptr) +
			static_cast<unsigned>(descriptor.invoke_with_args != nullptr) +
			static_cast<unsigned>(descriptor.invoke_component_with_args != nullptr) +
			static_cast<unsigned>(descriptor.invoke_with_context != nullptr);
		const bool typed = descriptor.invoke_with_args != nullptr ||
			descriptor.invoke_component_with_args != nullptr || descriptor.invoke_with_context != nullptr;
		if (frozen || descriptor.id == 0 || descriptor.name.empty() || callbacks != 1 ||
			(!typed && (!descriptor.parameters.empty() || descriptor.has_result)) ||
			(descriptor.has_result &&
				static_cast<uint8_t>(descriptor.result_type) > static_cast<uint8_t>(PropertyType::String)) ||
			descriptor.parameters.size() > MAX_NATIVE_FUNCTION_PARAMETERS ||
			std::ranges::any_of(descriptor.parameters, [](PropertyType value) {
				return static_cast<uint8_t>(value) > static_cast<uint8_t>(PropertyType::String);
			}))
			return false;
		if (((descriptor.has_result && descriptor.result_type == PropertyType::String) ||
			std::ranges::find(descriptor.parameters, PropertyType::String) != descriptor.parameters.end()) &&
			descriptor.invoke_with_context == nullptr)
			return false;

		auto it = types.find(type);
		if (it == types.end())
			return false;
		if (it->second.base_type != 0)
		{
			const FunctionDescriptor* inherited_by_id = FindFunction(it->second.base_type, descriptor.id);
			bool inherited_name_signature = false;
			for (TypeId base = it->second.base_type; base != 0;)
			{
				const TypeDescriptor* base_descriptor = FindType(base);
				if (base_descriptor == nullptr)
					return false;
				for (const FunctionDescriptor& function : base_descriptor->functions)
					if (function.name == descriptor.name && same_signature(function, descriptor))
					{
						if (function.id != descriptor.id)
							return false;
						inherited_name_signature = true;
					}
				base = base_descriptor->base_type;
			}
			if ((inherited_by_id != nullptr &&
				(inherited_by_id->name != descriptor.name || !same_signature(*inherited_by_id, descriptor))) ||
				(inherited_by_id == nullptr && inherited_name_signature))
				return false;
		}

		for (const auto& function : it->second.functions)
		{
			if (function.id == descriptor.id ||
				(function.name == descriptor.name && same_signature(function, descriptor)))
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

	bool TypeRegistry::IsA(TypeId actual_type, TypeId expected_base) const noexcept
	{
		if (actual_type == 0 || expected_base == 0)
			return false;
		for (size_t depth = 0; depth < MAX_NATIVE_INHERITANCE_DEPTH && actual_type != 0; ++depth)
		{
			if (actual_type == expected_base)
				return FindType(actual_type) != nullptr;
			const TypeDescriptor* descriptor = FindType(actual_type);
			if (descriptor == nullptr)
				return false;
			actual_type = descriptor->base_type;
		}
		return false;
	}

	void* TypeRegistry::GetComponentAs(wi::scene::Scene& scene, wi::ecs::Entity entity,
		TypeId actual_type, TypeId expected_type) const noexcept
	{
		if (!IsA(actual_type, expected_type))
			return nullptr;
		const TypeDescriptor* descriptor = FindType(actual_type);
		if (descriptor == nullptr)
			return nullptr;
		void* component = descriptor->get_component(scene, entity);
		while (component != nullptr && descriptor->id != expected_type)
		{
			if (descriptor->base_type == 0 || descriptor->cast_base == nullptr)
				return nullptr;
			component = descriptor->cast_base(component);
			descriptor = FindType(descriptor->base_type);
			if (descriptor == nullptr)
				return nullptr;
		}
		return component;
	}

	const PropertyDescriptor* TypeRegistry::FindProperty(TypeId type, MemberId property) const
	{
		const TypeDescriptor* owner = FindPropertyOwner(type, property);
		if (owner == nullptr)
			return nullptr;
		for (const PropertyDescriptor& candidate : owner->properties)
			if (candidate.id == property)
				return &candidate;
		return nullptr;
	}

	const TypeDescriptor* TypeRegistry::FindPropertyOwner(TypeId type, MemberId property) const
	{
		for (size_t depth = 0; depth < MAX_NATIVE_INHERITANCE_DEPTH && type != 0; ++depth)
		{
			const TypeDescriptor* descriptor = FindType(type);
			if (descriptor == nullptr)
				return nullptr;
			for (const PropertyDescriptor& candidate : descriptor->properties)
				if (candidate.id == property)
					return descriptor;
			type = descriptor->base_type;
		}
		return nullptr;
	}

	const FunctionDescriptor* TypeRegistry::FindFunction(TypeId type, MemberId function) const
	{
		const TypeDescriptor* owner = FindFunctionOwner(type, function);
		if (owner == nullptr)
			return nullptr;
		for (const FunctionDescriptor& candidate : owner->functions)
			if (candidate.id == function)
				return &candidate;
		return nullptr;
	}

	const TypeDescriptor* TypeRegistry::FindFunctionOwner(TypeId type, MemberId function) const
	{
		for (size_t depth = 0; depth < MAX_NATIVE_INHERITANCE_DEPTH && type != 0; ++depth)
		{
			const TypeDescriptor* descriptor = FindType(type);
			if (descriptor == nullptr)
				return nullptr;
			for (const FunctionDescriptor& candidate : descriptor->functions)
				if (candidate.id == function)
					return descriptor;
			type = descriptor->base_type;
		}
		return nullptr;
	}

	ObjectRuntime::ObjectRuntime(wi::scene::Scene& scene_in, const TypeRegistry& registry_in)
		: scene(&scene_in), registry(&registry_in), owner_thread(std::this_thread::get_id())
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
		assert(IsOwnerThread());
		Stop();
		// Break managed ownership cycles before invalidating the world. Strong
		// references held by callers become inert, but cannot keep actor graphs alive.
		for (Slot& slot : slots)
		{
			if (slot.active && slot.managed)
			{
				auto state = slot.managed_state.lock();
				if (state.IsValid())
					state->strong_fields.clear();
			}
		}
		for (uint32_t i = 0; i < slots.size(); ++i)
		{
			const Slot& slot = slots[i];
			if (!slot.active || !slot.managed)
				continue;
			if (slot.destroy_on_runtime_shutdown)
				DestroyActor({i, slot.generation, runtime_id});
			else
				Invalidate(i);
		}
	}

	bool StrongObjectRef::IsValid() const noexcept
	{
		return state.IsValid() && state->alive.load(std::memory_order_acquire) && state->handle.IsValid();
	}

	ObjectHandle StrongObjectRef::Handle() const noexcept
	{
		return IsValid() ? state->handle : ObjectHandle{};
	}

	bool WeakObjectRef::IsValid() const noexcept
	{
		auto retained = state.lock();
		return retained.IsValid() && retained->alive.load(std::memory_order_acquire) && retained->handle.IsValid();
	}

	bool ObjectRuntime::Matches(ObjectHandle handle) const
	{
		return IsOwnerThread() && handle.IsValid() && handle.runtime == runtime_id && handle.index < slots.size()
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

	bool ObjectRuntime::IsInstanceOf(ObjectHandle handle, TypeId expected_type) const
	{
		if (expected_type == 0 || registry == nullptr)
			return false;
		const wi::ecs::Entity entity = Resolve(handle);
		if (entity == wi::ecs::INVALID_ENTITY)
			return false;
		const ActorComponent* component = scene->gameplay_actors.GetComponent(entity);
		return component != nullptr && registry->IsA(component->type_id, expected_type);
	}

	ObjectHandle ObjectRuntime::CreateActor(TypeId type, const std::string& name)
	{
		if (!IsOwnerThread() || scene == nullptr || registry == nullptr || runtime_id == 0)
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
		return TrackActorInternal(entity, true);
	}

	bool ObjectRuntime::ContainsEntity(wi::ecs::Entity entity) const
	{
		if (scene == nullptr || entity == wi::ecs::INVALID_ENTITY)
			return false;
		for (const auto& [name, entry] : scene->componentLibrary.entries)
		{
			(void)name;
			if (entry.component_manager && entry.component_manager->Contains(entity))
				return true;
		}
		return false;
	}

	SceneEntityHandle ObjectRuntime::TrackEntity(wi::ecs::Entity entity) const
	{
		if (!IsOwnerThread() || runtime_id == 0 || !ContainsEntity(entity))
			return {};
		return {entity, runtime_id};
	}

	wi::ecs::Entity ObjectRuntime::ResolveEntity(SceneEntityHandle handle) const
	{
		if (!IsOwnerThread() || !handle.IsValid() || handle.runtime != runtime_id ||
			!ContainsEntity(handle.entity))
			return wi::ecs::INVALID_ENTITY;
		return handle.entity;
	}

	bool ObjectRuntime::QueryEntities(std::span<const std::string_view> all_of,
		std::span<const std::string_view> none_of, std::span<SceneEntityHandle> output,
		std::size_t& total_count, std::size_t& written_count)
	{
		total_count = 0;
		written_count = 0;
		std::ranges::fill(output, SceneEntityHandle{});
		if (!IsOwnerThread() || scene == nullptr || runtime_id == 0 || querying_entities ||
			all_of.size() > MAX_QUERY_COMPONENT_FILTERS || none_of.size() > MAX_QUERY_COMPONENT_FILTERS)
			return false;

		std::array<const wi::ecs::ComponentManager_Interface*, MAX_QUERY_COMPONENT_FILTERS> required{};
		std::array<const wi::ecs::ComponentManager_Interface*, MAX_QUERY_COMPONENT_FILTERS> excluded{};
		std::array<std::string_view, MAX_QUERY_COMPONENT_FILTERS * 2> seen_names{};
		std::size_t required_count = 0;
		std::size_t excluded_count = 0;
		std::size_t seen_count = 0;
		const auto resolve = [&](std::span<const std::string_view> names, auto& managers, std::size_t& count) {
			for (const auto name : names)
			{
				if (name.empty() || std::ranges::find(std::span(seen_names).first(seen_count), name) !=
					std::span(seen_names).first(seen_count).end())
					return false;
				const wi::ecs::ComponentManager_Interface* manager = nullptr;
				for (const auto& [registered_name, entry] : scene->componentLibrary.entries)
					if (registered_name == name)
					{
						manager = entry.component_manager.get();
						break;
					}
				if (manager == nullptr)
					return false;
				seen_names[seen_count++] = name;
				managers[count++] = manager;
			}
			return true;
		};
		if (!resolve(all_of, required, required_count) || !resolve(none_of, excluded, excluded_count))
			return false;

		const auto matches = [&](wi::ecs::Entity entity) {
			for (std::size_t i = 0; i < required_count; ++i)
				if (!required[i]->Contains(entity))
					return false;
			for (std::size_t i = 0; i < excluded_count; ++i)
				if (excluded[i]->Contains(entity))
					return false;
			return true;
		};

		querying_entities = true;
		struct QueryGuard
		{
			bool& active;
			~QueryGuard() { active = false; }
		} guard{querying_entities};

		std::vector<wi::ecs::Entity> candidates;
		if (required_count != 0)
		{
			const auto* source = *std::ranges::min_element(std::span(required).first(required_count), {},
				[](const wi::ecs::ComponentManager_Interface* manager) { return manager->GetCount(); });
			candidates.reserve(source->GetCount());
			for (std::size_t i = 0; i < source->GetCount(); ++i)
				candidates.push_back(source->GetEntity(i));
		}
		else
		{
			for (const auto& [name, entry] : scene->componentLibrary.entries)
			{
				(void)name;
				if (!entry.component_manager)
					continue;
				const auto& entities = entry.component_manager->GetEntityArray();
				candidates.insert(candidates.end(), entities.begin(), entities.end());
			}
		}
		std::ranges::sort(candidates);
		candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());

		for (const wi::ecs::Entity entity : candidates)
		{
			if (!matches(entity))
				continue;
			++total_count;
			if (written_count < output.size())
				output[written_count++] = {entity, runtime_id};
		}
		return true;
	}

	ObjectHandle ObjectRuntime::TrackActorInternal(wi::ecs::Entity entity, bool invoke_start)
	{
		if (!IsOwnerThread() || scene == nullptr || registry == nullptr || runtime_id == 0)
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
		if (descriptor == nullptr || registry->GetComponentAs(*scene, entity, type, type) == nullptr)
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
		slot.managed = false;
		slot.managed_state.reset();
		const ObjectHandle handle{ index, slot.generation, runtime_id };

		if (started && invoke_start)
		{
			slots[index].started = true;
			InvokeLifecycleStart(*registry, *scene, entity, type);
		}
		return handle;
	}

	bool ObjectRuntime::QueryActors(TypeId expected_type, std::span<ObjectHandle> output,
		std::size_t& total_count, std::size_t& written_count)
	{
		return QueryActors(expected_type, {}, {}, output, total_count, written_count);
	}

	bool ObjectRuntime::QueryActors(TypeId expected_type, std::span<const std::string_view> all_of,
		std::span<const std::string_view> none_of, std::span<ObjectHandle> output,
		std::size_t& total_count, std::size_t& written_count)
	{
		total_count = 0;
		written_count = 0;
		std::ranges::fill(output, ObjectHandle{});
		if (!IsOwnerThread() || scene == nullptr || registry == nullptr || expected_type == 0 ||
			registry->FindType(expected_type) == nullptr || querying_actors ||
			all_of.size() > MAX_QUERY_COMPONENT_FILTERS || none_of.size() > MAX_QUERY_COMPONENT_FILTERS)
			return false;

		std::array<const wi::ecs::ComponentManager_Interface*, MAX_QUERY_COMPONENT_FILTERS> required_components{};
		std::array<const wi::ecs::ComponentManager_Interface*, MAX_QUERY_COMPONENT_FILTERS> excluded_components{};
		std::array<std::string_view, MAX_QUERY_COMPONENT_FILTERS * 2> component_names{};
		std::size_t required_component_count = 0;
		std::size_t excluded_component_count = 0;
		std::size_t component_name_count = 0;
		const auto resolve_components = [&](std::span<const std::string_view> names,
			auto& managers, std::size_t& manager_count) {
			for (const std::string_view name : names)
			{
				if (name.empty() || std::find(component_names.data(),
					component_names.data() + component_name_count, name) != component_names.data() + component_name_count)
					return false;
				const wi::ecs::ComponentManager_Interface* manager = nullptr;
				for (const auto& [registered_name, entry] : scene->componentLibrary.entries)
				{
					if (std::string_view{registered_name} != name)
						continue;
					manager = entry.component_manager.get();
					break;
				}
				if (manager == nullptr)
					return false;
				component_names[component_name_count++] = name;
				managers[manager_count++] = manager;
			}
			return true;
		};
		if (!resolve_components(all_of, required_components, required_component_count) ||
			!resolve_components(none_of, excluded_components, excluded_component_count))
			return false;
		const auto matches_components = [&](wi::ecs::Entity entity) {
			for (std::size_t i = 0; i < required_component_count; ++i)
				if (!required_components[i]->Contains(entity))
					return false;
			for (std::size_t i = 0; i < excluded_component_count; ++i)
				if (excluded_components[i]->Contains(entity))
					return false;
			return true;
		};

		querying_actors = true;
		struct QueryGuard
		{
			bool& active;
			~QueryGuard() { active = false; }
		} guard{querying_actors};

		// Snapshot entity identities before tracking can run lifecycle callbacks
		// that mutate the scene's packed component storage.
		std::vector<wi::ecs::Entity> matches;
		matches.reserve(scene->gameplay_actors.GetCount());
		for (std::size_t i = 0; i < scene->gameplay_actors.GetCount(); ++i)
		{
			const wi::ecs::Entity entity = scene->gameplay_actors.GetEntity(i);
			const ActorComponent* actor = scene->gameplay_actors.GetComponent(entity);
			if (actor == nullptr || registry->FindType(actor->type_id) == nullptr ||
				!registry->IsA(actor->type_id, expected_type) ||
				registry->GetComponentAs(*scene, entity, actor->type_id, actor->type_id) == nullptr ||
				!matches_components(entity))
				continue;
			matches.push_back(entity);
		}

		total_count = matches.size();
		for (const wi::ecs::Entity entity : matches)
		{
			if (written_count == output.size())
				break;
			const ActorComponent* actor = scene->gameplay_actors.GetComponent(entity);
			if (actor == nullptr || registry->FindType(actor->type_id) == nullptr ||
				!registry->IsA(actor->type_id, expected_type) || !matches_components(entity))
				continue;
			const ObjectHandle handle = TrackActorInternal(entity, false);
			if (!handle || Resolve(handle) == wi::ecs::INVALID_ENTITY)
				continue;
			output[written_count++] = handle;
		}

		querying_actors = false;
		if (started)
		{
			for (std::size_t i = 0; i < written_count; ++i)
			{
				const ObjectHandle handle = output[i];
				if (!Matches(handle) || slots[handle.index].started)
					continue;
				const wi::ecs::Entity entity = Resolve(handle);
				if (entity == wi::ecs::INVALID_ENTITY)
					continue;
				const ActorComponent* actor = scene->gameplay_actors.GetComponent(entity);
				if (actor == nullptr)
					continue;
				slots[handle.index].started = true;
				InvokeLifecycleStart(*registry, *scene, entity, actor->type_id);
			}
		}
		return true;
	}

	uint64_t ObjectRuntime::ObjectValue(ObjectHandle handle)
	{
		if (!Matches(handle) || Resolve(handle) == wi::ecs::INVALID_ENTITY)
			return 0;
		if (const auto existing = object_values.find(handle); existing != object_values.end())
			return existing->second;

		const uint64_t value = AllocateObjectValue();
		if (value == 0)
			return 0;
		const auto [value_it, value_inserted] = object_values.emplace(handle, value);
		if (!value_inserted)
			return value_it->second;
		const auto [handle_it, handle_inserted] = object_handles.emplace(value, handle);
		if (!handle_inserted)
		{
			object_values.erase(handle);
			return 0;
		}
		return handle_it->first;
	}

	uint64_t ObjectRuntime::ObjectValueForEntity(wi::ecs::Entity entity)
	{
		if (entity == wi::ecs::INVALID_ENTITY)
			return 0;
		return ObjectValue(TrackActor(entity));
	}

	ObjectHandle ObjectRuntime::ResolveObjectValue(uint64_t value) const
	{
		if (!IsOwnerThread() || value == 0)
			return {};
		const auto it = object_handles.find(value);
		if (it == object_handles.end() || !Matches(it->second) || Resolve(it->second) == wi::ecs::INVALID_ENTITY)
			return {};
		return it->second;
	}

	wi::ecs::Entity ObjectRuntime::ResolveObjectEntity(uint64_t value) const
	{
		const auto handle = ResolveObjectValue(value);
		return handle ? Resolve(handle) : wi::ecs::INVALID_ENTITY;
	}

	bool ObjectRuntime::IsObjectValueValid(uint64_t value) const
	{
		return ResolveObjectValue(value).IsValid();
	}

	StrongObjectRef ObjectRuntime::CreateManagedActor(TypeId type, const std::string& name)
	{
		const ObjectHandle handle = CreateActor(type, name);
		if (!handle)
			return {};

		auto state = wi::allocator::make_shared<detail::ManagedObjectState>();
		state->handle = handle;
		if (!Matches(handle))
		{
			DestroyActor(handle);
			return {};
		}
		Slot& slot = slots[handle.index];
		slot.managed = true;
		slot.destroy_on_runtime_shutdown = true;
		slot.managed_state = state;
		return StrongObjectRef{std::move(state)};
	}

	StrongObjectRef ObjectRuntime::TrackManagedActor(wi::ecs::Entity entity)
	{
		if (!IsOwnerThread() || scene == nullptr)
			return {};
		const ActorComponent* component = scene->gameplay_actors.GetComponent(entity);
		if (component == nullptr || registry->FindType(component->type_id) == nullptr)
			return {};

		const ObjectHandle handle = TrackActor(entity);
		if (!handle)
			return {};
		Slot& slot = slots[handle.index];
		if (slot.managed)
		{
			auto retained = Retain(handle);
			if (retained.IsValid())
				return retained;
			if (!slot.managed_state.expired())
				return {};
		}

		auto state = wi::allocator::make_shared<detail::ManagedObjectState>();
		state->handle = handle;
		if (!slot.managed)
			slot.destroy_on_runtime_shutdown = false;
		slot.managed = true;
		slot.managed_state = state;
		return StrongObjectRef{std::move(state)};
	}

	bool ObjectRuntime::PreserveManagedActorInScene(const StrongObjectRef& reference)
	{
		if (!IsOwnerThread() || !reference.IsValid())
			return false;
		const ObjectHandle handle = reference.Handle();
		if (!Matches(handle) || !slots[handle.index].managed)
			return false;
		auto state = slots[handle.index].managed_state.lock();
		if (!state.IsValid() || state.get() != reference.state.get() || state->handle != handle)
			return false;
		slots[handle.index].destroy_on_runtime_shutdown = false;
		return true;
	}

	StrongObjectRef ObjectRuntime::Retain(ObjectHandle handle) const
	{
		if (!Matches(handle) || Resolve(handle) == wi::ecs::INVALID_ENTITY)
			return {};
		const Slot& slot = slots[handle.index];
		if (!slot.managed)
			return {};
		auto state = slot.managed_state.lock();
		if (!state.IsValid() || !state->alive.load(std::memory_order_acquire) || state->handle != handle)
			return {};
		return StrongObjectRef{std::move(state)};
	}

	WeakObjectRef ObjectRuntime::Weaken(const StrongObjectRef& reference) const
	{
		const ObjectHandle handle = reference.Handle();
		if (!handle || !Matches(handle) || Resolve(handle) == wi::ecs::INVALID_ENTITY)
			return {};
		const Slot& slot = slots[handle.index];
		if (!slot.managed)
			return {};
		auto state = slot.managed_state.lock();
		if (!state.IsValid() || state.get() != reference.state.get())
			return {};
		return WeakObjectRef{state};
	}

	StrongObjectRef ObjectRuntime::Lock(const WeakObjectRef& reference) const
	{
		if (!IsOwnerThread())
			return {};
		auto state = reference.state.lock();
		if (!state.IsValid() || !state->alive.load(std::memory_order_acquire))
			return {};
		const ObjectHandle handle = state->handle;
		if (!Matches(handle) || Resolve(handle) == wi::ecs::INVALID_ENTITY)
			return {};
		const Slot& slot = slots[handle.index];
		if (!slot.managed)
			return {};
		auto current = slot.managed_state.lock();
		if (!current.IsValid() || current.get() != state.get())
			return {};
		return StrongObjectRef{std::move(state)};
	}

	bool ObjectRuntime::SetManagedReference(ObjectHandle owner, MemberId field, const StrongObjectRef& target)
	{
		if (!IsOwnerThread() || field == 0 || !Matches(owner) || !slots[owner.index].managed)
			return false;
		auto owner_state = slots[owner.index].managed_state.lock();
		if (!owner_state.IsValid() || !owner_state->alive.load(std::memory_order_acquire) ||
			owner_state->handle != owner)
			return false;

		if (!target.state.IsValid())
		{
			owner_state->strong_fields.erase(field);
			return true;
		}
		if (!target.IsValid())
			return false;

		const ObjectHandle target_handle = target.Handle();
		if (!Matches(target_handle) || !slots[target_handle.index].managed ||
			Resolve(target_handle) == wi::ecs::INVALID_ENTITY)
			return false;
		auto target_state = slots[target_handle.index].managed_state.lock();
		if (!target_state.IsValid() || target_state.get() != target.state.get() ||
			!target_state->alive.load(std::memory_order_acquire) || target_state->handle != target_handle)
			return false;
		owner_state->strong_fields.insert_or_assign(field, std::move(target_state));
		return true;
	}

	StrongObjectRef ObjectRuntime::GetManagedReference(ObjectHandle owner, MemberId field) const
	{
		if (!IsOwnerThread() || field == 0 || !Matches(owner) || !slots[owner.index].managed ||
			Resolve(owner) == wi::ecs::INVALID_ENTITY)
			return {};
		auto owner_state = slots[owner.index].managed_state.lock();
		if (!owner_state.IsValid() || !owner_state->alive.load(std::memory_order_acquire) ||
			owner_state->handle != owner)
			return {};
		const auto it = owner_state->strong_fields.find(field);
		if (it == owner_state->strong_fields.end() || !it->second.IsValid() ||
			!it->second->alive.load(std::memory_order_acquire))
			return {};
		const ObjectHandle target = it->second->handle;
		if (!Matches(target) || !slots[target.index].managed || Resolve(target) == wi::ecs::INVALID_ENTITY)
			return {};
		auto current = slots[target.index].managed_state.lock();
		if (!current.IsValid() || current.get() != it->second.get())
			return {};
		return StrongObjectRef{std::move(current)};
	}

	std::size_t ObjectRuntime::CollectManagedActors()
	{
		if (!IsOwnerThread() || scene == nullptr)
			return 0;

		// External scene edits may invalidate a managed actor without going
		// through DestroyActor(). Invalidate those states before examining edges.
		for (uint32_t i = 0; i < slots.size(); ++i)
		{
			const Slot& slot = slots[i];
			if (slot.active && slot.managed &&
				Resolve({i, slot.generation, runtime_id}) == wi::ecs::INVALID_ENTITY)
				Invalidate(i);
		}

		std::vector<wi::allocator::shared_ptr<detail::ManagedObjectState>> states(slots.size());
		std::unordered_map<detail::ManagedObjectState*, std::size_t> state_indices;
		state_indices.reserve(slots.size());
		for (uint32_t i = 0; i < slots.size(); ++i)
		{
			const Slot& slot = slots[i];
			if (!slot.active || !slot.managed)
				continue;
			states[i] = slot.managed_state.lock();
			if (states[i].IsValid())
				state_indices.emplace(states[i].get(), i);
		}

		std::vector<std::size_t> incoming(slots.size());
		for (auto& state : states)
		{
			if (!state.IsValid())
				continue;
			std::erase_if(state->strong_fields, [](const auto& field)
			{
				return !field.second.IsValid() || !field.second->alive.load(std::memory_order_acquire);
			});
			for (const auto& [field, target] : state->strong_fields)
			{
				(void)field;
				if (const auto it = state_indices.find(target.get()); it != state_indices.end())
					++incoming[it->second];
			}
		}

		// Each state has one temporary collector reference plus its internal
		// incoming strong edges. Any additional reference is an external root.
		std::vector<uint8_t> reachable(slots.size());
		std::vector<std::size_t> pending;
		for (std::size_t i = 0; i < states.size(); ++i)
		{
			if (states[i].IsValid() && states[i].use_count() > incoming[i] + 1)
			{
				reachable[i] = 1;
				pending.push_back(i);
			}
		}
		while (!pending.empty())
		{
			const std::size_t owner = pending.back();
			pending.pop_back();
			for (const auto& [field, target] : states[owner]->strong_fields)
			{
				(void)field;
				const auto it = state_indices.find(target.get());
				if (it != state_indices.end() && !reachable[it->second])
				{
					reachable[it->second] = 1;
					pending.push_back(it->second);
				}
			}
		}

		// Clearing outgoing references of unmarked objects breaks unreachable
		// cycles. Marked objects retain all targets reachable through their fields.
		for (std::size_t i = 0; i < states.size(); ++i)
		{
			if (states[i].IsValid() && !reachable[i])
				states[i]->strong_fields.clear();
		}
		states.clear();

		std::size_t destroyed = 0;
		const auto count = slots.size();
		for (uint32_t i = 0; i < count; ++i)
		{
			Slot& slot = slots[i];
			if (!slot.active || !slot.managed)
				continue;
			const ObjectHandle handle{i, slot.generation, runtime_id};
			if (slot.managed_state.expired() && DestroyActor(handle))
				++destroyed;
		}
		return destroyed;
	}

	void ObjectRuntime::Invalidate(uint32_t index)
	{
		Slot& slot = slots[index];
		const ObjectHandle invalidated{ index, slot.generation, runtime_id };
		if (const auto value = object_values.find(invalidated); value != object_values.end())
		{
			object_handles.erase(value->second);
			object_values.erase(value);
		}
		auto state = slot.managed_state.lock();
		if (state.IsValid())
		{
			state->alive.store(false, std::memory_order_release);
			state->strong_fields.clear();
		}
		slot.managed_state.reset();
		tracked_entities.erase(slot.entity);
		slot.entity = wi::ecs::INVALID_ENTITY;
		slot.type = 0;
		slot.active = false;
		slot.started = false;
		slot.managed = false;
		slot.destroy_on_runtime_shutdown = false;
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
		if (slot.started && descriptor != nullptr)
			InvokeLifecycleStop(*registry, *scene, entity, slot.type);

		scene->Entity_Remove(entity);
		Invalidate(handle.index);
		return true;
	}

	bool ObjectRuntime::ReadProperty(ObjectHandle handle, MemberId property, PropertyType expected_property_type,
		uint64_t& value) const
	{
		return ReadProperty(handle, 0, property, expected_property_type, value);
	}

	bool ObjectRuntime::ReadProperty(ObjectHandle handle, TypeId expected_type, MemberId property,
		PropertyType expected_property_type, uint64_t& value) const
	{
		const wi::ecs::Entity entity = Resolve(handle);
		if (entity == wi::ecs::INVALID_ENTITY)
			return false;
		const ActorComponent* actor = scene->gameplay_actors.GetComponent(entity);
		if (expected_type != 0 && !registry->IsA(actor->type_id, expected_type))
			return false;
		const PropertyDescriptor* descriptor = registry->FindProperty(actor->type_id, property);
		const TypeDescriptor* owner = registry->FindPropertyOwner(actor->type_id, property);
		if (descriptor == nullptr || descriptor->type != expected_property_type || owner == nullptr)
			return false;
		void* component = registry->GetComponentAs(*scene, entity, actor->type_id, owner->id);
		if (component == nullptr)
			return false;
		uint64_t read_value = 0;
		if (!descriptor->read(component, read_value) || !ValidPropertyPayload(expected_property_type, read_value))
			return false;
		value = read_value;
		return true;
	}

	bool ObjectRuntime::WriteProperty(ObjectHandle handle, MemberId property, PropertyType expected_property_type,
		uint64_t value)
	{
		return WriteProperty(handle, 0, property, expected_property_type, value);
	}

	bool ObjectRuntime::WriteProperty(ObjectHandle handle, TypeId expected_type, MemberId property,
		PropertyType expected_property_type, uint64_t value)
	{
		if (!ValidPropertyPayload(expected_property_type, value))
			return false;
		const wi::ecs::Entity entity = Resolve(handle);
		if (entity == wi::ecs::INVALID_ENTITY)
			return false;
		const ActorComponent* actor = scene->gameplay_actors.GetComponent(entity);
		if (expected_type != 0 && !registry->IsA(actor->type_id, expected_type))
			return false;
		const PropertyDescriptor* descriptor = registry->FindProperty(actor->type_id, property);
		const TypeDescriptor* owner = registry->FindPropertyOwner(actor->type_id, property);
		if (descriptor == nullptr || descriptor->type != expected_property_type || owner == nullptr)
			return false;
		void* component = registry->GetComponentAs(*scene, entity, actor->type_id, owner->id);
		return component != nullptr && descriptor->write(component, value);
	}

	bool ObjectRuntime::ReadFloat(ObjectHandle handle, MemberId property, float& value) const
	{
		return ReadFloat(handle, 0, property, value);
	}

	bool ObjectRuntime::ReadFloat(ObjectHandle handle, TypeId expected_type, MemberId property, float& value) const
	{
		uint64_t payload = 0;
		if (!ReadProperty(handle, expected_type, property, PropertyType::F32, payload))
			return false;
		value = std::bit_cast<float>(static_cast<uint32_t>(payload));
		return true;
	}

	bool ObjectRuntime::WriteFloat(ObjectHandle handle, MemberId property, float value)
	{
		return WriteFloat(handle, 0, property, value);
	}

	bool ObjectRuntime::WriteFloat(ObjectHandle handle, TypeId expected_type, MemberId property, float value)
	{
		return WriteProperty(handle, expected_type, property, PropertyType::F32,
			std::bit_cast<uint32_t>(value));
	}

	bool ObjectRuntime::Invoke(ObjectHandle handle, MemberId function)
	{
		return Invoke(handle, 0, function);
	}

	bool ObjectRuntime::Invoke(ObjectHandle handle, TypeId expected_type, MemberId function)
	{
		uint64_t ignored = 0;
		return Invoke(handle, expected_type, function, {}, ignored);
	}

	bool ObjectRuntime::Invoke(ObjectHandle handle, TypeId expected_type, MemberId function,
		std::span<const uint64_t> arguments)
	{
		uint64_t ignored = 0;
		return Invoke(handle, expected_type, function, arguments, ignored);
	}

	bool ObjectRuntime::Invoke(ObjectHandle handle, TypeId expected_type, MemberId function,
		std::span<const uint64_t> arguments, uint64_t& result, NativeStringAccess strings)
	{
		const wi::ecs::Entity entity = Resolve(handle);
		if (entity == wi::ecs::INVALID_ENTITY)
			return false;
		const ActorComponent* actor = scene->gameplay_actors.GetComponent(entity);
		if (expected_type != 0 && !registry->IsA(actor->type_id, expected_type))
			return false;
		const FunctionDescriptor* descriptor = registry->FindFunction(actor->type_id, function);
		const TypeDescriptor* owner = registry->FindFunctionOwner(actor->type_id, function);
		if (descriptor == nullptr || owner == nullptr || arguments.size() != descriptor->parameters.size())
			return false;
		for (std::size_t i = 0; i < arguments.size(); ++i)
			if (!ValidFunctionPayload(*this, descriptor->parameters[i], arguments[i], strings))
				return false;
		void* component = registry->GetComponentAs(*scene, entity, actor->type_id, owner->id);
		if (component == nullptr)
			return false;
		uint64_t call_result = 0;
		bool succeeded = false;
		if (descriptor->invoke_component_with_args != nullptr)
			succeeded = descriptor->invoke_component_with_args(component, arguments, call_result);
		else if (descriptor->invoke_with_context != nullptr)
		{
			NativeCallContext context{*this, *registry, *scene, entity, handle, actor->type_id, owner->id, strings};
			succeeded = descriptor->invoke_with_context(context, arguments, call_result);
		}
		else if (descriptor->invoke_with_args != nullptr)
			succeeded = descriptor->invoke_with_args(*scene, entity, arguments, call_result);
		else if (arguments.empty() && descriptor->invoke_component != nullptr)
			succeeded = descriptor->invoke_component(component);
		else if (arguments.empty() && descriptor->invoke != nullptr)
			succeeded = descriptor->invoke(*scene, entity);
		if (!succeeded || (descriptor->has_result &&
			!ValidFunctionPayload(*this, descriptor->result_type, call_result, strings)))
			return false;
		result = call_result;
		return true;
	}

	void ObjectRuntime::Start()
	{
		if (!IsOwnerThread() || started || scene == nullptr || registry == nullptr || runtime_id == 0)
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
			if (descriptor != nullptr)
				InvokeLifecycleStart(*registry, *scene, entity, slot.type);
			slots[i].started = true;
		}
	}

	void ObjectRuntime::Update(float dt)
	{
		if (!IsOwnerThread() || !started || scene == nullptr || registry == nullptr)
			return;
		CollectManagedActors();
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
			if (descriptor != nullptr)
				InvokeLifecycleUpdate(*registry, *scene, entity, slot.type, dt);
		}
	}

	void ObjectRuntime::Stop()
	{
		if (!IsOwnerThread() || !started || scene == nullptr || registry == nullptr)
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
			if (entity != wi::ecs::INVALID_ENTITY && descriptor != nullptr)
				InvokeLifecycleStop(*registry, *scene, entity, slot.type);
		}
	}

	namespace
	{
		void* GetActorComponent(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept
		{
			return scene.gameplay_actors.GetComponent(entity);
		}

		bool ReadMoveSpeed(void* component, uint64_t& value) noexcept
		{
			value = std::bit_cast<uint32_t>(static_cast<ActorComponent*>(component)->move_speed);
			return true;
		}

		bool WriteMoveSpeed(void* component, uint64_t value) noexcept
		{
			if (!ValidPropertyPayload(PropertyType::F32, value))
				return false;
			static_cast<ActorComponent*>(component)->move_speed = std::bit_cast<float>(static_cast<uint32_t>(value));
			return true;
		}

		bool ReadHealth(void* component, uint64_t& value) noexcept
		{
			value = std::bit_cast<uint32_t>(static_cast<ActorComponent*>(component)->health);
			return true;
		}

		bool WriteHealth(void* component, uint64_t value) noexcept
		{
			if (!ValidPropertyPayload(PropertyType::I32, value))
				return false;
			static_cast<ActorComponent*>(component)->health = std::bit_cast<int32_t>(static_cast<uint32_t>(value));
			return true;
		}

		bool ReadEnabled(void* component, uint64_t& value) noexcept
		{
			value = static_cast<ActorComponent*>(component)->enabled ? 1 : 0;
			return true;
		}

		bool WriteEnabled(void* component, uint64_t value) noexcept
		{
			if (!ValidPropertyPayload(PropertyType::Bool, value))
				return false;
			static_cast<ActorComponent*>(component)->enabled = value != 0;
			return true;
		}

		bool ReadScore(void* component, uint64_t& value) noexcept
		{
			value = static_cast<ActorComponent*>(component)->score;
			return true;
		}

		bool WriteScore(void* component, uint64_t value) noexcept
		{
			if (!ValidPropertyPayload(PropertyType::U32, value))
				return false;
			static_cast<ActorComponent*>(component)->score = static_cast<uint32_t>(value);
			return true;
		}

		bool ReadMultiplier(void* component, uint64_t& value) noexcept
		{
			value = std::bit_cast<uint64_t>(static_cast<ActorComponent*>(component)->multiplier);
			return true;
		}

		bool WriteMultiplier(void* component, uint64_t value) noexcept
		{
			if (!ValidPropertyPayload(PropertyType::F64, value))
				return false;
			static_cast<ActorComponent*>(component)->multiplier = std::bit_cast<double>(value);
			return true;
		}

		bool ReadLifetimeTicks(void* component, uint64_t& value) noexcept
		{
			value = std::bit_cast<uint64_t>(static_cast<ActorComponent*>(component)->lifetime_ticks);
			return true;
		}

		bool WriteLifetimeTicks(void* component, uint64_t value) noexcept
		{
			static_cast<ActorComponent*>(component)->lifetime_ticks = std::bit_cast<int64_t>(value);
			return true;
		}

		bool ReadFlags(void* component, uint64_t& value) noexcept
		{
			value = static_cast<ActorComponent*>(component)->flags;
			return true;
		}

		bool WriteFlags(void* component, uint64_t value) noexcept
		{
			static_cast<ActorComponent*>(component)->flags = value;
			return true;
		}

		bool BoostMoveSpeed(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept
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

	namespace
	{
	bool RegisterActorComponentModule(TypeRegistry& registry) noexcept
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
		speed.type = PropertyType::F32;
		speed.read = ReadMoveSpeed;
		speed.write = WriteMoveSpeed;
		if (!registry.RegisterProperty(ACTOR_COMPONENT_TYPE, std::move(speed)))
			return false;

		PropertyDescriptor health;
		health.id = ACTOR_HEALTH_PROPERTY;
		health.name = "health";
		health.type = PropertyType::I32;
		health.read = ReadHealth;
		health.write = WriteHealth;
		if (!registry.RegisterProperty(ACTOR_COMPONENT_TYPE, std::move(health)))
			return false;

		PropertyDescriptor enabled;
		enabled.id = ACTOR_ENABLED_PROPERTY;
		enabled.name = "enabled";
		enabled.type = PropertyType::Bool;
		enabled.read = ReadEnabled;
		enabled.write = WriteEnabled;
		if (!registry.RegisterProperty(ACTOR_COMPONENT_TYPE, std::move(enabled)))
			return false;

		PropertyDescriptor score;
		score.id = ACTOR_SCORE_PROPERTY;
		score.name = "score";
		score.type = PropertyType::U32;
		score.read = ReadScore;
		score.write = WriteScore;
		if (!registry.RegisterProperty(ACTOR_COMPONENT_TYPE, std::move(score)))
			return false;

		PropertyDescriptor multiplier;
		multiplier.id = ACTOR_MULTIPLIER_PROPERTY;
		multiplier.name = "multiplier";
		multiplier.type = PropertyType::F64;
		multiplier.read = ReadMultiplier;
		multiplier.write = WriteMultiplier;
		if (!registry.RegisterProperty(ACTOR_COMPONENT_TYPE, std::move(multiplier)))
			return false;

		PropertyDescriptor lifetime_ticks;
		lifetime_ticks.id = ACTOR_LIFETIME_TICKS_PROPERTY;
		lifetime_ticks.name = "lifetime_ticks";
		lifetime_ticks.type = PropertyType::I64;
		lifetime_ticks.read = ReadLifetimeTicks;
		lifetime_ticks.write = WriteLifetimeTicks;
		if (!registry.RegisterProperty(ACTOR_COMPONENT_TYPE, std::move(lifetime_ticks)))
			return false;

		PropertyDescriptor flags;
		flags.id = ACTOR_FLAGS_PROPERTY;
		flags.name = "flags";
		flags.type = PropertyType::U64;
		flags.read = ReadFlags;
		flags.write = WriteFlags;
		if (!registry.RegisterProperty(ACTOR_COMPONENT_TYPE, std::move(flags)))
			return false;

		FunctionDescriptor boost;
		boost.id = ACTOR_BOOST_SPEED_FUNCTION;
		boost.name = "BoostSpeed";
		boost.invoke = BoostMoveSpeed;
		return registry.RegisterFunction(ACTOR_COMPONENT_TYPE, std::move(boost));
	}
	}

	bool RegisterExampleActorType(TypeRegistry& registry)
	{
		return registry.RegisterModule({ACTOR_COMPONENT_MODULE, "bitforge.gameplay.ActorComponentModule",
			RegisterActorComponentModule});
	}
}
