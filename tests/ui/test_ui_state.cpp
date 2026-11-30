//
// Created by Vladimir Glushkov on 01.12.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "temp_data.h"
#include "ui/app_controller.h"
#include "ui/ui_state.h"

using TestSupport::readFile;
using TestSupport::TempData;
using TestSupport::writeFile;
using UiModule::AppController;
using UiModule::UiState;

namespace {
	// Edits all three documents, so each one is dirty
	void editAll(AppController& controller) {
		SceneModule::SceneDescription scene = controller.sceneDoc().data;
		scene.emitters[0].rays = 3;
		controller.editScene(scene);
		SceneModule::Style style;
		style.width = 2.f;
		controller.editStyles({{"custom", style}});
		SceneModule::Settings settings = controller.settings();
		settings.view.stars = 7;
		controller.editSettings(settings);
	}

	bool anyDirty(const AppController& controller) {
		return controller.sceneDoc().dirty() || controller.stylesDoc().dirty() || controller.settingsDoc().dirty();
	}
}

TEST_CASE("New scenario request") {
	SECTION("Without unsaved edits it is created at once") {
		TempData data;
		AppController controller(data.paths);
		UiState state;
		UiModule::requestNewScenario(controller, state, "fresh");
		CHECK(controller.currentScenario() == "fresh");
		CHECK_FALSE(state.openConfirm);
	}

	SECTION("Unsaved edits ask first, then the pending action creates it") {
		TempData data;
		AppController controller(data.paths);
		UiState state;
		editAll(controller);
		UiModule::requestNewScenario(controller, state, "fresh");
		CHECK(state.openConfirm);
		CHECK(state.pending == UiState::Pending::NewScenario);
		CHECK(controller.currentScenario() == "a");

		UiModule::performPending(controller, state); // "Don't save"
		CHECK(controller.currentScenario() == "fresh");
		CHECK(state.pending == UiState::Pending::None);
	}
}

TEST_CASE("Save requests of the editor tabs") {
	SECTION("Saving a tab saves only its document") {
		TempData data;
		AppController controller(data.paths);
		UiState state;
		editAll(controller);

		UiModule::requestSaveTab(controller, state, UiState::EditorTab::Styles);
		CHECK_FALSE(controller.stylesDoc().dirty());
		CHECK(controller.sceneDoc().dirty());
		CHECK(controller.settingsDoc().dirty());

		UiModule::requestSaveTab(controller, state, UiState::EditorTab::Settings);
		CHECK_FALSE(controller.settingsDoc().dirty());
		CHECK(controller.sceneDoc().dirty());

		UiModule::requestSaveTab(controller, state, UiState::EditorTab::Scene);
		CHECK_FALSE(anyDirty(controller));
	}

	SECTION("A document without edits is not rewritten") {
		TempData data;
		const std::string settingsText = "# kept\n[view]\ndefault_scenario = \"a\"\n";
		writeFile(data.paths.settings(), settingsText);
		AppController controller(data.paths);
		UiState state;

		UiModule::requestSaveTab(controller, state, UiState::EditorTab::Settings);
		UiModule::requestSaveAll(controller, state);
		CHECK(readFile(data.paths.settings()) == settingsText);
		CHECK_FALSE(controller.lastError());
	}

	SECTION("Saving all saves every dirty document") {
		TempData data;
		AppController controller(data.paths);
		UiState state;
		editAll(controller);

		UiModule::requestSaveAll(controller, state);
		CHECK_FALSE(anyDirty(controller));
		CHECK_FALSE(state.openCommentsWarning);
	}

	SECTION("A scenario with comments waits for the warning, the other documents are saved") {
		TempData data;
		writeFile(data.paths.scenario("a"), std::string("# comment\n") + TestSupport::kConeScenario);
		AppController controller(data.paths);
		UiState state;
		editAll(controller);

		UiModule::requestSaveAll(controller, state);
		CHECK(state.openCommentsWarning);
		CHECK_FALSE(state.commentsContinuesPending);
		CHECK(controller.sceneDoc().dirty());
		CHECK_FALSE(controller.stylesDoc().dirty());
		CHECK_FALSE(controller.settingsDoc().dirty());
	}
}
