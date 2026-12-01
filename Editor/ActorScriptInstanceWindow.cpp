#include "stdafx.h"
#include "ActorScriptInstanceWindow.h"
#include "ActorScriptValues.h"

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
				bitforge::editor::WriteActorScriptValue(text, variable);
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
