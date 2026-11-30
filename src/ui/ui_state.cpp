//
// Created by Vladimir Glushkov on 28.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include "ui/ui_state.h"

void UiModule::requestSelectScenario(AppController& controller, UiState& state, const std::string& name) {
	if (state.pending != UiState::Pending::None) {
		return;
	}
	if (!controller.needsConfirmation()) {
		controller.selectScenario(name);
		return;
	}
	state.pending = UiState::Pending::SelectScenario;
	state.pendingScenario = name;
	state.openConfirm = true;
}

void UiModule::requestReload(AppController& controller, UiState& state) {
	if (state.pending != UiState::Pending::None) {
		return;
	}
	if (!controller.needsConfirmation()) {
		controller.reloadFromDisk();
		return;
	}
	state.pending = UiState::Pending::Reload;
	state.openConfirm = true;
}

void UiModule::requestNewScenario(AppController& controller, UiState& state, const std::string& name) {
	if (state.pending != UiState::Pending::None) {
		return;
	}
	if (!controller.needsConfirmation()) {
		controller.newScenario(name);
		return;
	}
	state.pending = UiState::Pending::NewScenario;
	state.pendingScenario = name;
	state.openConfirm = true;
}

void UiModule::performPending(AppController& controller, UiState& state) {
	const UiState::Pending action = state.pending;
	state.pending = UiState::Pending::None;
	if (action == UiState::Pending::SelectScenario) {
		controller.selectScenario(state.pendingScenario);
	} else if (action == UiState::Pending::Reload) {
		controller.reloadFromDisk();
	} else if (action == UiState::Pending::NewScenario) {
		controller.newScenario(state.pendingScenario);
	}
}

void UiModule::requestSave(AppController& controller, UiState& state, bool continuePending) {
	if (controller.sceneDoc().hadComments) {
		state.openCommentsWarning = true;
		state.commentsContinuesPending = continuePending;
		return;
	}
	finishSave(controller, state, continuePending);
}

void UiModule::finishSave(AppController& controller, UiState& state, bool continuePending) {
	const bool saved = controller.saveScenario();
	if (!continuePending) {
		return;
	}
	if (saved) {
		performPending(controller, state);
	} else {
		state.pending = UiState::Pending::None; // the error stays visible in the panel
	}
}

void UiModule::requestSaveTab(AppController& controller, UiState& state, UiState::EditorTab tab) {
	switch (tab) {
		case UiState::EditorTab::Scene:
			if (controller.sceneDoc().dirty()) {
				requestSave(controller, state, false);
			}
			break;
		case UiState::EditorTab::Styles:
			if (controller.stylesDoc().dirty()) {
				controller.saveStyles();
			}
			break;
		case UiState::EditorTab::Settings:
			if (controller.settingsDoc().dirty()) {
				controller.saveSettings();
			}
			break;
	}
}

void UiModule::requestSaveAll(AppController& controller, UiState& state) {
	// Styles and settings first: the scenario may stop at the comments warning
	requestSaveTab(controller, state, UiState::EditorTab::Styles);
	requestSaveTab(controller, state, UiState::EditorTab::Settings);
	requestSaveTab(controller, state, UiState::EditorTab::Scene);
}
