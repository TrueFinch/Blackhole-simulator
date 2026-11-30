//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include "ui/control_panel.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>
#include <imgui.h>

namespace {
	constexpr ImVec4 kErrorColor{1.f, 0.35f, 0.35f, 1.f};
	constexpr ImVec4 kWarningColor{1.f, 0.85f, 0.3f, 1.f};
	constexpr float kPanelMargin = 8.f;
	constexpr float kPanelWidth = 300.f;
	constexpr std::size_t kWarningsCollapseThreshold = 3;
	constexpr const char* kConfirmPopup = "Unsaved changes";
	constexpr const char* kCommentsPopup = "Comments will be lost";
	constexpr const char* kSaveAsPopup = "Save as";
	constexpr const char* kNewScenarioPopup = "New scenario";

	// Button with a tooltip naming its hotkey; true when clicked
	bool buttonWithKey(const char* label, const char* key) {
		const bool clicked = ImGui::Button(label);
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("%s", key);
		}
		return clicked;
	}

	void drawScenarioCombo(UiModule::AppController& controller, UiModule::UiState& state) {
		const std::string& current = controller.currentScenario();
		std::string preview = current.empty() ? "(no scenario)" : current;
		if (controller.sceneDoc().dirty()) {
			preview += " *";
		}
		const char* newLabel = "New...";
		const ImGuiStyle& style = ImGui::GetStyle();
		const float newWidth = ImGui::CalcTextSize(newLabel).x + 2.f * style.FramePadding.x;
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - newWidth - style.ItemSpacing.x);
		if (ImGui::BeginCombo("##scenario", preview.c_str())) {
			const std::vector<std::string> names = controller.scenarioNames();
			for (const std::string& name: names) {
				if (ImGui::Selectable(name.c_str(), name == current) && name != current) {
					UiModule::requestSelectScenario(controller, state, name);
				}
			}
			ImGui::EndCombo();
		}
		ImGui::SameLine();
		if (ImGui::Button(newLabel)) {
			state.openNewScenario = true;
			state.newScenarioName.clear();
		}
		ImGui::SetItemTooltip("Create an empty scenario and switch to it");
	}

	void drawConfirmModal(UiModule::AppController& controller, UiModule::UiState& state) {
		if (state.openConfirm) {
			ImGui::OpenPopup(kConfirmPopup);
			state.openConfirm = false;
		}
		if (ImGui::BeginPopupModal(kConfirmPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::Text("The scenario has unsaved changes.");
			if (ImGui::Button("Save")) {
				ImGui::CloseCurrentPopup();
				UiModule::requestSave(controller, state, true);
			}
			ImGui::SameLine();
			if (ImGui::Button("Don't save")) {
				ImGui::CloseCurrentPopup();
				UiModule::performPending(controller, state);
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel")) {
				ImGui::CloseCurrentPopup();
				state.pending = UiModule::UiState::Pending::None;
			}
			ImGui::EndPopup();
		}
	}

	void drawCommentsModal(UiModule::AppController& controller, UiModule::UiState& state) {
		if (state.openCommentsWarning) {
			ImGui::OpenPopup(kCommentsPopup);
			state.openCommentsWarning = false;
		}
		if (ImGui::BeginPopupModal(kCommentsPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::Text("Comments in the file will be lost. Continue?");
			if (ImGui::Button("Yes")) {
				ImGui::CloseCurrentPopup();
				UiModule::finishSave(controller, state, state.commentsContinuesPending);
			}
			ImGui::SameLine();
			if (ImGui::Button("No")) {
				ImGui::CloseCurrentPopup();
				state.pending = UiModule::UiState::Pending::None;
			}
			ImGui::EndPopup();
		}
	}

	void drawSaveAsModal(UiModule::AppController& controller, UiModule::UiState& state) {
		if (state.openSaveAs) {
			ImGui::OpenPopup(kSaveAsPopup);
			state.openSaveAs = false;
		}
		if (!ImGui::BeginPopupModal(kSaveAsPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			return;
		}
		if (state.saveAsOverwrite) {
			ImGui::Text("The file exists. Overwrite?");
		} else {
			char buffer[128];
			std::snprintf(buffer, sizeof(buffer), "%s", state.saveAsName.c_str());
			if (ImGui::InputText("Name", buffer, sizeof(buffer))) {
				state.saveAsName = buffer;
			}
		}
		if (controller.lastError()) {
			ImGui::TextColored(kErrorColor, "%s", controller.lastError()->c_str());
		}
		if (ImGui::Button(state.saveAsOverwrite ? "Overwrite" : "Save")) {
			const std::vector<std::string> names = controller.scenarioNames();
			const bool exists = std::ranges::find(names, state.saveAsName) != names.end();
			if (exists && !state.saveAsOverwrite) {
				state.saveAsOverwrite = true;
			} else if (controller.saveScenarioAs(state.saveAsName)) {
				ImGui::CloseCurrentPopup();
			} else {
				state.saveAsOverwrite = false;
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	void drawNewScenarioModal(UiModule::AppController& controller, UiModule::UiState& state) {
		if (state.openNewScenario) {
			ImGui::OpenPopup(kNewScenarioPopup);
			state.openNewScenario = false;
		}
		if (!ImGui::BeginPopupModal(kNewScenarioPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			return;
		}
		char buffer[128];
		std::snprintf(buffer, sizeof(buffer), "%s", state.newScenarioName.c_str());
		if (ImGui::IsWindowAppearing()) {
			ImGui::SetKeyboardFocusHere();
		}
		if (ImGui::InputText("Name", buffer, sizeof(buffer))) {
			state.newScenarioName = buffer;
		}
		const std::string& name = state.newScenarioName;
		const std::vector<std::string> names = controller.scenarioNames();
		const bool taken = std::ranges::find(names, name) != names.end();
		const bool valid = UiModule::validScenarioName(name);
		if (taken) {
			ImGui::TextColored(kErrorColor, "A scenario with this name exists");
		} else if (!name.empty() && !valid) {
			ImGui::TextColored(kErrorColor, "Not a valid file name");
		}
		ImGui::BeginDisabled(taken || !valid);
		if (ImGui::Button("Create")) {
			ImGui::CloseCurrentPopup();
			UiModule::requestNewScenario(controller, state, name);
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	void drawMessages(const UiModule::AppController& controller) {
		for (const std::string& error: controller.configErrors()) {
			ImGui::TextColored(kErrorColor, "%s", error.c_str());
		}
		if (controller.lastError()) {
			ImGui::TextColored(kErrorColor, "%s", controller.lastError()->c_str());
		}
		const std::vector<std::string>& warnings = controller.warnings();
		if (warnings.empty()) {
			return;
		}
		const auto drawWarnings = [&] {
			for (const std::string& warning: warnings) {
				ImGui::TextColored(kWarningColor, "%s", warning.c_str());
			}
		};
		if (warnings.size() > kWarningsCollapseThreshold) {
			const std::string header = "Warnings (" + std::to_string(warnings.size()) + ")";
			if (ImGui::CollapsingHeader(header.c_str())) {
				drawWarnings();
			}
		} else {
			drawWarnings();
		}
	}
} // namespace

void UiModule::drawControlPanel(AppController& controller, UiState& state) {
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(
		{viewport->WorkPos.x + viewport->WorkSize.x - kPanelMargin, viewport->WorkPos.y + kPanelMargin},
		ImGuiCond_FirstUseEver,
		{1.f, 0.f}
	);
	ImGui::SetNextWindowSize({kPanelWidth, 0.f}, ImGuiCond_FirstUseEver);
	// Even a collapsed window must run the popup code below: Begin returning false only means "skip the contents"
	if (ImGui::Begin("Controls")) {
		drawScenarioCombo(controller, state);

		if (buttonWithKey("Restart", "R")) {
			controller.restart();
		}
		ImGui::SameLine();
		if (buttonWithKey("Reset and restart", "Shift+R")) {
			requestReload(controller, state);
		}
		if (buttonWithKey("Clear", "C")) {
			controller.clearRays();
		}
		ImGui::SameLine();
		if (buttonWithKey(controller.paused() ? "Resume" : "Pause", "Space")) {
			controller.togglePause();
		}

		if (buttonWithKey("◀ Step", "←")) {
			controller.stepBack();
		}
		ImGui::SameLine();
		if (buttonWithKey("Step ▶", "→")) {
			controller.stepForward();
		}

		ImGui::SetNextItemWidth(100.f);
		ImGui::InputInt("Frame", &state.seekStep, 0);
		const bool seekEditing = ImGui::IsItemActive();
		ImGui::SameLine();
		if (ImGui::Button("Go")) {
			controller.seek(std::max(0, state.seekStep));
		}
		// Follow the current step unless the user is typing; after the button so a click still reads the typed value
		if (!seekEditing) {
			state.seekStep = controller.simulation().stepIndex();
		}
		ImGui::Text("Current frame: %d", controller.simulation().stepIndex());

		ImGui::Separator();
		drawMessages(controller);
	}
	// The modals of the whole UI (the editor's save buttons and the hotkeys open them too) are drawn here
	drawConfirmModal(controller, state);
	drawCommentsModal(controller, state);
	drawSaveAsModal(controller, state);
	drawNewScenarioModal(controller, state);
	// A modal closed some other way (Escape) must not leave the action pending
	if (state.pending != UiState::Pending::None && !state.openConfirm && !state.openCommentsWarning &&
		!ImGui::IsPopupOpen(kConfirmPopup) && !ImGui::IsPopupOpen(kCommentsPopup)) {
		state.pending = UiState::Pending::None;
	}
	ImGui::End();
}
