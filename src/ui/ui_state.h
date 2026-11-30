//
// Created by Vladimir Glushkov on 28.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include <string>

#include "ui/app_controller.h"

namespace UiModule {
	// State owned by the UI layer (not the controller): confirmation modals, the "save as" and "new
	// scenario" popups, the seek field. Hotkeys and buttons go through the request* functions so both
	// open the same modals.
	struct UiState {
		enum class Pending { None, SelectScenario, Reload, NewScenario };
		enum class EditorTab { Scene, Styles, Settings };

		Pending pending = Pending::None; // action waiting for the answer of the confirm modal
		std::string pendingScenario; // the scenario to select or create
		bool openNewScenario = false;
		std::string newScenarioName;
		bool openConfirm = false;
		bool openCommentsWarning = false;
		bool commentsContinuesPending = false; // after saving, perform the pending action
		bool openSaveAs = false;
		bool saveAsOverwrite = false; // the name exists: asking to overwrite
		std::string saveAsName;
		int seekStep = 0; // follows the current step while the field is not being edited
		EditorTab editorTab = EditorTab::Scene; // the open tab of the editor, set while drawing it
	};

	// Switches the scenario now, or asks first when the scene has unsaved edits
	void requestSelectScenario(AppController& controller, UiState& state, const std::string& name);

	// Reload from disk and restart (Shift+R), dropping the scene edits: same as above
	void requestReload(AppController& controller, UiState& state);

	// Creates an empty scenario and switches to it (AppController::newScenario): same as above
	void requestNewScenario(AppController& controller, UiState& state, const std::string& name);

	// Performs the action waiting in the state and clears it
	void performPending(AppController& controller, UiState& state);

	// Saves the scenario, warning first if the file has comments that would be lost.
	// continuePending: perform the pending action after a successful save
	void requestSave(AppController& controller, UiState& state, bool continuePending);

	// Saves without the comments warning (it was confirmed or not needed)
	void finishSave(AppController& controller, UiState& state, bool continuePending);

	// Saves the document of an editor tab if it has unsaved edits (Ctrl+S); the scenario goes
	// through requestSave, so the comments warning still shows
	void requestSaveTab(AppController& controller, UiState& state, UiState::EditorTab tab);

	// Saves every document that has unsaved edits (Ctrl+Shift+S), the scenario as above
	void requestSaveAll(AppController& controller, UiState& state);
} // namespace UiModule
