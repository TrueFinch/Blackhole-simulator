//
// Created by Vladimir Glushkov on 28.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include "ui/app_controller.h"
#include "ui/ui_state.h"

namespace UiModule {
	// "Editor" window: tabs for the scene (emitters, labels), styles and settings. Records the open tab
	// in the state for Ctrl+S
	void drawEditorPanel(AppController& controller, UiState& state);
} // namespace UiModule
