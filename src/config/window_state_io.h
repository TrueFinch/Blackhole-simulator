//
// Created by Vladimir Glushkov on 01.12.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/settings.h"
#include "toml/io_error.h"

namespace SceneModule {
	// The window size of the last run (config/local/window.toml), a [window] table with width and
	// height like the one of settings.toml, which only gives the size of the first run.
	// nullopt if the file does not exist; unknown keys go to `warnings` if it is given.
	[[nodiscard]] std::expected<std::optional<WindowSettings>, IoError>
	loadWindowState(const std::filesystem::path& path, std::vector<std::string>* warnings = nullptr);

	// Creates the folder if needed; refuses a size that loading would reject
	[[nodiscard]] std::expected<void, IoError>
	saveWindowState(const WindowSettings& window, const std::filesystem::path& path);
}
