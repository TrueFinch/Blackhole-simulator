//
// Created by Vladimir Glushkov on 23.11.2026.
//

#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "config/data_paths.h"
#include "config/window_state_io.h"
#include "core/simulation.h"
#include "render/render.h"
#include "ui/app_controller.h"
#include "ui/control_panel.h"
#include "ui/editor_panel.h"
#include "ui/hotkeys.h"
#include "ui/imgui_layer.h"
#include "ui/overlay.h"
#include "ui/ui_state.h"
#include "view/scene_renderer.h"
#include "view/view_fit.h"

int main(int argc, char** argv) {
	using namespace RenderModule;
	using SimulationModule::Simulation;
	using namespace ViewModule;

	try {
		const SceneModule::DataPaths paths = SceneModule::dataPathsFromArgs(argc, argv);
		// Problems with the data files are reported and the defaults used, so the window still opens.
		UiModule::AppController controller(paths);
		const SceneModule::Settings& settings = controller.settings();
		for (const std::string& error: controller.configErrors()) {
			std::cerr << error << '\n';
		}
		if (controller.lastError()) {
			std::cerr << *controller.lastError() << '\n';
		}
		for (const std::string& warning: controller.warnings()) {
			std::cerr << warning << '\n';
		}

		// The size of the last run; settings.toml only gives the size of the first one
		SceneModule::WindowSettings window = settings.window;
		std::vector<std::string> windowWarnings;
		if (auto saved = SceneModule::loadWindowState(paths.windowState(), &windowWarnings); !saved) {
			std::cerr << SceneModule::formatError(saved.error()) << '\n';
		} else if (saved->has_value()) {
			window = **saved;
		}
		for (const std::string& warning: windowWarnings) {
			std::cerr << warning << '\n';
		}

		RenderEngine engine(window.width, window.height, "2D Black Hole Simulator");
		UiModule::ImGuiLayer imgui(engine.nativeWindow(), BLACKHOLE_FONT_PATH, paths.imguiIni());
		auto sceneRenderer = std::make_unique<SceneRenderer>(settings.view.stars, settings.world);
		SceneModule::Settings lastSettings = settings;
		UiModule::UiState uiState;

		float previousTime = RenderEngine::time();
		while (!engine.shouldClose()) {
			const float now = RenderEngine::time();
			const double frameSeconds = now - previousTime;
			previousTime = now;
			controller.update(frameSeconds);
			// Stars and world size are baked into the renderer: rebuild it when the settings editor changes them
			if (settings.view.stars != lastSettings.view.stars || settings.world != lastSettings.world) {
				sceneRenderer = std::make_unique<SceneRenderer>(settings.view.stars, settings.world);
			}
			lastSettings = settings;
			const Simulation& simulation = controller.simulation();

			const glm::ivec2 fb = engine.framebufferSize();
			const ViewFit fit = fitView(fb.x, fb.y, {settings.world.halfWidth, settings.world.halfHeight});
			const glm::vec2 half = fit.halfExtents;
			imgui.beginFrame();
			engine.beginFrame(glm::ortho(-half.x, half.x, -half.y, half.y, -1.f, 1.f));
			sceneRenderer->draw(engine, simulation, now);

			const float fps = imgui.framerate();
			UiModule::drawOverlay({
				fps, fps > 0.f ? 1000.f / fps : 0.f, simulation.stepIndex(), simulation.time(),
				static_cast<int>(simulation.rays().size()), simulation.rayLimitHit()
			});
			UiModule::drawLabels(simulation.scene(), fit, fb);
			UiModule::handleHotkeys(controller, uiState, imgui.wantsKeyboard());
			UiModule::drawControlPanel(controller, uiState);
			UiModule::drawEditorPanel(controller, uiState);
			imgui.endFrame(); // before the swap
			engine.endFrame();
		}

		// A minimized or maximized window keeps the size saved before
		if (const auto size = engine.restorableWindowSize()) {
			if (auto saved = SceneModule::saveWindowState({size->x, size->y}, paths.windowState()); !saved) {
				std::cerr << SceneModule::formatError(saved.error()) << '\n';
			}
		}
	} catch (const std::exception& e) {
		std::cerr << "Fatal error: " << e.what() << '\n';
		return 1;
	}

	return 0;
}
