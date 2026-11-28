//
// Created by Vladimir Glushkov on 28.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include <atomic>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "config/data_paths.h"

namespace TestSupport {
	inline void writeFile(const std::filesystem::path& path, const std::string& text) {
		std::filesystem::create_directories(path.parent_path());
		std::ofstream(path, std::ios::binary) << text;
	}

	inline std::string readFile(const std::filesystem::path& path) {
		std::ifstream in(path, std::ios::binary);
		std::stringstream buffer;
		buffer << in.rdbuf();
		return buffer.str();
	}

	// One ray at step 0, aimed at the black hole
	inline const char* kConeScenario = R"(name = "x"
[[emitter]]
type = "cone"
pos = [-7, 1]
angle = 0
spread = 0
rays = 1
start = "0s"
style = "default"
)";

	// Fresh data folder per test under <temp>/bh_tests: settings (default scenario "a"), empty styles,
	// scenarios a, b and broken. Removed on destruction
	struct TempData {
		std::filesystem::path root;
		SceneModule::DataPaths paths;

		TempData() {
			static std::atomic<int> counter{0};
			root = std::filesystem::temp_directory_path() / "bh_tests" /
					("data_" + std::to_string(counter++) + "_" +
					std::to_string(std::filesystem::file_time_type::clock::now().time_since_epoch().count()));
			paths = SceneModule::DataPaths{root};
			writeFile(paths.settings(), "[view]\ndefault_scenario = \"a\"\n");
			writeFile(paths.styles(), "");
			writeFile(paths.scenario("a"), kConeScenario);
			writeFile(paths.scenario("b"), kConeScenario);
			writeFile(paths.scenario("broken"), "name = = oops\n[[emitter\n");
		}

		TempData(const TempData&) = delete;

		TempData& operator=(const TempData&) = delete;

		~TempData() {
			std::error_code ec;
			std::filesystem::remove_all(root, ec);
		}
	};
}
