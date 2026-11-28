//
// Created by Vladimir Glushkov on 28.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace SceneModule {
	// File names travel as UTF-8 strings (messages, scenario names); path::string() would use the
	// ANSI code page on Windows and can throw for names outside it.
	[[nodiscard]] inline std::filesystem::path utf8ToPath(std::string_view text) {
		return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
	}

	[[nodiscard]] inline std::string pathToUtf8(const std::filesystem::path& path) {
		const std::u8string text = path.u8string();
		return {reinterpret_cast<const char*>(text.data()), text.size()};
	}
}
