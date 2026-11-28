//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <vector>

#include "core/settings.h"
#include "core/scene_description.h"
#include "toml/io_error.h"

namespace SceneModule {
	struct LoadedScene {
		SceneDescription scene;
		std::vector<std::string> warnings;
		bool hadComments = false; // saving drops them
	};

	// Emitter ids are assigned 1, 2, 3... in file order. Emitter start points must lie closer to the
	// origin than world.maxDistance.
	[[nodiscard]] std::expected<LoadedScene, IoError>
	loadScene(const std::filesystem::path& path, const WorldSettings& world);

	// The save functions refuse (and write nothing) if the matching load would reject the written
	// file: the error names the field ("emitter[2].pos", 1-based as in the file) and `path`, without
	// a line. A scene is checked against `world` as loadScene checks it.
	[[nodiscard]] std::expected<void, IoError>
	saveScene(const SceneDescription& scene, const std::filesystem::path& path, const WorldSettings& world);

	// Unknown keys are reported in `warnings` (formatted with formatError) if it is given.
	// `hadComments`, if given, tells whether the file has comments (saving drops them).
	[[nodiscard]] std::expected<StyleMap, IoError> loadStyles(
		const std::filesystem::path& path,
		std::vector<std::string>* warnings = nullptr,
		bool* hadComments = nullptr
	);

	[[nodiscard]] std::expected<void, IoError>
	saveStyles(const StyleMap& styles, const std::filesystem::path& path);
}
