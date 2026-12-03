#pragma once

#include "wiGameplay.h"

#include <bit>
#include <iomanip>
#include <limits>
#include <ostream>

namespace bitforge::editor
{
	template<typename Field>
	inline void WriteActorScriptLeaf(std::ostream& text, const Field& variable)
	{
		switch (variable.type)
		{
		case wi::gameplay::ActorScriptComponent::VariableType::Bool:
			text << "bool = " << (variable.value == 0 ? "false" : variable.value == 1 ? "true" : "<invalid>");
			break;
		case wi::gameplay::ActorScriptComponent::VariableType::I32:
			text << "i32 = " << std::bit_cast<int32_t>(static_cast<uint32_t>(variable.value));
			break;
		case wi::gameplay::ActorScriptComponent::VariableType::U32:
			text << "u32 = " << static_cast<uint32_t>(variable.value);
			break;
		case wi::gameplay::ActorScriptComponent::VariableType::I64:
			text << "i64 = " << std::bit_cast<int64_t>(variable.value);
			break;
		case wi::gameplay::ActorScriptComponent::VariableType::U64:
			text << "u64 = " << variable.value;
			break;
		case wi::gameplay::ActorScriptComponent::VariableType::F32:
			text << "f32 = " << std::setprecision(7) <<
				std::bit_cast<float>(static_cast<uint32_t>(variable.value));
			break;
		case wi::gameplay::ActorScriptComponent::VariableType::F64:
			text << "f64 = " << std::setprecision(std::numeric_limits<double>::max_digits10) <<
				std::bit_cast<double>(variable.value);
			break;
		case wi::gameplay::ActorScriptComponent::VariableType::String:
			text << "string = " << std::quoted(variable.text);
			break;
		case wi::gameplay::ActorScriptComponent::VariableType::Enum:
			text << "enum:" << variable.enum_type << " = " << variable.value;
			break;
		case wi::gameplay::ActorScriptComponent::VariableType::Object:
			text << "object = " << (variable.value == wi::ecs::INVALID_ENTITY ? "null" :
				"entity:" + std::to_string(variable.value));
			break;
		default:
			text << "unknown type";
			break;
		}
	}

	template<typename Field>
	inline void WriteActorScriptValue(std::ostream& text, const Field& variable, size_t depth = 1)
	{
		if (variable.type != wi::gameplay::ActorScriptComponent::VariableType::Struct)
		{
			WriteActorScriptLeaf(text, variable);
			return;
		}
		if (depth > wi::gameplay::ActorScriptComponent::MaxStructDepth)
		{
			text << "<invalid struct depth>";
			return;
		}
		text << "struct:" << variable.struct_type << " = {";
		for (std::size_t i = 0; i < variable.fields.size(); ++i)
		{
			const auto& field = variable.fields[i];
			text << (i == 0 ? "" : ", ") << '#' << field.id << ' ';
			WriteActorScriptValue(text, field, depth + 1);
		}
		text << '}';
	}
}
