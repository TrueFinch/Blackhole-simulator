//
// Created by Vladimir Glushkov on 01.12.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include "config/window_state_io.h"

#include "toml/path_utf8.h"
#include "toml/toml_schema.h"
#include "toml/toml_util.h"

namespace SceneModule {
	namespace {
		struct WindowState {
			WindowSettings window;
		};

		const Schema<WindowSettings>& windowSchema() {
			static const Schema schema = {
				required(field("width", &WindowSettings::width, positive)),
				required(field("height", &WindowSettings::height, positive)),
			};
			return schema;
		}

		const Schema<WindowState>& stateSchema() {
			static const Schema schema = {
				required(section("window", &WindowState::window, windowSchema())),
			};
			return schema;
		}
	}

	std::expected<std::optional<WindowSettings>, IoError>
	loadWindowState(const std::filesystem::path& path, std::vector<std::string>* warnings) {
		if (std::error_code ec; !std::filesystem::exists(path, ec)) {
			return std::nullopt;
		}
		auto root = parseTomlFile(path);
		if (!root) {
			return std::unexpected(root.error());
		}
		ReadState state{.file = pathToUtf8(path)};
		auto read = readTable(*root, stateSchema(), state);
		if (!read) {
			return std::unexpected(read.error());
		}
		if (warnings) {
			warnings->insert(warnings->end(), state.warnings.begin(), state.warnings.end());
		}
		return read->window;
	}

	std::expected<void, IoError>
	saveWindowState(const WindowSettings& window, const std::filesystem::path& path) {
		toml::table root;
		writeFields(WindowState{window}, stateSchema(), root);
		ReadState state{.file = pathToUtf8(path)};
		if (auto check = readTable(root, stateSchema(), state); !check) {
			return std::unexpected(check.error());
		}
		return writeTomlFile(root, path);
	}
}
