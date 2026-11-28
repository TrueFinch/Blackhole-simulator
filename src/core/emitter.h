//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include <climits>
#include <optional>
#include <vector>

#include <glm/glm.hpp>

#include "core/scene_description.h"

namespace SimulationModule {
	struct RaySpawn {
		glm::vec2 pos;
		glm::vec2 dir; // unit vector
	};

	// Rays of one volley of the emitter.
	[[nodiscard]] std::vector<RaySpawn> volley(const SceneModule::EmitterDesc& emitter);

	// Upper bound of toSteps: a step index plus a few of these never overflows an int.
	inline constexpr int kMaxSteps = INT_MAX / 4;

	// Simulation time to steps: rounded to the nearest step, 0..kMaxSteps (NaN gives 0).
	[[nodiscard]] int toSteps(SceneModule::Seconds time, int stepsPerSecond);

	// Steps until a trail point of this style vanishes; nullopt = never (no fade).
	// A fade shorter than a step still fades: at least one step.
	[[nodiscard]] std::optional<int> fadeSteps(const SceneModule::Style& style, int stepsPerSecond);

	// Step of the first volley.
	[[nodiscard]] int startStep(const SceneModule::EmitterDesc& emitter, int stepsPerSecond);

	// Steps between volleys (at least 1); nullopt for a single-volley emitter.
	[[nodiscard]] std::optional<int> periodSteps(const SceneModule::EmitterDesc& emitter, int stepsPerSecond);
}
