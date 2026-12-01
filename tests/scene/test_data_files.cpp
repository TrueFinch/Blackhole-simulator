//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <vector>

#include <glm/geometric.hpp>

#include "config/data_paths.h"
#include "core/constants.h"
#include "core/simulation.h"
#include "scene/scene_io.h"

using namespace SceneModule;
using Catch::Approx;

namespace {

	const std::filesystem::path kDataDir = BLACKHOLE_DATA_DIR;

}

TEST_CASE("Shipped data files") {
	SECTION("All shipped scenarios load without errors or warnings") {
		std::vector<std::string> styleWarnings;
		auto styles = loadStyles(kDataDir / "config" / "styles.toml", &styleWarnings);
		REQUIRE(styles.has_value());
		CHECK(styleWarnings.empty());

		int count = 0;
		for (const auto &entry: std::filesystem::directory_iterator(kDataDir / "scenarios")) {
			if (entry.path().extension() != ".toml") continue;
			++count;
			INFO(entry.path().string());
			auto loaded = loadScene(entry.path(), Settings{}.world);
			REQUIRE(loaded.has_value());
			CHECK(loaded->warnings.empty());
			CHECK_FALSE(loaded->scene.name.empty());
			CHECK_FALSE(loaded->scene.emitters.empty());

			std::vector<std::string> resolveWarnings;
			for (const EmitterDesc &e: loaded->scene.emitters)
				static_cast<void>(resolveStyle(e.style, loaded->scene.localStyles, *styles, &resolveWarnings));
			CHECK(resolveWarnings.empty());
		}
		CHECK(count == 6);
	}

	SECTION("Classic scenario matches tutorial") {
		auto loaded = loadScene(kDataDir / "scenarios" / "classic.toml", Settings{}.world);
		REQUIRE(loaded.has_value());
		const auto &emitters = loaded->scene.emitters;
		REQUIRE(emitters.size() == 3);
		CHECK(emitters[0].rays == 1);
		CHECK(emitters[1].rays == 25);
		CHECK(emitters[2].rays == 70);
		CHECK(emitters[0].start.count() == Approx(0.f));
		CHECK(emitters[1].start.count() == Approx(3.f));
		CHECK(emitters[2].start.count() == Approx(6.f));
	}

	SECTION("Shipped point_source scenario fires its cone every 90 steps") {
		auto styles = loadStyles(DataPaths{kDataDir}.styles());
		REQUIRE(styles.has_value());
		const Settings settings;
		auto loaded = loadScene(DataPaths{kDataDir}.scenario("point_source"), settings.world);
		REQUIRE(loaded.has_value());
		REQUIRE(loaded->scene.emitters.size() == 1);
		// The default style (no fade), so that no ray disappears while counting
		loaded->scene.emitters.front().style = kDefaultStyleName;
		const auto perVolley = static_cast<std::size_t>(loaded->scene.emitters.front().rays);
		SimulationModule::Simulation simulation(loaded->scene, *styles, settings);
		auto run = [&](int steps) {
			for (int i = 0; i < steps; ++i) {
				simulation.step();
			}
		};
		run(90); // steps 0..89
		CHECK(simulation.rays().size() == perVolley);
		run(1); // step 90
		CHECK(simulation.rays().size() == 2 * perVolley);
		run(89); // steps 91..179
		CHECK(simulation.rays().size() == 2 * perVolley);
		run(1); // step 180
		CHECK(simulation.rays().size() == 3 * perVolley);
	}

	// The angles of this scenario are tuned to the integrator: a physics, dlambda or precision
	// change that moves the rays fails here, and the angles must be tuned again.
	SECTION("Shipped gravitational_lensing scenario sends each ray group where it should") {
		auto styles = loadStyles(DataPaths{kDataDir}.styles());
		REQUIRE(styles.has_value());
		const Settings settings;
		auto loaded = loadScene(DataPaths{kDataDir}.scenario("gravitational_lensing"), settings.world);
		REQUIRE(loaded.has_value());
		auto &emitters = loaded->scene.emitters;
		REQUIRE(emitters.size() == 6);
		for (EmitterDesc &e: emitters) {
			e.style = kDefaultStyleName; // no fade: keep whole trails
			e.cooldown.reset(); // a single volley
		}
		SimulationModule::Simulation simulation(loaded->scene, *styles, settings);
		for (int i = 0; i < 1000; ++i) {
			simulation.step();
		}

		using SimulationModule::Ray;
		const glm::vec2 star{-7.f, 0.f}, observer{7.f, 0.f};
		// Rays of one emitter, by its index in the file.
		auto raysOf = [&](std::size_t index) {
			std::vector<const Ray *> result;
			for (const Ray &ray: simulation.rays()) {
				if (ray.emitterId == emitters[index].id) result.push_back(&ray);
			}
			return result;
		};
		// How close the ray came to the point, leaving out its start at the star.
		auto nearest = [](const Ray &ray, glm::vec2 point) {
			const int from = ray.trail.front().step + 100;
			float best = 1e9f;
			for (const auto &p: ray.trail) {
				if (p.step > from) best = std::min(best, glm::distance(p.pos, point));
			}
			return best;
		};
		const float fullTurn = 2.f * PhysicsModule::kPi;

		SECTION("Into the black hole") {
			const auto rays = raysOf(0);
			REQUIRE(rays.size() == 7);
			for (const Ray *ray: rays) CHECK(ray->isCaptured());
		}
		SECTION("Bent into the observer") {
			const auto rays = raysOf(1);
			REQUIRE(rays.size() == 2);
			for (const Ray *ray: rays) {
				CHECK_FALSE(ray->isCaptured());
				CHECK(nearest(*ray, observer) < 0.1f);
			}
		}
		SECTION("Crossing before and behind the observer") {
			for (auto [index, crossing]: {std::pair{2u, glm::vec2{5.17f, 0.f}}, std::pair{3u, glm::vec2{7.88f, 0.f}}}) {
				const auto rays = raysOf(index);
				REQUIRE(rays.size() == 2);
				for (const Ray *ray: rays) {
					CHECK_FALSE(ray->isCaptured());
					CHECK(nearest(*ray, crossing) < 0.1f);
					CHECK(nearest(*ray, observer) > 0.3f); // the far pair misses by ~0.4
				}
			}
		}
		SECTION("Once around the black hole into the observer") {
			const auto rays = raysOf(4);
			REQUIRE(rays.size() == 2);
			for (const Ray *ray: rays) {
				CHECK(ray->hasEscaped(settings.world.maxDistance));
				CHECK(std::abs(ray->totalTurn) > fullTurn);
				CHECK(nearest(*ray, observer) < 0.2f);
			}
		}
		SECTION("Back to the star") {
			const auto rays = raysOf(5);
			REQUIRE(rays.size() == 2);
			for (const Ray *ray: rays) {
				CHECK(ray->hasEscaped(settings.world.maxDistance));
				CHECK(std::abs(ray->totalTurn) > fullTurn / 2.f);
				CHECK(nearest(*ray, star) < 0.2f);
			}
		}
	}
}
