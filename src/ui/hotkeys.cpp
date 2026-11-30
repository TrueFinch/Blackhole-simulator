//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include "ui/hotkeys.h"

#include <imgui.h>

void UiModule::handleHotkeys(AppController& controller, UiState& state, bool imguiWantsKeyboard) {
	// A modal or popup owns the keyboard, whatever imgui reports
	if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
		return;
	}
	const ImGuiIO& io = ImGui::GetIO();
	// Saving works from a focused field too: Ctrl+letter types nothing, and the field has already
	// passed its text to the document on the previous frames
	if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) {
		if (io.KeyShift) {
			requestSaveAll(controller, state);
		} else {
			requestSaveTab(controller, state, state.editorTab);
		}
		return;
	}
	// The keys below are plain letters: not while a widget takes the keyboard, nor with Ctrl
	if (imguiWantsKeyboard || io.KeyCtrl) {
		return;
	}
	if (ImGui::IsKeyPressed(ImGuiKey_R, false)) {
		if (io.KeyShift) {
			requestReload(controller, state);
		} else {
			controller.restart();
		}
	}
	if (ImGui::IsKeyPressed(ImGuiKey_C, false)) {
		controller.clearRays();
	}
	if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
		controller.togglePause();
	}
	// Holding the arrows keeps stepping
	if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true)) {
		controller.stepBack();
	}
	if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) {
		controller.stepForward();
	}
}
