//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "config/data_paths.h"
#include "temp_data.h"
#include "ui/app_controller.h"

using SceneModule::DataPaths;
using UiModule::AppController;

namespace {
	using TestSupport::TempData;

	void write(const std::filesystem::path& path, const std::string& text) {
		TestSupport::writeFile(path, text);
	}

	const char* kCone = TestSupport::kConeScenario;

	bool mentions(const std::vector<std::string>& warnings, const std::string& text) {
		return std::ranges::any_of(warnings, [&](const std::string& w) { return w.find(text) != std::string::npos; });
	}
}

TEST_CASE("App Controller") {
	SECTION("Scenario list comes from the folder") {
		TempData data;
		AppController controller(data.paths);
		CHECK(controller.scenarioNames() == std::vector<std::string>{"a", "b", "broken"});
		CHECK(controller.currentScenario() == "a");
		CHECK_FALSE(controller.lastError());
	}

	SECTION("Broken scenario keeps the current one") {
		TempData data;
		AppController controller(data.paths);
		REQUIRE_FALSE(controller.selectScenario("broken"));
		CHECK(controller.currentScenario() == "a");
		REQUIRE(controller.lastError());
		CHECK(controller.lastError()->find("broken.toml") != std::string::npos);
		CHECK(controller.selectScenario("b"));
		CHECK(controller.currentScenario() == "b");
		CHECK_FALSE(controller.lastError());
	}

	SECTION("Bad default scenario leaves an empty scene without throwing") {
		TempData data;
		write(data.paths.settings(), "[view]\ndefault_scenario = \"missing\"\n");
		AppController controller(data.paths);
		CHECK(controller.currentScenario().empty());
		CHECK(controller.lastError());
		CHECK(controller.simulation().scene().emitters.empty());
	}

	SECTION("Reload without a loaded scenario reports an error") {
		TempData data;
		write(data.paths.settings(), "[view]\ndefault_scenario = \"missing\"\n");
		AppController controller(data.paths);
		REQUIRE(controller.currentScenario().empty());
		CHECK_FALSE(controller.reloadFromDisk());
		REQUIRE(controller.lastError());
		CHECK(*controller.lastError() == "Нет загруженного сценария");
	}

	SECTION("Broken settings and styles fall back to defaults and stay reported") {
		TempData data;
		write(data.paths.settings(), "[view\n");
		write(data.paths.styles(), "[x\n");
		write(data.paths.scenario("classic"), kCone); // the default scenario
		AppController controller(data.paths);
		CHECK(controller.currentScenario() == "classic");
		REQUIRE(controller.configErrors().size() == 2);
		CHECK(controller.configErrors()[0].find("settings.toml") != std::string::npos);
		CHECK(controller.configErrors()[1].find("styles.toml") != std::string::npos);
		CHECK_FALSE(controller.lastError());
	}

	SECTION("Config load errors stay visible") {
		TempData data;
		write(data.paths.settings(), "[view\n");
		write(data.paths.scenario("classic"), kCone); // the default scenario
		AppController controller(data.paths);
		REQUIRE(controller.configErrors().size() == 1);
		CHECK(controller.configErrors()[0].find("settings.toml") != std::string::npos);
		CHECK(controller.settings() == SceneModule::Settings{});
		REQUIRE(controller.selectScenario("a"));
		CHECK_FALSE(controller.lastError());
		CHECK(controller.configErrors().size() == 1);
	}

	SECTION("Pause stops simulation steps") {
		TempData data;
		AppController controller(data.paths);
		controller.update(0.5);
		const int running = controller.simulation().stepIndex();
		CHECK(running > 0);
		controller.togglePause();
		REQUIRE(controller.paused());
		controller.update(1.0);
		CHECK(controller.simulation().stepIndex() == running);
		controller.togglePause();
		controller.update(0.05);
		CHECK(controller.simulation().stepIndex() > running);
	}

	SECTION("Step forward and back") {
		TempData data;
		AppController controller(data.paths);
		for (int i = 0; i < 3; ++i) controller.stepForward();
		CHECK(controller.simulation().stepIndex() == 3);
		CHECK(controller.paused());
		controller.stepBack();
		CHECK(controller.simulation().stepIndex() == 2);
		controller.stepBack();
		controller.stepBack();
		controller.stepBack();
		CHECK(controller.simulation().stepIndex() == 0);
	}

	SECTION("Seek pauses at the target step") {
		TempData data;
		AppController controller(data.paths);
		controller.seek(25);
		CHECK(controller.paused());
		CHECK(controller.simulation().stepIndex() == 25);
		controller.seek(-4);
		CHECK(controller.simulation().stepIndex() == 0);
	}

	SECTION("Clear keeps the step index") {
		TempData data;
		AppController controller(data.paths);
		controller.seek(10);
		REQUIRE_FALSE(controller.simulation().rays().empty());
		controller.clearRays();
		CHECK(controller.simulation().rays().empty());
		CHECK(controller.simulation().stepIndex() == 10);
	}

	SECTION("Restart resets the step index") {
		TempData data;
		AppController controller(data.paths);
		controller.seek(10);
		controller.restart();
		CHECK(controller.simulation().stepIndex() == 0);
	}

	SECTION("Reload re-reads the current scenario file") {
		TempData data;
		AppController controller(data.paths);
		controller.seek(5);
		write(data.paths.scenario("a"), "name = \"changed\"\n");
		REQUIRE(controller.reloadFromDisk());
		CHECK(controller.simulation().scene().name == "changed");
		CHECK(controller.simulation().stepIndex() == 0);
		write(data.paths.scenario("a"), "name = = bad\n");
		CHECK_FALSE(controller.reloadFromDisk());
		CHECK(controller.simulation().scene().name == "changed");
		CHECK(controller.lastError());
	}

	SECTION("Unknown style names are warned about until fixed") {
		TempData data;
		std::string text = kCone;
		text.replace(text.find("\"default\""), 9, "\"lmie\"");
		write(data.paths.scenario("typo"), text);
		AppController controller(data.paths);
		REQUIRE(controller.selectScenario("typo"));
		CHECK(mentions(controller.warnings(), "lmie"));

		const SceneModule::SceneDescription typo = controller.sceneDoc().data;
		SceneModule::SceneDescription fixed = typo;
		fixed.emitters[0].style = "default";
		controller.editScene(fixed);
		CHECK_FALSE(mentions(controller.warnings(), "lmie"));
		controller.editScene(typo);
		CHECK(mentions(controller.warnings(), "lmie"));

		// A shared style with that name resolves it too
		controller.editStyles({{"lmie", SceneModule::Style{}}});
		CHECK_FALSE(mentions(controller.warnings(), "lmie"));
	}

	SECTION("Warnings of the shared styles file reach the UI") {
		TempData data;
		write(data.paths.styles(), "[styles.lime]\nwidth = 2\ncolour = \"#fff\"\n");
		AppController controller(data.paths);
		CHECK(mentions(controller.warnings(), "colour"));
		REQUIRE(controller.selectScenario("b"));
		CHECK(mentions(controller.warnings(), "colour"));
	}
}
