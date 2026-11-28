//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include "ui/app_controller.h"
#include "ui/ui_state.h"

namespace UiModule {
	// R restart, Shift+R reload from disk (asks first through the state when the scene has unsaved
	// edits), C clear, Space pause, Left/Right step back/forward. Does nothing while a widget wants the
	// keyboard or a popup is open.
	void handleHotkeys(AppController& controller, UiState& state, bool imguiWantsKeyboard);
} // namespace UiModule
