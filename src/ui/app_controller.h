//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "config/data_paths.h"
#include "core/fixed_step_clock.h"
#include "core/scene_description.h"
#include "core/settings.h"
#include "core/simulation.h"
#include "ui/document.h"

namespace UiModule {
	// A plain file name on every platform: no path parts, no characters Windows refuses or reads as
	// an alternate stream ("a:b"), no control characters, no leading/trailing spaces or dots
	[[nodiscard]] bool validScenarioName(std::string_view name);

	// Application logic without GL/ImGui: owns the simulation, picks scenarios, controls time.
	// Never throws on bad data files: errors go to configErrors() and lastError().
	// Three documents with their own unsaved state: the scenario, styles.toml and settings.toml.
	class AppController {
	public:
		explicit AppController(SceneModule::DataPaths paths);

		// Advances the simulation by the frame time unless paused
		void update(double frameSeconds);

		// File names without .toml, sorted; rescans the folder on every call
		[[nodiscard]] std::vector<std::string> scenarioNames() const;

		// Empty if no scenario could be loaded
		[[nodiscard]] const std::string& currentScenario() const { return m_currentScenario; }

		// Loads the scene document fresh (unsaved scene edits are dropped; the UI asks first, see
		// needsConfirmation()). Styles and settings documents are untouched.
		// On failure the previous scene stays and lastError() is set
		bool selectScenario(const std::string& name);

		// Restarts from the in-memory scene: unsaved edits are kept
		void restart();

		// Re-reads the current scenario file and restarts, discarding scene edits
		bool reloadFromDisk();

		void clearRays();

		void togglePause();

		[[nodiscard]] bool paused() const { return m_paused; }

		// Pauses and makes one step
		void stepForward();

		// Pauses and goes one step back (stays at 0)
		void stepBack();

		// Pauses at the target step (a negative target counts as 0)
		void seek(int step);

		[[nodiscard]] const SimulationModule::Simulation& simulation() const {
			return m_simulation;
		}

		[[nodiscard]] const SceneModule::Settings& settings() const {
			return m_settings.data;
		}

		// The last failed load or save (formatted with formatError); cleared by a successful
		// selectScenario or save
		[[nodiscard]] const std::optional<std::string>& lastError() const {
			return m_lastError;
		}

		// Load warnings of settings.toml, styles.toml and the scenario, plus emitters whose style name
		// resolves to nothing; recomputed on every scene or styles change
		[[nodiscard]] const std::vector<std::string>& warnings() const {
			return m_warnings;
		}

		// settings.toml / styles.toml load errors from construction; never cleared
		[[nodiscard]] const std::vector<std::string>& configErrors() const {
			return m_configErrors;
		}

		[[nodiscard]] const Document<SceneModule::SceneDescription>& sceneDoc() const { return m_scene; }

		[[nodiscard]] const Document<SceneModule::StyleMap>& stylesDoc() const { return m_styles; }

		[[nodiscard]] const Document<SceneModule::Settings>& settingsDoc() const { return m_settings; }

		// Edits reach the running simulation as in Simulation::setScene / setSettings (from the next
		// volley); nothing restarts
		void editScene(SceneModule::SceneDescription scene);

		void editStyles(SceneModule::StyleMap styles);

		void editSettings(SceneModule::Settings settings);

		// The save* calls refuse data the loaders would reject (the scene is checked against the
		// current world settings) and write nothing then. A failure sets lastError() and the
		// document's saveError; the document stays dirty

		// Overwrites the scenario file; afterwards the scene no longer reports comments
		bool saveScenario();

		// Writes scenarios/<name>.toml and makes it the current scenario. Rejects names that are not a
		// plain file name (see validScenarioName)
		bool saveScenarioAs(const std::string& name);

		bool saveStyles();

		bool saveSettings();

		// The UI asks before selectScenario/reloadFromDisk when this is true
		[[nodiscard]] bool needsConfirmation() const { return m_scene.dirty(); }

	private:
		SceneModule::DataPaths m_paths;
		// Declared before the loaded data: the constructor records load errors and warnings here
		std::vector<std::string> m_configErrors;
		std::vector<std::string> m_configWarnings; // of settings.toml and styles.toml
		std::optional<std::string> m_lastError;
		Document<SceneModule::Settings> m_settings;
		Document<SceneModule::StyleMap> m_styles;
		Document<SceneModule::SceneDescription> m_scene;
		SimulationModule::Simulation m_simulation;
		SimulationModule::FixedStepClock m_clock;
		std::string m_currentScenario;
		bool m_paused = false;
		std::vector<std::string> m_sceneLoadWarnings;
		std::vector<std::string> m_warnings;

		void updateWarnings();

		// Records the outcome of a save of `doc`
		template<class T, class Result>
		bool finishSave(Document<T>& doc, const Result& saved);
	};
} // namespace UiModule
