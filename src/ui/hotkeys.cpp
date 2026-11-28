//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include "ui/hotkeys.h"

#include <imgui.h>

void UiModule::handleHotkeys(AppController& controller, UiState& state, bool imguiWantsKeyboard) {
	// A modal or popup owns the keyboard, whatever imgui reports
	if (imguiWantsKeyboard || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
		return;
	}
	if (ImGui::IsKeyPressed(ImGuiKey_R, false)) {
		if (ImGui::GetIO().KeyShift) {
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
