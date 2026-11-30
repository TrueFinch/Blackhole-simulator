//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include "ui/app_controller.h"
#include "ui/ui_state.h"

namespace UiModule {
	// R restart, Shift+R reload from disk (asks first through the state when the scene has unsaved
	// edits), C clear, Space pause, Left/Right step back/forward: not while a widget wants the keyboard.
	// Ctrl+S saves the document of the open editor tab, Ctrl+Shift+S every document with unsaved edits:
	// also from a focused field. Nothing works while a popup is open.
	void handleHotkeys(AppController& controller, UiState& state, bool imguiWantsKeyboard);
} // namespace UiModule
