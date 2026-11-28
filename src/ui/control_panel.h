//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include "ui/app_controller.h"
#include "ui/ui_state.h"

namespace UiModule {
	// "Управление" window: scenario choice, restart/clear/pause, stepping, seek, saving the scenario,
	// error and warning text; the confirmation modals of `state`
	void drawControlPanel(AppController& controller, UiState& state);
} // namespace UiModule
