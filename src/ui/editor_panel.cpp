//
// Created by Vladimir Glushkov on 28.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include "ui/editor_panel.h"

#include <algorithm>
#include <cfloat>
#include <climits>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <variant>
#include <vector>
#include <imgui.h>

namespace {
	using SceneModule::ConeShape;
	using SceneModule::EmitterDesc;
	using SceneModule::EmitterShape;
	using SceneModule::LabelDesc;
	using SceneModule::LineShape;
	using SceneModule::SceneDescription;
	using SceneModule::Seconds;
	using SceneModule::Settings;
	using SceneModule::Style;
	using SceneModule::StyleMap;

	constexpr float kPanelMargin = 8.f;
	constexpr float kOverlayHeight = 120.f; // the stats overlay sits in the top-left corner
	constexpr ImVec2 kEditorSize{380.f, 520.f};
	constexpr float kMinDuration = 0.01f; // s; cooldown and fade must be positive
	constexpr Seconds kDefaultCooldown{1.f};
	constexpr Seconds kDefaultFade{3.f};
	constexpr float kDragSpeed = 0.05f;
	constexpr float kAngleSpeed = 0.01f;
	constexpr ImGuiSliderFlags kClamp = ImGuiSliderFlags_AlwaysClamp;
	constexpr const char* kAngleFormat = "%.3f рад";
	constexpr ImVec4 kErrorColor{1.f, 0.35f, 0.35f, 1.f};

	enum class ItemAction { None, Duplicate, Remove };

	// Why the last save of this document failed, in red
	void drawSaveError(const std::optional<std::string>& error) {
		if (error) {
			ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
			ImGui::TextWrapped("Не сохранено: %s", error->c_str());
			ImGui::PopStyleColor();
		}
	}

	float halfWidth() {
		return (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
	}

	// Drag with a lower bound; true when the value changed
	bool dragFloatMin(const char* label, float* value, float speed, float min, const char* format = "%.2f") {
		return ImGui::DragFloat(label, value, speed, min, FLT_MAX, format, kClamp);
	}

	bool dragSeconds(const char* label, Seconds& value, float min) {
		float seconds = value.count();
		if (!dragFloatMin(label, &seconds, kDragSpeed, min)) {
			return false;
		}
		value = Seconds{seconds};
		return true;
	}

	bool dragVec2(const char* label, glm::vec2& value) {
		return ImGui::DragFloat2(label, &value.x, kDragSpeed, 0.f, 0.f, "%.2f");
	}

	bool angleDrag(const char* label, float& value) {
		return ImGui::DragFloat(label, &value, kAngleSpeed, 0.f, 0.f, kAngleFormat);
	}

	bool textInput(const char* label, std::string& text) {
		char buffer[256];
		std::snprintf(buffer, sizeof(buffer), "%s", text.c_str());
		if (ImGui::InputText(label, buffer, sizeof(buffer))) {
			text = buffer;
			return true;
		}
		return false;
	}

	// An optional duration: a checkbox, and the value while it is set; true when anything changed
	bool optionalSeconds(const char* checkbox, const char* label, std::optional<Seconds>& value, Seconds initial) {
		bool enabled = value.has_value();
		bool changed = false;
		if (ImGui::Checkbox(checkbox, &enabled)) {
			value = enabled ? std::optional(initial) : std::nullopt;
			changed = true;
		}
		if (value) {
			changed |= dragSeconds(label, *value, kMinDuration);
		}
		return changed;
	}

	// Local style names first, then shared ones that are not shadowed
	std::vector<std::string> styleNames(const SceneDescription& scene, const StyleMap& shared) {
		std::vector<std::string> names;
		for (const auto& [name, style]: scene.localStyles) {
			names.push_back(name);
		}
		for (const auto& [name, style]: shared) {
			if (!scene.localStyles.contains(name)) {
				names.push_back(name);
			}
		}
		return names;
	}

	bool styleCombo(std::string& current, const std::vector<std::string>& names) {
		bool changed = false;
		if (ImGui::BeginCombo("Стиль", current.c_str())) {
			for (const std::string& name: names) {
				if (ImGui::Selectable(name.c_str(), name == current) && name != current) {
					current = name;
					changed = true;
				}
			}
			ImGui::EndCombo();
		}
		return changed;
	}

	const char* shapeName(const EmitterShape& shape) {
		return std::holds_alternative<ConeShape>(shape) ? "конус" : "линия";
	}

	// Switching the shape keeps the start point and the direction
	EmitterShape convertShape(const EmitterShape& shape) {
		if (const auto* cone = std::get_if<ConeShape>(&shape)) {
			return LineShape{.from = cone->pos, .to = cone->pos + glm::vec2{0.f, 1.f}, .angle = cone->angle};
		}
		const auto& line = std::get<LineShape>(shape);
		return ConeShape{.pos = line.from, .angle = line.angle};
	}

	bool shapeCombo(EmitterShape& shape) {
		const bool isCone = std::holds_alternative<ConeShape>(shape);
		bool changed = false;
		if (ImGui::BeginCombo("Тип", isCone ? "Конус" : "Линия")) {
			if (ImGui::Selectable("Конус", isCone) && !isCone) {
				shape = convertShape(shape);
				changed = true;
			}
			if (ImGui::Selectable("Линия", !isCone) && isCone) {
				shape = convertShape(shape);
				changed = true;
			}
			ImGui::EndCombo();
		}
		return changed;
	}

	bool drawShapeFields(ConeShape& cone) {
		bool changed = dragVec2("Позиция", cone.pos);
		bool useAim = cone.aim.has_value();
		if (ImGui::Checkbox("Прицел на точку", &useAim)) {
			cone.aim = useAim ? std::optional<glm::vec2>(glm::vec2{0.f}) : std::nullopt;
			changed = true;
		}
		if (cone.aim) {
			changed |= dragVec2("Точка прицела", *cone.aim);
		} else {
			changed |= angleDrag("Угол", cone.angle);
		}
		changed |= dragFloatMin("Разброс", &cone.spread, kAngleSpeed, 0.f, kAngleFormat);
		return changed;
	}

	bool drawShapeFields(LineShape& line) {
		bool changed = dragVec2("Начало", line.from);
		changed |= dragVec2("Конец", line.to);
		changed |= angleDrag("Направление", line.angle);
		return changed;
	}

	// Absent marker = the shape's default; the checkbox sets it explicitly
	bool markerFields(EmitterDesc& e) {
		bool changed = false;
		bool explicitMarker = e.marker.has_value();
		if (ImGui::Checkbox("Свой маркер", &explicitMarker)) {
			e.marker = explicitMarker ? std::optional(SceneModule::showsMarker(e)) : std::nullopt;
			changed = true;
		}
		ImGui::SameLine();
		if (e.marker) {
			changed |= ImGui::Checkbox("Показывать", &*e.marker);
		} else {
			ImGui::TextDisabled(SceneModule::showsMarker(e) ? "(по умолчанию: виден)" : "(по умолчанию: скрыт)");
		}
		return changed;
	}

	// Fields of one emitter; true when anything changed
	bool drawEmitterFields(EmitterDesc& e, const std::vector<std::string>& styles) {
		bool changed = shapeCombo(e.shape);
		changed |= std::visit([](auto& shape) { return drawShapeFields(shape); }, e.shape);
		changed |= ImGui::DragInt("Лучей", &e.rays, 0.2f, 1, INT_MAX, "%d", kClamp);
		changed |= dragSeconds("Старт, с", e.start, 0.f);
		changed |= optionalSeconds("Повтор", "Период, с", e.cooldown, kDefaultCooldown);
		if (!e.cooldown) {
			ImGui::TextDisabled("Изменения применятся после R");
		}
		changed |= styleCombo(e.style, styles);
		changed |= markerFields(e);
		return changed;
	}

	ItemAction drawItemButtons(bool canDuplicate) {
		ItemAction action = ItemAction::None;
		const float width = canDuplicate ? halfWidth() : -1.f;
		if (canDuplicate) {
			if (ImGui::Button("Дублировать", {width, 0.f})) {
				action = ItemAction::Duplicate;
			}
			ImGui::SameLine();
		}
		if (ImGui::Button("Удалить", {width, 0.f})) {
			action = ItemAction::Remove;
		}
		return action;
	}

	void drawEmitters(UiModule::AppController& controller) {
		SceneDescription scene = controller.sceneDoc().data;
		const std::vector<std::string> styles = styleNames(scene, controller.stylesDoc().data);
		bool changed = false;
		std::size_t actionIndex = 0;
		ItemAction action = ItemAction::None;
		for (std::size_t i = 0; i < scene.emitters.size(); ++i) {
			EmitterDesc& e = scene.emitters[i];
			ImGui::PushID(e.id);
			const std::string header =
					"Источник #" + std::to_string(e.id) + " (" + shapeName(e.shape) + ")###emitter";
			if (ImGui::CollapsingHeader(header.c_str())) {
				changed |= drawEmitterFields(e, styles);
				const ItemAction itemAction = drawItemButtons(true);
				if (itemAction != ItemAction::None) {
					action = itemAction;
					actionIndex = i;
				}
			}
			ImGui::PopID();
		}
		if (action == ItemAction::Duplicate) {
			EmitterDesc copy = scene.emitters[actionIndex];
			copy.id = scene.nextEmitterId();
			scene.emitters.insert(scene.emitters.begin() + static_cast<std::ptrdiff_t>(actionIndex) + 1, copy);
			changed = true;
		} else if (action == ItemAction::Remove) {
			scene.emitters.erase(scene.emitters.begin() + static_cast<std::ptrdiff_t>(actionIndex));
			changed = true;
		}
		if (ImGui::Button("Добавить источник", {-1.f, 0.f})) {
			EmitterDesc added;
			added.id = scene.nextEmitterId();
			added.shape = ConeShape{.pos = {-7.f, 0.f}};
			added.rays = 10;
			added.style = scene.emitters.empty() ? SceneModule::kDefaultStyleName : scene.emitters.front().style;
			scene.emitters.push_back(added);
			changed = true;
		}
		if (changed) {
			controller.editScene(std::move(scene));
		}
	}

	void drawLabels(UiModule::AppController& controller) {
		SceneDescription scene = controller.sceneDoc().data;
		bool changed = false;
		int removeIndex = -1;
		for (std::size_t i = 0; i < scene.labels.size(); ++i) {
			LabelDesc& label = scene.labels[i];
			ImGui::PushID(static_cast<int>(i));
			const std::string header = "Метка " + std::to_string(i + 1) + "###label";
			if (ImGui::CollapsingHeader(header.c_str())) {
				changed |= textInput("Текст", label.text);
				changed |= dragVec2("Позиция", label.pos);
				changed |= ImGui::ColorEdit3("Цвет", &label.color.x);
				if (drawItemButtons(false) == ItemAction::Remove) {
					removeIndex = static_cast<int>(i);
				}
			}
			ImGui::PopID();
		}
		if (removeIndex >= 0) {
			scene.labels.erase(scene.labels.begin() + removeIndex);
			changed = true;
		}
		if (ImGui::Button("Добавить метку", {-1.f, 0.f})) {
			LabelDesc added;
			added.text = "Метка";
			scene.labels.push_back(added);
			changed = true;
		}
		if (changed) {
			controller.editScene(std::move(scene));
		}
	}

	void drawSceneTab(UiModule::AppController& controller) {
		drawSaveError(controller.sceneDoc().saveError);
		ImGui::SeparatorText("Источники");
		drawEmitters(controller);
		ImGui::SeparatorText("Метки");
		drawLabels(controller);
	}

	bool drawStyleFields(Style& style) {
		bool changed = ImGui::ColorEdit3("Цвет следа (начало)", &style.trailFrom.x);
		changed |= ImGui::ColorEdit3("Цвет следа (конец)", &style.trailTo.x);
		changed |= ImGui::ColorEdit3("Цвет головы", &style.head.x);
		changed |= dragFloatMin("Ширина", &style.width, kDragSpeed, 0.1f);
		changed |= optionalSeconds("Затухание", "Затухание, с", style.fade, kDefaultFade);
		return changed;
	}

	using StyleScope = UiModule::AppController::StyleScope;

	// Styles tab state that lives between frames. Styles are identified as "local:<name>" or
	// "shared:<name>" (see styleId)
	struct StylesUi {
		std::string openId; // header to open on the next frame (a new or renamed style)
		std::string focusId; // name field to focus on the next frame (a new style)
		std::string renameId; // name field being edited...
		std::string renameText; // ...and its text
		int renameFrame = 0; // the last frame the field was active
		std::string errorId; // the last refused rename...
		std::string error; // ...and why
	};

	StylesUi& stylesUi() {
		static StylesUi ui;
		return ui;
	}

	std::string styleId(StyleScope scope, const std::string& name) {
		return (scope == StyleScope::Scene ? "local:" : "shared:") + name;
	}

	// What the styles tab asked for this frame; applied after the list is drawn, since it changes the list
	struct StyleAction {
		enum class Kind { Rename, Copy, Move, Remove } kind;
		StyleScope scope; // of the style acted on
		std::string name, newName;
	};

	StyleScope otherScope(StyleScope scope) {
		return scope == StyleScope::Scene ? StyleScope::Shared : StyleScope::Scene;
	}

	// A style action as a menu item or a button of `width`, with its tooltip (shown even when disabled)
	bool styleActionItem(bool asMenu, const char* label, bool enabled, const char* tooltip, float width = 0.f) {
		bool clicked;
		if (asMenu) {
			clicked = ImGui::MenuItem(label, nullptr, false, enabled);
		} else {
			ImGui::BeginDisabled(!enabled);
			clicked = ImGui::Button(label, {width, 0.f});
			ImGui::EndDisabled();
		}
		ImGui::SetItemTooltip("%s", tooltip);
		return clicked;
	}

	// Copy, move and remove of one style: buttons under its fields, or the items of its header's context
	// menu. `nameTaken`: the other scope has a style of this name, so copy and move are disabled
	void drawStyleActions(
		StyleScope scope, const std::string& name, bool nameTaken, bool asMenu, std::optional<StyleAction>& action
	) {
		using Kind = StyleAction::Kind;
		const bool toShared = scope == StyleScope::Scene;
		const char* taken = toShared ? "Среди общих уже есть стиль с этим именем" : "В сценарии уже есть стиль с этим именем";
		const float half = asMenu ? 0.f : halfWidth();
		if (styleActionItem(
			asMenu, toShared ? "Скопировать в общие" : "Скопировать в сценарий", !nameTaken,
			nameTaken ? taken : toShared
									? "Стиль станет доступен всем сценариям, этот останется в сценарии"
									: "Копия в сценарии перекроет общий стиль только здесь",
			half
		)) {
			action = StyleAction{Kind::Copy, scope, name, {}};
		}
		if (!asMenu) {
			ImGui::SameLine();
		}
		if (styleActionItem(
			asMenu, toShared ? "Перенести в общие" : "Перенести в сценарий", !nameTaken,
			nameTaken ? taken : toShared
									? "Источники сценария продолжат ссылаться на него по имени"
									: "Другие сценарии с этим стилем потеряют его",
			half
		)) {
			action = StyleAction{Kind::Move, scope, name, {}};
		}
		if (asMenu) {
			ImGui::Separator();
		}
		if (styleActionItem(
			asMenu, "Удалить", true,
			toShared
				? "Источники с этим стилем получат общий стиль с тем же именем или стиль по умолчанию"
				: "Сценарии с этим стилем получат стиль по умолчанию",
			-1.f
		)) {
			action = StyleAction{Kind::Remove, scope, name, {}};
		}
	}

	// Right click on a style header: the same actions as its buttons, also while it is collapsed
	void styleContextMenu(StyleScope scope, const std::string& name, bool nameTaken, std::optional<StyleAction>& action) {
		if (ImGui::BeginPopupContextItem("##styleMenu")) {
			drawStyleActions(scope, name, nameTaken, true, action);
			ImGui::EndPopup();
		}
	}

	// The name of a style as a text field. The name changes only when the field is left (Enter or a
	// click elsewhere), so the style keeps its place and header while typing; Escape restores it.
	// Returns the new name when the field is left
	std::optional<std::string> styleNameField(const std::string& id, const std::string& name) {
		StylesUi& ui = stylesUi();
		std::string text = ui.renameId == id ? ui.renameText : name;
		if (ui.focusId == id) {
			ImGui::SetKeyboardFocusHere();
			ui.focusId.clear();
		}
		textInput("Имя", text);
		std::optional<std::string> result;
		if (ImGui::IsItemActive()) {
			if (ui.renameId != id && ui.errorId == id) {
				ui.errorId.clear(); // a new attempt
			}
			ui.renameId = id;
			ui.renameText = text;
			ui.renameFrame = ImGui::GetFrameCount();
		} else if (ui.renameId == id) {
			// Left this frame: `text` is the typed name, or the old one if Escape reverted it. A field
			// that vanished while active (header or tab closed) drops its text
			if (ui.renameFrame == ImGui::GetFrameCount() - 1) {
				result = text;
			}
			ui.renameId.clear();
		}
		if (ui.errorId == id) {
			ImGui::TextColored(kErrorColor, "%s", ui.error.c_str());
		}
		return result;
	}

	// One style as a collapsing header with its name, fields and action buttons, and a context menu with
	// the same actions; a rename or an action is returned through `action`
	bool drawStyleEntry(
		StyleScope scope, const std::string& name, Style& style, bool nameTaken, std::optional<StyleAction>& action
	) {
		StylesUi& ui = stylesUi();
		const std::string id = styleId(scope, name);
		ImGui::PushID(id.c_str());
		if (ui.openId == id) {
			ImGui::SetNextItemOpen(true);
			ImGui::SetScrollHereY();
			ui.openId.clear();
		}
		const char* where = scope == StyleScope::Scene ? " (сценарий)" : " (общий)";
		bool changed = false;
		const bool open = ImGui::CollapsingHeader((name + where + "###style").c_str());
		styleContextMenu(scope, name, nameTaken, action);
		if (open) {
			if (auto newName = styleNameField(id, name); newName && *newName != name) {
				action = StyleAction{StyleAction::Kind::Rename, scope, name, *newName};
			}
			changed = drawStyleFields(style);
			drawStyleActions(scope, name, nameTaken, false, action);
		}
		ImGui::PopID();
		return changed;
	}

	void addStyle(UiModule::AppController& controller, StyleScope scope) {
		StylesUi& ui = stylesUi();
		const std::string name = controller.addStyle(scope);
		ui.openId = ui.focusId = styleId(scope, name);
	}

	void applyStyleAction(UiModule::AppController& controller, const StyleAction& action) {
		StylesUi& ui = stylesUi();
		const std::string sourceId = styleId(action.scope, action.name);
		std::optional<std::string> error;
		switch (action.kind) {
			case StyleAction::Kind::Remove:
				error = controller.removeStyle(action.scope, action.name);
				break;
			case StyleAction::Kind::Rename:
				error = controller.renameStyle(action.scope, action.name, action.newName);
				if (!error) {
					ui.openId = styleId(action.scope, action.newName); // the header id follows the name
				}
				break;
			case StyleAction::Kind::Copy:
			case StyleAction::Kind::Move:
				error = action.kind == StyleAction::Kind::Copy
							? controller.copyStyle(action.scope, action.name)
							: controller.moveStyle(action.scope, action.name);
				if (!error) {
					ui.openId = styleId(otherScope(action.scope), action.name);
				}
				break;
		}
		if (error) {
			ui.errorId = sourceId;
			ui.error = std::move(*error);
		} else if (ui.errorId == sourceId) {
			ui.errorId.clear();
		}
	}

	// Row of buttons above the scrolling list of styles
	void drawStylesToolbar(UiModule::AppController& controller) {
		const float half = halfWidth();
		if (ImGui::Button("+ Стиль сценария", {half, 0.f})) {
			addStyle(controller, StyleScope::Scene);
		}
		ImGui::SetItemTooltip("Сохраняется со сценарием, перекрывает общий стиль с тем же именем");
		ImGui::SameLine();
		if (ImGui::Button("+ Общий стиль", {half, 0.f})) {
			addStyle(controller, StyleScope::Shared);
		}
		ImGui::SetItemTooltip("Сохраняется в config/styles.toml, доступен всем сценариям");
		ImGui::Separator();
	}

	void drawStylesTab(UiModule::AppController& controller) {
		drawSaveError(controller.stylesDoc().saveError);
		SceneDescription scene = controller.sceneDoc().data;
		StyleMap shared = controller.stylesDoc().data;
		bool sceneChanged = false;
		bool sharedChanged = false;
		std::optional<StyleAction> action;
		for (auto& [name, style]: scene.localStyles) {
			sceneChanged |= drawStyleEntry(StyleScope::Scene, name, style, shared.contains(name), action);
		}
		for (auto& [name, style]: shared) {
			sharedChanged |= drawStyleEntry(StyleScope::Shared, name, style, scene.localStyles.contains(name), action);
		}
		if (scene.localStyles.empty() && shared.empty()) {
			ImGui::TextDisabled("Стилей нет.");
		}
		if (sceneChanged) {
			controller.editScene(std::move(scene));
		}
		if (sharedChanged) {
			controller.editStyles(std::move(shared));
		}
		if (action) {
			applyStyleAction(controller, *action);
		}
		ImGui::Separator();
		ImGui::TextDisabled("Стили сценария сохраняются вместе со сценарием.");
		if (ImGui::Button("Сохранить стили", {-1.f, 0.f})) {
			controller.saveStyles();
		}
	}

	void drawSettingsTab(UiModule::AppController& controller) {
		drawSaveError(controller.settingsDoc().saveError);
		Settings settings = controller.settingsDoc().data;
		bool changed = false;
		ImGui::SeparatorText("Мир");
		changed |= dragFloatMin("Полуширина", &settings.world.halfWidth, kDragSpeed, 0.1f);
		changed |= dragFloatMin("Полувысота", &settings.world.halfHeight, kDragSpeed, 0.1f);
		changed |= dragFloatMin("Макс. расстояние", &settings.world.maxDistance, kDragSpeed, 0.1f);
		ImGui::SeparatorText("Симуляция");
		changed |= dragFloatMin("dlambda", &settings.simulation.dlambda, 0.001f, 0.001f, "%.4f");
		changed |= ImGui::DragInt("Шагов в секунду", &settings.simulation.stepsPerSecond, 1.f, 1, INT_MAX, "%d", kClamp);
		changed |= ImGui::DragInt("Макс. лучей", &settings.simulation.maxRays, 10.f, 1, INT_MAX, "%d", kClamp);
		ImGui::SeparatorText("Вид");
		changed |= ImGui::DragInt("Звёзд", &settings.view.stars, 1.f, 0, INT_MAX, "%d", kClamp);
		changed |= textInput("Сценарий по умолчанию", settings.view.defaultScenario);
		if (changed) {
			controller.editSettings(std::move(settings));
		}
		ImGui::Separator();
		if (ImGui::Button("Сохранить настройки", {-1.f, 0.f})) {
			controller.saveSettings();
		}
	}

	// Tab label with an asterisk while the document is dirty; the part after ### keeps the ID stable
	std::string tabLabel(const char* title, bool dirty, const char* id) {
		return std::string(title) + (dirty ? " *" : "") + "###" + id;
	}

	// The tab's contents in a child that fills the rest of the window and scrolls on its own, so the
	// tabs (and anything drawn before) stay in place
	template<class Draw>
	void scrollingContent(Draw draw) {
		if (ImGui::BeginChild("##content")) {
			draw();
		}
		ImGui::EndChild();
	}
} // namespace

void UiModule::drawEditorPanel(AppController& controller) {
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(
		{viewport->WorkPos.x + kPanelMargin, viewport->WorkPos.y + kOverlayHeight},
		ImGuiCond_FirstUseEver
	);
	ImGui::SetNextWindowSize(kEditorSize, ImGuiCond_FirstUseEver);
	if (ImGui::Begin("Редактор", nullptr, ImGuiWindowFlags_NoSavedSettings)) {
		if (ImGui::BeginTabBar("##editorTabs")) {
			if (ImGui::BeginTabItem(tabLabel("Сцена", controller.sceneDoc().dirty(), "scene").c_str())) {
				scrollingContent([&] { drawSceneTab(controller); });
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem(tabLabel("Стили", controller.stylesDoc().dirty(), "styles").c_str())) {
				drawStylesToolbar(controller);
				scrollingContent([&] { drawStylesTab(controller); });
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem(tabLabel("Настройки", controller.settingsDoc().dirty(), "settings").c_str())) {
				scrollingContent([&] { drawSettingsTab(controller); });
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
	}
	ImGui::End();
}
