#include "stdafx.h"
#include "ActorScriptInstanceWindow.h"

#include <bit>
#include <iomanip>
#include <limits>
#include <sstream>

using namespace wi::scene;

void ActorScriptInstanceWindow::Create(EditorComponent* _editor)
{
	editor = _editor;
	wi::gui::Window::Create("BitForge Script Instance",
		wi::gui::Window::WindowControls::COLLAPSE | wi::gui::Window::WindowControls::FIT_ALL_WIDGETS_VERTICAL);
	SetSize(XMFLOAT2(520, 140));
	valuesLabel.Create("");
	valuesLabel.SetFitTextEnabled(true);
	AddWidget(&valuesLabel);
	SetMinimized(true);
	SetVisible(false);
}

void ActorScriptInstanceWindow::SetEntity(wi::ecs::Entity value)
{
	entity = value;
	RefreshValues();
}

void ActorScriptInstanceWindow::Update(const wi::Canvas& canvas, float dt)
{
	RefreshValues();
	wi::gui::Window::Update(canvas, dt);
}

void ActorScriptInstanceWindow::RefreshValues()
{
	std::ostringstream text;
	const auto* component = entity == wi::ecs::INVALID_ENTITY ? nullptr :
		editor->GetCurrentScene().actor_scripts.GetComponent(entity);
	if (component == nullptr)
	{
		text << "No BitForge actor script is attached to this entity.";
	}
	else
	{
		text << "Scene asset ID: " << component->asset;
		if (component->variables.empty())
		{
			text << "\nNo instance values are stored. Missing values receive compiled class defaults when ScriptWorld starts.";
		}
		else
		{
			text << "\nValues stored in this authored scene:";
			for (const auto& variable : component->variables)
			{
				const auto name = editor->graphWorkspace.MemberName(component->asset, variable.id);
				text << "\n  " << (name.empty() ? "member" : name) << " (#" << variable.id << ") ";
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
				default:
					text << "unknown type";
					break;
				}
			}
		}
		const auto live_values = editor->graphWorkspace.DebugInstanceValues(component->asset);
		if (!live_values.empty())
			text << "\n\n" << live_values;
	}
	valuesLabel.SetText(text.str());
}

void ActorScriptInstanceWindow::ResizeLayout()
{
	wi::gui::Window::ResizeLayout();
	layout.margin_left = 4;
	layout.add_fullwidth(valuesLabel);
}
