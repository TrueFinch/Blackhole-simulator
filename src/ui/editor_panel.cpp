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
	constexpr const char* kAngleFormat = "%.3f rad";
	constexpr ImVec4 kErrorColor{1.f, 0.35f, 0.35f, 1.f};

	enum class ItemAction { None, Duplicate, Remove };

	// Why the last save of this document failed, in red
	void drawSaveError(const std::optional<std::string>& error) {
		if (error) {
			ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
			ImGui::TextWrapped("Not saved: %s", error->c_str());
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
		if (ImGui::BeginCombo("Style", current.c_str())) {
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
		return std::holds_alternative<ConeShape>(shape) ? "cone" : "line";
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
		if (ImGui::BeginCombo("Type", isCone ? "Cone" : "Line")) {
			if (ImGui::Selectable("Cone", isCone) && !isCone) {
				shape = convertShape(shape);
				changed = true;
			}
			if (ImGui::Selectable("Line", !isCone) && isCone) {
				shape = convertShape(shape);
				changed = true;
			}
			ImGui::EndCombo();
		}
		return changed;
	}

	bool drawShapeFields(ConeShape& cone) {
		bool changed = dragVec2("Position", cone.pos);
		bool useAim = cone.aim.has_value();
		if (ImGui::Checkbox("Aim at a point", &useAim)) {
			cone.aim = useAim ? std::optional<glm::vec2>(glm::vec2{0.f}) : std::nullopt;
			changed = true;
		}
		if (cone.aim) {
			changed |= dragVec2("Aim point", *cone.aim);
		} else {
			changed |= angleDrag("Angle", cone.angle);
		}
		changed |= dragFloatMin("Spread", &cone.spread, kAngleSpeed, 0.f, kAngleFormat);
		return changed;
	}

	bool drawShapeFields(LineShape& line) {
		bool changed = dragVec2("From", line.from);
		changed |= dragVec2("To", line.to);
		changed |= angleDrag("Direction", line.angle);
		return changed;
	}

	// Absent marker = the shape's default; the checkbox sets it explicitly
	bool markerFields(EmitterDesc& e) {
		bool changed = false;
		bool explicitMarker = e.marker.has_value();
		if (ImGui::Checkbox("Own marker", &explicitMarker)) {
			e.marker = explicitMarker ? std::optional(SceneModule::showsMarker(e)) : std::nullopt;
			changed = true;
		}
		ImGui::SameLine();
		if (e.marker) {
			changed |= ImGui::Checkbox("Show", &*e.marker);
		} else {
			ImGui::TextDisabled(SceneModule::showsMarker(e) ? "(default: shown)" : "(default: hidden)");
		}
		return changed;
	}

	// Fields of one emitter; true when anything changed
	bool drawEmitterFields(EmitterDesc& e, const std::vector<std::string>& styles) {
		bool changed = shapeCombo(e.shape);
		changed |= std::visit([](auto& shape) { return drawShapeFields(shape); }, e.shape);
		changed |= ImGui::DragInt("Rays", &e.rays, 0.2f, 1, INT_MAX, "%d", kClamp);
		changed |= dragSeconds("Start, s", e.start, 0.f);
		changed |= optionalSeconds("Repeat", "Period, s", e.cooldown, kDefaultCooldown);
		if (!e.cooldown) {
			ImGui::TextDisabled("Changes apply after R");
		}
		changed |= styleCombo(e.style, styles);
		changed |= markerFields(e);
		return changed;
	}

	ItemAction drawItemButtons(bool canDuplicate) {
		ItemAction action = ItemAction::None;
		const float width = canDuplicate ? halfWidth() : -1.f;
		if (canDuplicate) {
			if (ImGui::Button("Duplicate", {width, 0.f})) {
				action = ItemAction::Duplicate;
			}
			ImGui::SameLine();
		}
		if (ImGui::Button("Remove", {width, 0.f})) {
			action = ItemAction::Remove;
		}
		return action;
	}

	// Right click on an emitter or label header: the same actions as its buttons, also while it is collapsed
	ItemAction itemContextMenu(bool canDuplicate) {
		ItemAction action = ItemAction::None;
		if (ImGui::BeginPopupContextItem("##itemMenu")) {
			if (canDuplicate && ImGui::MenuItem("Duplicate")) {
				action = ItemAction::Duplicate;
			}
			if (ImGui::MenuItem("Remove")) {
				action = ItemAction::Remove;
			}
			ImGui::EndPopup();
		}
		return action;
	}

	// Scene tab state between frames: the header to open (and scroll to) on the next frame, e.g. a new item
	struct SceneUi {
		int openEmitterId = -1;
		int openLabel = -1; // index
	};

	SceneUi& sceneUi() {
		static SceneUi ui;
		return ui;
	}

	// SetNextItemOpen + scroll for the header about to be drawn if it is the one to open
	void openIfRequested(int& requested, int current) {
		if (requested == current) {
			ImGui::SetNextItemOpen(true);
			ImGui::SetScrollHereY();
			requested = -1;
		}
	}

	void addEmitter(UiModule::AppController& controller) {
		SceneDescription scene = controller.sceneDoc().data;
		EmitterDesc added;
		added.id = scene.nextEmitterId();
		added.shape = ConeShape{.pos = {-7.f, 0.f}};
		added.rays = 10;
		added.style = scene.emitters.empty() ? SceneModule::kDefaultStyleName : scene.emitters.front().style;
		scene.emitters.push_back(added);
		sceneUi().openEmitterId = added.id;
		controller.editScene(std::move(scene));
	}

	void addLabel(UiModule::AppController& controller) {
		SceneDescription scene = controller.sceneDoc().data;
		LabelDesc added;
		added.text = "Label";
		scene.labels.push_back(added);
		sceneUi().openLabel = static_cast<int>(scene.labels.size()) - 1;
		controller.editScene(std::move(scene));
	}

	// Save button of a tab, disabled while the document has nothing to save; true when clicked
	bool saveButton(bool dirty, const ImVec2& size, const char* what = nullptr) {
		ImGui::BeginDisabled(!dirty);
		const bool clicked = ImGui::Button("Save", size);
		ImGui::EndDisabled();
		if (what) {
			ImGui::SetItemTooltip("%s\nCtrl+S on this tab; Ctrl+Shift+S saves everything", what);
		} else {
			ImGui::SetItemTooltip("Ctrl+S on this tab; Ctrl+Shift+S saves everything");
		}
		return clicked;
	}

	// Row of buttons above the scrolling scene contents
	void drawSceneToolbar(UiModule::AppController& controller, UiModule::UiState& state) {
		const float half = halfWidth();
		if (saveButton(controller.sceneDoc().dirty(), {half, 0.f}, "Saves the scenario file with its own styles")) {
			UiModule::requestSave(controller, state, false);
		}
		ImGui::SameLine();
		if (ImGui::Button("Save as...", {half, 0.f})) {
			state.openSaveAs = true;
			state.saveAsOverwrite = false;
			state.saveAsName = controller.currentScenario();
		}
		if (ImGui::Button("+ Emitter", {half, 0.f})) {
			addEmitter(controller);
		}
		ImGui::SameLine();
		if (ImGui::Button("+ Label", {half, 0.f})) {
			addLabel(controller);
		}
		ImGui::Separator();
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
			openIfRequested(sceneUi().openEmitterId, e.id);
			const std::string header =
					"Emitter #" + std::to_string(e.id) + " (" + shapeName(e.shape) + ")###emitter";
			const bool open = ImGui::CollapsingHeader(header.c_str());
			ItemAction itemAction = itemContextMenu(true);
			if (open) {
				changed |= drawEmitterFields(e, styles);
				if (const ItemAction button = drawItemButtons(true); button != ItemAction::None) {
					itemAction = button;
				}
			}
			if (itemAction != ItemAction::None) {
				action = itemAction;
				actionIndex = i;
			}
			ImGui::PopID();
		}
		if (action == ItemAction::Duplicate) {
			EmitterDesc copy = scene.emitters[actionIndex];
			copy.id = scene.nextEmitterId();
			scene.emitters.insert(scene.emitters.begin() + static_cast<std::ptrdiff_t>(actionIndex) + 1, copy);
			sceneUi().openEmitterId = copy.id;
			changed = true;
		} else if (action == ItemAction::Remove) {
			scene.emitters.erase(scene.emitters.begin() + static_cast<std::ptrdiff_t>(actionIndex));
			changed = true;
		}
		if (scene.emitters.empty()) {
			ImGui::TextDisabled("No emitters.");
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
			openIfRequested(sceneUi().openLabel, static_cast<int>(i));
			const std::string header = "Label " + std::to_string(i + 1) + "###label";
			const bool open = ImGui::CollapsingHeader(header.c_str());
			ItemAction itemAction = itemContextMenu(false);
			if (open) {
				changed |= textInput("Text", label.text);
				changed |= dragVec2("Position", label.pos);
				changed |= ImGui::ColorEdit3("Color", &label.color.x);
				if (drawItemButtons(false) == ItemAction::Remove) {
					itemAction = ItemAction::Remove;
				}
			}
			if (itemAction == ItemAction::Remove) {
				removeIndex = static_cast<int>(i);
			}
			ImGui::PopID();
		}
		if (removeIndex >= 0) {
			scene.labels.erase(scene.labels.begin() + removeIndex);
			changed = true;
		}
		if (scene.labels.empty()) {
			ImGui::TextDisabled("No labels.");
		}
		if (changed) {
			controller.editScene(std::move(scene));
		}
	}

	void drawSceneTab(UiModule::AppController& controller) {
		drawSaveError(controller.sceneDoc().saveError);
		ImGui::SeparatorText("Emitters");
		drawEmitters(controller);
		ImGui::SeparatorText("Labels");
		drawLabels(controller);
	}

	bool drawStyleFields(Style& style) {
		bool changed = ImGui::ColorEdit3("Trail color (from)", &style.trailFrom.x);
		changed |= ImGui::ColorEdit3("Trail color (to)", &style.trailTo.x);
		changed |= ImGui::ColorEdit3("Head color", &style.head.x);
		changed |= dragFloatMin("Width", &style.width, kDragSpeed, 0.1f);
		changed |= optionalSeconds("Fade", "Fade, s", style.fade, kDefaultFade);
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
		const char* taken = toShared ? "A shared style with this name already exists" : "The scenario already has a style with this name";
		const float half = asMenu ? 0.f : halfWidth();
		if (styleActionItem(
			asMenu, toShared ? "Copy to shared" : "Copy to scenario", !nameTaken,
			nameTaken ? taken : toShared
									? "The style becomes available to all scenarios; this one stays in the scenario"
									: "The copy in the scenario overrides the shared style only here",
			half
		)) {
			action = StyleAction{Kind::Copy, scope, name, {}};
		}
		if (!asMenu) {
			ImGui::SameLine();
		}
		if (styleActionItem(
			asMenu, toShared ? "Move to shared" : "Move to scenario", !nameTaken,
			nameTaken ? taken : toShared
									? "The scenario's emitters keep referring to it by name"
									: "Other scenarios using this style will lose it",
			half
		)) {
			action = StyleAction{Kind::Move, scope, name, {}};
		}
		if (asMenu) {
			ImGui::Separator();
		}
		if (styleActionItem(
			asMenu, "Remove", true,
			toShared
				? "Emitters using it get the shared style of the same name or the default style"
				: "Scenarios using it get the default style",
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
		textInput("Name", text);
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
		const char* where = scope == StyleScope::Scene ? " (scenario)" : " (shared)";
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
		if (saveButton(controller.stylesDoc().dirty(), {-1.f, 0.f},
					"Saves the shared styles (config/styles.toml); scenario styles are saved with the scenario")) {
			controller.saveStyles();
		}
		const float half = halfWidth();
		if (ImGui::Button("+ Scenario style", {half, 0.f})) {
			addStyle(controller, StyleScope::Scene);
		}
		ImGui::SetItemTooltip("Saved with the scenario, overrides a shared style of the same name");
		ImGui::SameLine();
		if (ImGui::Button("+ Shared style", {half, 0.f})) {
			addStyle(controller, StyleScope::Shared);
		}
		ImGui::SetItemTooltip("Saved to config/styles.toml, available to all scenarios");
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
			ImGui::TextDisabled("No styles.");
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
	}

	void drawSettingsTab(UiModule::AppController& controller) {
		drawSaveError(controller.settingsDoc().saveError);
		Settings settings = controller.settingsDoc().data;
		bool changed = false;
		ImGui::SeparatorText("World");
		changed |= dragFloatMin("Half width", &settings.world.halfWidth, kDragSpeed, 0.1f);
		changed |= dragFloatMin("Half height", &settings.world.halfHeight, kDragSpeed, 0.1f);
		changed |= dragFloatMin("Max distance", &settings.world.maxDistance, kDragSpeed, 0.1f);
		ImGui::SeparatorText("Simulation");
		changed |= dragFloatMin("dlambda", &settings.simulation.dlambda, 0.001f, 0.001f, "%.4f");
		changed |= ImGui::DragInt("Steps per second", &settings.simulation.stepsPerSecond, 1.f, 1, INT_MAX, "%d", kClamp);
		changed |= ImGui::DragInt("Max rays", &settings.simulation.maxRays, 10.f, 1, INT_MAX, "%d", kClamp);
		ImGui::SeparatorText("View");
		changed |= ImGui::DragInt("Stars", &settings.view.stars, 1.f, 0, INT_MAX, "%d", kClamp);
		changed |= textInput("Default scenario", settings.view.defaultScenario);
		if (changed) {
			controller.editSettings(std::move(settings));
		}
	}

	void drawSettingsToolbar(UiModule::AppController& controller) {
		if (saveButton(controller.settingsDoc().dirty(), {-1.f, 0.f}, "Saves config/settings.toml")) {
			controller.saveSettings();
		}
		ImGui::Separator();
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

void UiModule::drawEditorPanel(AppController& controller, UiState& state) {
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(
		{viewport->WorkPos.x + kPanelMargin, viewport->WorkPos.y + kOverlayHeight},
		ImGuiCond_FirstUseEver
	);
	ImGui::SetNextWindowSize(kEditorSize, ImGuiCond_FirstUseEver);
	if (ImGui::Begin("Editor")) {
		if (ImGui::BeginTabBar("##editorTabs")) {
			if (ImGui::BeginTabItem(tabLabel("Scene", controller.sceneDoc().dirty(), "scene").c_str())) {
				state.editorTab = UiState::EditorTab::Scene;
				drawSceneToolbar(controller, state);
				scrollingContent([&] { drawSceneTab(controller); });
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem(tabLabel("Styles", controller.stylesDoc().dirty(), "styles").c_str())) {
				state.editorTab = UiState::EditorTab::Styles;
				drawStylesToolbar(controller);
				scrollingContent([&] { drawStylesTab(controller); });
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem(tabLabel("Settings", controller.settingsDoc().dirty(), "settings").c_str())) {
				state.editorTab = UiState::EditorTab::Settings;
				drawSettingsToolbar(controller);
				scrollingContent([&] { drawSettingsTab(controller); });
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
	}
	ImGui::End();
}
