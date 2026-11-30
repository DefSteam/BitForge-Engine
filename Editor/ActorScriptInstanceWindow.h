#pragma once

class EditorComponent;

class ActorScriptInstanceWindow : public wi::gui::Window
{
public:
	void Create(EditorComponent* editor);
	void SetEntity(wi::ecs::Entity entity);
	void Update(const wi::Canvas& canvas, float dt) override;
	void ResizeLayout() override;

	EditorComponent* editor = nullptr;
	wi::ecs::Entity entity = wi::ecs::INVALID_ENTITY;
	wi::gui::Label valuesLabel;

private:
	void RefreshValues();
};
