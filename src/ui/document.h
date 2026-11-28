//
// Created by Vladimir Glushkov on 28.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace UiModule {
	// An editable piece of data with its last saved state: dirty() means unsaved edits.
	template<class T>
	struct Document {
		T data;
		T saved;
		std::filesystem::path path;
		bool hadComments = false; // the source file had comments that saving would drop
		// Why the last save failed (formatted with formatError); cleared by a successful save or a reload
		std::optional<std::string> saveError;

		[[nodiscard]] bool dirty() const { return !(data == saved); }
	};
} // namespace UiModule
