//
// Created by Vladimir Glushkov on 28.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <string>
#include <variant>

#include "temp_data.h"
#include "ui/app_controller.h"

using TestSupport::readFile;
using TestSupport::TempData;
using TestSupport::writeFile;
using UiModule::AppController;

namespace {
	SceneModule::SceneDescription withRays(const AppController& controller, int rays) {
		SceneModule::SceneDescription scene = controller.sceneDoc().data;
		scene.emitters[0].rays = rays;
		return scene;
	}

	SceneModule::StyleMap oneStyle(float width) {
		SceneModule::Style style;
		style.width = width;
		return {{"custom", style}};
	}
}

TEST_CASE("Documents") {
	SECTION("Edit marks only the scene document dirty") {
		TempData data;
		AppController controller(data.paths);
		REQUIRE_FALSE(controller.needsConfirmation());
		controller.editScene(withRays(controller, 3));
		CHECK(controller.sceneDoc().dirty());
		CHECK(controller.needsConfirmation());
		CHECK_FALSE(controller.stylesDoc().dirty());
		CHECK_FALSE(controller.settingsDoc().dirty());
		CHECK(controller.simulation().scene().emitters[0].rays == 3);
	}

	SECTION("Style and settings edits mark their own documents") {
		TempData data;
		AppController controller(data.paths);
		controller.editStyles(oneStyle(2.f));
		CHECK(controller.stylesDoc().dirty());
		CHECK_FALSE(controller.sceneDoc().dirty());
		CHECK_FALSE(controller.needsConfirmation());
		SceneModule::Settings settings = controller.settings();
		settings.simulation.stepsPerSecond = 30;
		controller.editSettings(settings);
		CHECK(controller.settingsDoc().dirty());
		CHECK(controller.settings().simulation.stepsPerSecond == 30);
	}

	SECTION("Edits do not restart the simulation") {
		TempData data;
		AppController controller(data.paths);
		controller.seek(10);
		controller.editScene(withRays(controller, 3));
		CHECK(controller.simulation().stepIndex() == 10);
		CHECK_FALSE(controller.simulation().rays().empty());
	}

	SECTION("Reverting an edit clears the dirty flag") {
		TempData data;
		AppController controller(data.paths);
		const SceneModule::SceneDescription original = controller.sceneDoc().data;
		controller.editScene(withRays(controller, 3));
		REQUIRE(controller.sceneDoc().dirty());
		controller.editScene(original);
		CHECK_FALSE(controller.sceneDoc().dirty());
	}

	SECTION("Restart keeps unsaved scene edits") {
		TempData data;
		AppController controller(data.paths);
		controller.editScene(withRays(controller, 3));
		controller.restart();
		CHECK(controller.simulation().scene().emitters[0].rays == 3);
		CHECK(controller.sceneDoc().dirty());
	}

	SECTION("Reload from disk discards scene edits only") {
		TempData data;
		AppController controller(data.paths);
		controller.editScene(withRays(controller, 3));
		controller.editStyles(oneStyle(2.f));
		REQUIRE(controller.reloadFromDisk());
		CHECK_FALSE(controller.sceneDoc().dirty());
		CHECK(controller.simulation().scene().emitters[0].rays == 1);
		CHECK(controller.stylesDoc().dirty());
	}

	SECTION("Shared style edits survive scenario switch") {
		TempData data;
		AppController controller(data.paths);
		controller.editStyles(oneStyle(2.f));
		REQUIRE(controller.selectScenario("b"));
		CHECK(controller.stylesDoc().dirty());
		CHECK(controller.stylesDoc().data == oneStyle(2.f));
	}

	SECTION("Save as adds the scenario to the list") {
		TempData data;
		AppController controller(data.paths);
		controller.editScene(withRays(controller, 3));
		REQUIRE(controller.saveScenarioAs("copy"));
		CHECK_FALSE(controller.sceneDoc().dirty());
		CHECK(controller.currentScenario() == "copy");
		const auto names = controller.scenarioNames();
		CHECK(std::ranges::find(names, "copy") != names.end());
		REQUIRE(controller.selectScenario("copy"));
		CHECK(controller.simulation().scene().emitters[0].rays == 3);
	}

	SECTION("Save as rejects names that are not a plain file name") {
		TempData data;
		AppController controller(data.paths);
		for (const char* name: {
				"", "a/b", "a\\b", "..", "x..y", "a:b", "a*", "a?", "a\"b", "a<b", "a>b", "a|b", " a", "a ", ".a",
				"a.", "a\tb"
			}) {
			CAPTURE(name);
			CHECK_FALSE(UiModule::validScenarioName(name));
			CHECK_FALSE(controller.saveScenarioAs(name));
			CHECK(controller.lastError());
			CHECK(controller.sceneDoc().saveError);
		}
		CHECK(UiModule::validScenarioName("my scene 2"));
		CHECK(UiModule::validScenarioName("наблюдатель"));
		CHECK(controller.currentScenario() == "a");
		CHECK(controller.scenarioNames().size() == 3);
	}

	SECTION("Cyrillic scenario name saves and loads") {
		TempData data;
		AppController controller(data.paths);
		REQUIRE(controller.saveScenarioAs("наблюдатель"));
		const auto names = controller.scenarioNames();
		CHECK(std::ranges::find(names, "наблюдатель") != names.end());
		REQUIRE(controller.selectScenario("b"));
		REQUIRE(controller.selectScenario("наблюдатель"));
		CHECK(controller.currentScenario() == "наблюдатель");
	}

	SECTION("Comments are detected in all three files") {
		TempData data;
		writeFile(data.paths.scenario("a"), std::string("# note\n") + TestSupport::kConeScenario);
		writeFile(data.paths.styles(), "[styles.x] # trailing\nwidth = 2\n");
		AppController controller(data.paths);
		CHECK(controller.sceneDoc().hadComments);
		CHECK(controller.stylesDoc().hadComments);
		CHECK_FALSE(controller.settingsDoc().hadComments);

		// A '#' inside a string is not a comment
		writeFile(data.paths.scenario("b"), "name = \"#1 'x'\"\ndescription = '''# not\n a comment'''\n");
		REQUIRE(controller.selectScenario("b"));
		CHECK_FALSE(controller.sceneDoc().hadComments);
	}

	SECTION("Saved scenario no longer reports comments") {
		TempData data;
		writeFile(data.paths.scenario("a"), std::string("# note\n") + TestSupport::kConeScenario);
		AppController controller(data.paths);
		REQUIRE(controller.sceneDoc().hadComments);
		REQUIRE(controller.saveScenario());
		CHECK_FALSE(controller.sceneDoc().hadComments);
		REQUIRE(controller.selectScenario("a"));
		CHECK_FALSE(controller.sceneDoc().hadComments);
	}

	SECTION("Save overwrites the file and clears the dirty flag") {
		TempData data;
		AppController controller(data.paths);
		controller.editScene(withRays(controller, 3));
		REQUIRE(controller.saveScenario());
		CHECK_FALSE(controller.sceneDoc().dirty());
		REQUIRE(controller.reloadFromDisk());
		CHECK(controller.simulation().scene().emitters[0].rays == 3);
	}

	SECTION("Styles and settings save to their files") {
		TempData data;
		{
			AppController controller(data.paths);
			controller.editStyles(oneStyle(2.f));
			SceneModule::Settings settings = controller.settings();
			settings.simulation.stepsPerSecond = 30;
			controller.editSettings(settings);
			REQUIRE(controller.saveStyles());
			REQUIRE(controller.saveSettings());
			CHECK_FALSE(controller.stylesDoc().dirty());
			CHECK_FALSE(controller.settingsDoc().dirty());
		}
		AppController reopened(data.paths);
		CHECK(reopened.stylesDoc().data == oneStyle(2.f));
		CHECK(reopened.settings().simulation.stepsPerSecond == 30);
		CHECK_FALSE(reopened.stylesDoc().dirty());
	}

	SECTION("Save failure reports an error and keeps the document dirty") {
		TempData data;
		AppController controller(data.paths);
		controller.editScene(withRays(controller, 3));
		// A directory in place of the file makes writing impossible
		std::filesystem::remove(data.paths.scenario("a"));
		std::filesystem::create_directory(data.paths.scenario("a"));
		CHECK_FALSE(controller.saveScenario());
		CHECK(controller.lastError());
		CHECK(controller.sceneDoc().saveError);
		CHECK(controller.sceneDoc().dirty());
	}

	SECTION("Saving refuses data the loader would reject") {
		TempData data;
		AppController controller(data.paths);
		const std::string settingsBefore = readFile(data.paths.settings());
		const std::string sceneBefore = readFile(data.paths.scenario("a"));
		const std::string stylesBefore = readFile(data.paths.styles());

		SceneModule::Settings settings = controller.settingsDoc().data;
		settings.world.maxDistance = 9.f; // inside the world corner (10)
		controller.editSettings(settings);
		CHECK_FALSE(controller.saveSettings());
		REQUIRE(controller.lastError());
		CHECK(controller.lastError()->find("world.max_distance") != std::string::npos);
		CHECK(controller.lastError()->find("settings.toml") != std::string::npos);
		REQUIRE(controller.settingsDoc().saveError);
		CHECK(*controller.settingsDoc().saveError == *controller.lastError());
		CHECK(controller.settingsDoc().dirty());
		CHECK(readFile(data.paths.settings()) == settingsBefore);
		settings.world.maxDistance = 16.f;
		settings.simulation.dlambda = 0.f; // a field check of the schema
		controller.editSettings(settings);
		CHECK_FALSE(controller.saveSettings());
		REQUIRE(controller.lastError());
		CHECK(controller.lastError()->find("simulation.dlambda") != std::string::npos);
		controller.editSettings(SceneModule::Settings{});

		SceneModule::SceneDescription scene = controller.sceneDoc().data;
		std::get<SceneModule::ConeShape>(scene.emitters[0].shape).pos = {30.f, 0.f};
		controller.editScene(scene);
		CHECK_FALSE(controller.saveScenario());
		REQUIRE(controller.lastError());
		CHECK(controller.lastError()->find("emitter[1].pos") != std::string::npos);
		CHECK(controller.sceneDoc().saveError);
		CHECK(controller.sceneDoc().dirty());
		CHECK(readFile(data.paths.scenario("a")) == sceneBefore);
		CHECK_FALSE(controller.saveScenarioAs("far"));
		CHECK(controller.scenarioNames().size() == 3);
		CHECK(controller.currentScenario() == "a");

		scene = controller.sceneDoc().saved;
		scene.emitters[0].rays = 0;
		controller.editScene(scene);
		CHECK_FALSE(controller.saveScenario());
		CHECK(controller.lastError()->find("emitter[1].rays") != std::string::npos);

		SceneModule::StyleMap styles = oneStyle(-1.f);
		controller.editStyles(styles);
		CHECK_FALSE(controller.saveStyles());
		REQUIRE(controller.lastError());
		CHECK(controller.lastError()->find("styles.custom.width") != std::string::npos);
		CHECK(readFile(data.paths.styles()) == stylesBefore);

		// Fixed data saves and clears the stored error
		controller.editStyles(oneStyle(2.f));
		REQUIRE(controller.saveStyles());
		CHECK_FALSE(controller.stylesDoc().saveError);
		CHECK_FALSE(controller.lastError());
	}
}
