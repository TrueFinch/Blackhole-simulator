//
// Created by Vladimir Glushkov on 01.12.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "config/window_state_io.h"
#include "temp_data.h"

using namespace SceneModule;
using TestSupport::TempData;
using TestSupport::writeFile;

TEST_CASE("Window state") {
	SECTION("A missing file is no state, not an error") {
		TempData data;
		auto loaded = loadWindowState(data.paths.windowState());
		REQUIRE(loaded.has_value());
		CHECK_FALSE(loaded->has_value());
	}

	SECTION("Round trip creates the folder") {
		TempData data;
		REQUIRE(saveWindowState({1280, 720}, data.paths.windowState()).has_value());
		auto loaded = loadWindowState(data.paths.windowState());
		REQUIRE(loaded.has_value());
		REQUIRE(loaded->has_value());
		CHECK(**loaded == WindowSettings{1280, 720});
	}

	SECTION("A size that loading would reject is not saved") {
		TempData data;
		auto saved = saveWindowState({0, 720}, data.paths.windowState());
		REQUIRE_FALSE(saved.has_value());
		CHECK(saved.error().field == "window.width");
		CHECK_FALSE(std::filesystem::exists(data.paths.windowState()));
	}

	SECTION("Bad files are errors with the field") {
		TempData data;
		writeFile(data.paths.windowState(), "[window]\nwidth = -5\nheight = 600\n");
		auto negative = loadWindowState(data.paths.windowState());
		REQUIRE_FALSE(negative.has_value());
		CHECK(negative.error().field == "window.width");
		CHECK(negative.error().line == 2);

		writeFile(data.paths.windowState(), "[window]\nwidth = 800\n");
		auto missing = loadWindowState(data.paths.windowState());
		REQUIRE_FALSE(missing.has_value());
		CHECK(missing.error().field == "window.height");
	}

	SECTION("Unknown keys are warnings") {
		TempData data;
		writeFile(data.paths.windowState(), "[window]\nwidth = 800\nheight = 600\nx = 3\n");
		std::vector<std::string> warnings;
		auto loaded = loadWindowState(data.paths.windowState(), &warnings);
		REQUIRE(loaded.has_value());
		CHECK(**loaded == WindowSettings{800, 600});
		CHECK(warnings.size() == 1);
	}
}
