//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include "ui/app_controller.h"

#include <algorithm>
#include <filesystem>
#include <utility>

#include "config/settings_io.h"
#include "scene/scene_io.h"
#include "toml/io_error.h"
#include "toml/path_utf8.h"

namespace {
	UiModule::Document<SceneModule::Settings> loadSettingsOrDefault(
		const SceneModule::DataPaths& paths,
		std::vector<std::string>& errors,
		std::vector<std::string>& warnings
	) {
		UiModule::Document<SceneModule::Settings> doc;
		doc.path = paths.settings();
		auto settings = SceneModule::loadSettings(doc.path, &warnings, &doc.hadComments);
		if (!settings) {
			errors.push_back(SceneModule::formatError(settings.error()));
			return doc;
		}
		doc.data = doc.saved = std::move(*settings);
		return doc;
	}

	UiModule::Document<SceneModule::StyleMap> loadStylesOrEmpty(
		const SceneModule::DataPaths& paths,
		std::vector<std::string>& errors,
		std::vector<std::string>& warnings
	) {
		UiModule::Document<SceneModule::StyleMap> doc;
		doc.path = paths.styles();
		auto styles = SceneModule::loadStyles(doc.path, &warnings, &doc.hadComments);
		if (!styles) {
			errors.push_back(SceneModule::formatError(styles.error()));
			return doc;
		}
		doc.data = doc.saved = std::move(*styles);
		return doc;
	}
} // namespace

bool UiModule::validScenarioName(std::string_view name) {
	if (name.empty() || name.find("..") != std::string_view::npos ||
		name.find_first_of("/\\:*?\"<>|") != std::string_view::npos) {
		return false;
	}
	if (std::ranges::any_of(name, [](char c) { return static_cast<unsigned char>(c) < 0x20; })) {
		return false;
	}
	const auto edge = [](char c) { return c == ' ' || c == '.'; };
	return !edge(name.front()) && !edge(name.back());
}

UiModule::AppController::AppController(SceneModule::DataPaths paths)
	: m_paths(std::move(paths))
	, m_settings(loadSettingsOrDefault(m_paths, m_configErrors, m_configWarnings))
	, m_styles(loadStylesOrEmpty(m_paths, m_configErrors, m_configWarnings))
	, m_simulation({}, m_styles.data, m_settings.data)
	, m_clock(m_settings.data.simulation.stepsPerSecond) {
	selectScenario(m_settings.data.view.defaultScenario);
	updateWarnings(); // also when the default scenario failed to load
}

void UiModule::AppController::update(double frameSeconds) {
	if (m_paused) {
		m_clock.reset();
		return;
	}
	for (int i = m_clock.advance(frameSeconds); i > 0; --i) {
		m_simulation.step();
	}
}

std::vector<std::string> UiModule::AppController::scenarioNames() const {
	std::vector<std::string> names;
	std::error_code ec;
	for (std::filesystem::directory_iterator it(m_paths.scenarios(), ec), end; !ec && it != end; it.increment(ec)) {
		if (it->is_regular_file(ec) && it->path().extension() == ".toml") {
			names.push_back(SceneModule::pathToUtf8(it->path().stem()));
		}
	}
	std::ranges::sort(names);
	return names;
}

bool UiModule::AppController::selectScenario(const std::string& name) {
	const std::filesystem::path path = m_paths.scenario(name);
	auto loaded = SceneModule::loadScene(path, m_settings.data.world);
	if (!loaded) {
		m_lastError = SceneModule::formatError(loaded.error());
		return false;
	}
	m_scene = {
		.data = loaded->scene,
		.saved = loaded->scene,
		.path = path,
		.hadComments = loaded->hadComments,
	};
	m_simulation = SimulationModule::Simulation(std::move(loaded->scene), m_styles.data, m_settings.data);
	m_clock.reset();
	m_currentScenario = name;
	m_sceneLoadWarnings = std::move(loaded->warnings);
	updateWarnings();
	m_lastError.reset();
	return true;
}

void UiModule::AppController::restart() {
	m_simulation.restart();
	m_clock.reset();
}

bool UiModule::AppController::reloadFromDisk() {
	if (m_currentScenario.empty()) {
		m_lastError = "No scenario loaded";
		return false;
	}
	return selectScenario(m_currentScenario);
}

void UiModule::AppController::clearRays() {
	m_simulation.clearRays();
}

void UiModule::AppController::togglePause() {
	m_paused = !m_paused;
}

void UiModule::AppController::stepForward() {
	m_paused = true;
	m_simulation.step();
}

void UiModule::AppController::stepBack() {
	m_paused = true;
	m_simulation.seek(std::max(0, m_simulation.stepIndex() - 1));
}

void UiModule::AppController::seek(int step) {
	m_paused = true;
	m_simulation.seek(step);
}

void UiModule::AppController::editScene(SceneModule::SceneDescription scene) {
	m_scene.data = std::move(scene);
	m_simulation.setScene(m_scene.data, m_styles.data);
	updateWarnings();
}

void UiModule::AppController::editStyles(SceneModule::StyleMap styles) {
	m_styles.data = std::move(styles);
	m_simulation.setScene(m_scene.data, m_styles.data);
	updateWarnings();
}

std::string UiModule::AppController::addStyle(StyleScope scope) {
	const auto taken = [&](const std::string& name) {
		return m_scene.data.localStyles.contains(name) || m_styles.data.contains(name);
	};
	std::string name = "new_style";
	for (int n = 2; taken(name); ++n) {
		name = "new_style_" + std::to_string(n);
	}
	if (scope == StyleScope::Scene) {
		SceneModule::SceneDescription scene = m_scene.data;
		scene.localStyles.emplace(name, SceneModule::Style{});
		editScene(std::move(scene));
	} else {
		SceneModule::StyleMap styles = m_styles.data;
		styles.emplace(name, SceneModule::Style{});
		editStyles(std::move(styles));
	}
	return name;
}

std::optional<std::string>
UiModule::AppController::renameStyle(StyleScope scope, const std::string& from, const std::string& to) {
	if (to.find_first_not_of(" \t") == std::string::npos) {
		return "The style name is empty";
	}
	if (from == to) {
		return std::nullopt;
	}
	const auto rename = [&](SceneModule::StyleMap& styles) -> std::optional<std::string> {
		if (styles.contains(to)) {
			return "Style '" + to + "' already exists";
		}
		auto node = styles.extract(from);
		if (node.empty()) {
			return "No style '" + from + "'";
		}
		node.key() = to;
		styles.insert(std::move(node));
		return std::nullopt;
	};
	if (scope == StyleScope::Scene) {
		SceneModule::SceneDescription scene = m_scene.data;
		if (auto error = rename(scene.localStyles)) {
			return error;
		}
		for (SceneModule::EmitterDesc& emitter: scene.emitters) {
			if (emitter.style == from) {
				emitter.style = to;
			}
		}
		editScene(std::move(scene));
	} else {
		SceneModule::StyleMap styles = m_styles.data;
		if (auto error = rename(styles)) {
			return error;
		}
		editStyles(std::move(styles));
	}
	return std::nullopt;
}

std::optional<std::string> UiModule::AppController::copyStyle(StyleScope from, const std::string& name) {
	return transferStyle(from, name, false);
}

std::optional<std::string> UiModule::AppController::moveStyle(StyleScope from, const std::string& name) {
	return transferStyle(from, name, true);
}

std::optional<std::string> UiModule::AppController::removeStyle(StyleScope scope, const std::string& name) {
	if (scope == StyleScope::Scene) {
		SceneModule::SceneDescription scene = m_scene.data;
		if (scene.localStyles.erase(name) == 0) {
			return "No style '" + name + "'";
		}
		editScene(std::move(scene));
	} else {
		SceneModule::StyleMap styles = m_styles.data;
		if (styles.erase(name) == 0) {
			return "No style '" + name + "'";
		}
		editStyles(std::move(styles));
	}
	return std::nullopt;
}

std::optional<std::string>
UiModule::AppController::transferStyle(StyleScope from, const std::string& name, bool removeSource) {
	SceneModule::SceneDescription scene = m_scene.data;
	SceneModule::StyleMap shared = m_styles.data;
	const bool fromScene = from == StyleScope::Scene;
	SceneModule::StyleMap& source = fromScene ? scene.localStyles : shared;
	SceneModule::StyleMap& target = fromScene ? shared : scene.localStyles;
	const auto it = source.find(name);
	if (it == source.end()) {
		return "No style '" + name + "'";
	}
	if (target.contains(name)) {
		return "Style '" + name + (fromScene ? "' already exists among the shared styles" : "' already exists in the scenario");
	}
	target.emplace(name, it->second);
	if (removeSource) {
		source.erase(it);
	}
	// Shared styles first: a style moved out of the scene must already be shared when the scene loses it
	if (shared != m_styles.data) {
		editStyles(std::move(shared));
	}
	if (scene != m_scene.data) {
		editScene(std::move(scene));
	}
	return std::nullopt;
}

void UiModule::AppController::editSettings(SceneModule::Settings settings) {
	m_settings.data = std::move(settings);
	m_simulation.setSettings(m_settings.data);
	m_clock.setStepsPerSecond(m_settings.data.simulation.stepsPerSecond);
}

void UiModule::AppController::updateWarnings() {
	m_warnings = m_configWarnings;
	m_warnings.insert(m_warnings.end(), m_sceneLoadWarnings.begin(), m_sceneLoadWarnings.end());
	for (const SceneModule::EmitterDesc& emitter: m_scene.data.emitters) {
		std::vector<std::string> unresolved;
		static_cast<void>(SceneModule::resolveStyle(emitter.style, m_scene.data.localStyles, m_styles.data, &unresolved));
		for (const std::string& warning: unresolved) {
			m_warnings.push_back("emitter #" + std::to_string(emitter.id) + ": " + warning);
		}
	}
}

template<class T, class Result>
bool UiModule::AppController::finishSave(Document<T>& doc, const Result& saved) {
	if (!saved) {
		doc.saveError = SceneModule::formatError(saved.error());
		m_lastError = doc.saveError;
		return false;
	}
	doc.saved = doc.data;
	doc.hadComments = false;
	doc.saveError.reset();
	m_lastError.reset();
	return true;
}

bool UiModule::AppController::saveScenario() {
	if (m_scene.path.empty()) {
		m_scene.saveError = m_lastError = "No scenario loaded";
		return false;
	}
	return finishSave(m_scene, SceneModule::saveScene(m_scene.data, m_scene.path, m_settings.data.world));
}

bool UiModule::AppController::saveScenarioAs(const std::string& name) {
	if (!validScenarioName(name)) {
		m_scene.saveError = m_lastError = "Invalid scenario name: " + name;
		return false;
	}
	const std::filesystem::path path = m_paths.scenario(name);
	if (!finishSave(m_scene, SceneModule::saveScene(m_scene.data, path, m_settings.data.world))) {
		return false;
	}
	m_scene.path = path;
	m_currentScenario = name;
	return true;
}

bool UiModule::AppController::newScenario(const std::string& name) {
	if (!validScenarioName(name)) {
		m_lastError = "Invalid scenario name: " + name;
		return false;
	}
	const std::filesystem::path path = m_paths.scenario(name);
	if (std::error_code ec; std::filesystem::exists(path, ec)) {
		m_lastError = "Scenario already exists: " + name;
		return false;
	}
	SceneModule::SceneDescription scene;
	scene.name = name;
	if (auto saved = SceneModule::saveScene(scene, path, m_settings.data.world); !saved) {
		m_lastError = SceneModule::formatError(saved.error());
		return false;
	}
	return selectScenario(name);
}

bool UiModule::AppController::saveStyles() {
	return finishSave(m_styles, SceneModule::saveStyles(m_styles.data, m_styles.path));
}

bool UiModule::AppController::saveSettings() {
	return finishSave(m_settings, SceneModule::saveSettings(m_settings.data, m_settings.path));
}
