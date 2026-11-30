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

	SECTION("New scenario is written empty and selected") {
		TempData data;
		AppController controller(data.paths);
		controller.editScene(withRays(controller, 3));
		REQUIRE(controller.newScenario("fresh"));
		CHECK(controller.currentScenario() == "fresh");
		CHECK_FALSE(controller.sceneDoc().dirty());
		CHECK(controller.sceneDoc().data.name == "fresh");
		CHECK(controller.sceneDoc().data.emitters.empty());
		CHECK(controller.simulation().rays().empty());
		const auto names = controller.scenarioNames();
		CHECK(std::ranges::find(names, "fresh") != names.end());
		// The edits of the previous scenario were dropped, not saved
		REQUIRE(controller.selectScenario("a"));
		CHECK(controller.sceneDoc().data.emitters[0].rays == 1);
	}

	SECTION("New scenario refuses a taken or invalid name") {
		TempData data;
		AppController controller(data.paths);
		const std::string before = readFile(data.paths.scenario("b"));
		CHECK_FALSE(controller.newScenario("b"));
		CHECK(controller.lastError());
		CHECK(readFile(data.paths.scenario("b")) == before);
		CHECK_FALSE(controller.newScenario("a/b"));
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

	SECTION("Added styles go to their document and save with it") {
		using Scope = AppController::StyleScope;
		TempData data;
		AppController controller(data.paths);

		CHECK(controller.addStyle(Scope::Scene) == "new_style");
		CHECK(controller.sceneDoc().data.localStyles.at("new_style") == SceneModule::Style{});
		CHECK(controller.sceneDoc().dirty());
		CHECK_FALSE(controller.stylesDoc().dirty());

		// A free name is free in both scopes, so a new style never shadows or is shadowed by accident
		CHECK(controller.addStyle(Scope::Shared) == "new_style_2");
		CHECK(controller.stylesDoc().data.contains("new_style_2"));
		CHECK(controller.stylesDoc().dirty());
		CHECK(controller.addStyle(Scope::Scene) == "new_style_3");

		REQUIRE(controller.saveScenario());
		REQUIRE(controller.saveStyles());
		AppController reopened(data.paths);
		CHECK(reopened.sceneDoc().data.localStyles.contains("new_style"));
		CHECK(reopened.sceneDoc().data.localStyles.contains("new_style_3"));
		CHECK(reopened.stylesDoc().data.contains("new_style_2"));
	}

	SECTION("Renaming a local style moves the scene's emitters along") {
		using Scope = AppController::StyleScope;
		TempData data;
		AppController controller(data.paths);
		const std::string name = controller.addStyle(Scope::Scene);
		SceneModule::SceneDescription scene = controller.sceneDoc().data;
		scene.localStyles.at(name).width = 3.f;
		scene.emitters[0].style = name;
		controller.editScene(scene);

		CHECK_FALSE(controller.renameStyle(Scope::Scene, name, "glow"));
		const SceneModule::SceneDescription& renamed = controller.sceneDoc().data;
		CHECK_FALSE(renamed.localStyles.contains(name));
		CHECK(renamed.localStyles.at("glow").width == 3.f);
		CHECK(renamed.emitters[0].style == "glow");
		CHECK(controller.simulation().styleOf(renamed.emitters[0].id).width == 3.f);

		CHECK_FALSE(controller.renameStyle(Scope::Scene, "glow", "glow")); // nothing to do
		controller.addStyle(Scope::Scene);
		CHECK(controller.renameStyle(Scope::Scene, "glow", "new_style")); // taken
		CHECK(controller.renameStyle(Scope::Scene, "glow", " "));
		CHECK(controller.renameStyle(Scope::Scene, "missing", "x"));
		CHECK(controller.sceneDoc().data.localStyles.contains("glow"));
	}

	SECTION("Renaming a shared style leaves scenario references alone") {
		using Scope = AppController::StyleScope;
		TempData data;
		AppController controller(data.paths);
		const std::string name = controller.addStyle(Scope::Shared);
		SceneModule::SceneDescription scene = controller.sceneDoc().data;
		scene.emitters[0].style = name;
		controller.editScene(scene);
		const SceneModule::SceneDescription before = controller.sceneDoc().data;

		CHECK_FALSE(controller.renameStyle(Scope::Shared, name, "glow"));
		CHECK(controller.stylesDoc().data.contains("glow"));
		CHECK_FALSE(controller.stylesDoc().data.contains(name));
		CHECK(controller.sceneDoc().data == before);
		// The local scope may reuse a shared name: that is an override
		CHECK_FALSE(controller.renameStyle(Scope::Scene, controller.addStyle(Scope::Scene), "glow"));
	}

	SECTION("An added style resolves an unknown style name once renamed to it") {
		TempData data;
		std::string text = TestSupport::kConeScenario;
		text.replace(text.find("\"default\""), 9, "\"glow\"");
		writeFile(data.paths.scenario("a"), text);
		AppController controller(data.paths);
		const auto mentionsGlow = [&] {
			return std::ranges::any_of(controller.warnings(), [](const std::string& w) {
				return w.find("glow") != std::string::npos;
			});
		};
		REQUIRE(mentionsGlow());
		const std::string name = controller.addStyle(AppController::StyleScope::Scene);
		CHECK(mentionsGlow());
		CHECK_FALSE(controller.renameStyle(AppController::StyleScope::Scene, name, "glow"));
		CHECK_FALSE(mentionsGlow());
	}

	SECTION("Copying a style between the scene and the shared styles") {
		using Scope = AppController::StyleScope;
		TempData data;
		AppController controller(data.paths);
		SceneModule::SceneDescription scene = controller.sceneDoc().data;
		SceneModule::Style glow;
		glow.width = 4.f;
		scene.localStyles["glow"] = glow;
		controller.editScene(scene);
		const SceneModule::SceneDescription withLocal = controller.sceneDoc().data;

		CHECK_FALSE(controller.copyStyle(Scope::Scene, "glow"));
		CHECK(controller.stylesDoc().data.at("glow") == glow);
		CHECK(controller.stylesDoc().dirty());
		CHECK(controller.sceneDoc().data == withLocal);

		CHECK(controller.copyStyle(Scope::Scene, "glow")); // taken in the shared styles now
		CHECK(controller.copyStyle(Scope::Shared, "glow")); // and in the scene
		CHECK(controller.copyStyle(Scope::Scene, "missing"));

		// A shared style copied into the scene overrides it there
		controller.editStyles({{"lime", SceneModule::Style{}}});
		CHECK_FALSE(controller.copyStyle(Scope::Shared, "lime"));
		CHECK(controller.sceneDoc().data.localStyles.contains("lime"));
		CHECK(controller.stylesDoc().data.contains("lime"));
	}

	SECTION("Moving a style keeps the look of the scene's emitters") {
		using Scope = AppController::StyleScope;
		TempData data;
		AppController controller(data.paths);
		SceneModule::SceneDescription scene = controller.sceneDoc().data;
		SceneModule::Style glow;
		glow.width = 4.f;
		scene.localStyles["glow"] = glow;
		scene.emitters[0].style = "glow";
		controller.editScene(scene);
		const int id = scene.emitters[0].id;

		CHECK_FALSE(controller.moveStyle(Scope::Scene, "glow"));
		CHECK_FALSE(controller.sceneDoc().data.localStyles.contains("glow"));
		CHECK(controller.stylesDoc().data.at("glow") == glow);
		CHECK(controller.sceneDoc().data.emitters[0].style == "glow");
		CHECK(controller.simulation().styleOf(id).width == 4.f);
		CHECK(controller.warnings().empty());

		CHECK_FALSE(controller.moveStyle(Scope::Shared, "glow"));
		CHECK(controller.sceneDoc().data.localStyles.at("glow") == glow);
		CHECK_FALSE(controller.stylesDoc().data.contains("glow"));
		CHECK(controller.simulation().styleOf(id).width == 4.f);

		// The name is taken on the other side: nothing moves
		controller.editStyles({{"glow", SceneModule::Style{}}});
		CHECK(controller.moveStyle(Scope::Scene, "glow"));
		CHECK(controller.sceneDoc().data.localStyles.at("glow") == glow);
		CHECK(controller.stylesDoc().data.at("glow") == SceneModule::Style{});
	}

	SECTION("Removing a style lets references fall back") {
		using Scope = AppController::StyleScope;
		TempData data;
		AppController controller(data.paths);
		SceneModule::SceneDescription scene = controller.sceneDoc().data;
		SceneModule::Style glow;
		glow.width = 4.f;
		scene.localStyles["glow"] = glow;
		scene.emitters[0].style = "glow";
		controller.editScene(scene);
		SceneModule::Style shared;
		shared.width = 2.f;
		controller.editStyles({{"glow", shared}});
		const int id = scene.emitters[0].id;
		REQUIRE(controller.simulation().styleOf(id).width == 4.f);

		// Without the local override the shared style of that name takes over
		CHECK_FALSE(controller.removeStyle(Scope::Scene, "glow"));
		CHECK_FALSE(controller.sceneDoc().data.localStyles.contains("glow"));
		CHECK(controller.sceneDoc().data.emitters[0].style == "glow");
		CHECK(controller.simulation().styleOf(id).width == 2.f);
		CHECK(controller.warnings().empty());

		// Without any: the default style and a warning
		CHECK_FALSE(controller.removeStyle(Scope::Shared, "glow"));
		CHECK(controller.stylesDoc().data.empty());
		CHECK(controller.simulation().styleOf(id) == SceneModule::Style{});
		CHECK(std::ranges::any_of(controller.warnings(), [](const std::string& w) {
			return w.find("glow") != std::string::npos;
		}));

		CHECK(controller.removeStyle(Scope::Scene, "glow"));
		CHECK(controller.removeStyle(Scope::Shared, "missing"));
	}
}
