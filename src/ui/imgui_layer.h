//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#pragma once

#include <filesystem>
#include <string>

struct GLFWwindow;

namespace UiModule {
	// RAII wrapper over the Dear ImGui context with the GLFW + OpenGL3 backends.
	// Per frame: beginFrame(), widgets, endFrame() (renders the draw data, call before swapping buffers).
	class ImGuiLayer {
	public:
		// Loads the font with Cyrillic glyphs and arrows; falls back to the default font if the file is missing.
		// Window positions and sizes are kept in `iniPath` (its folder is created)
		ImGuiLayer(GLFWwindow* window, const std::filesystem::path& fontPath, const std::filesystem::path& iniPath);

		ImGuiLayer(const ImGuiLayer&) = delete;

		ImGuiLayer(ImGuiLayer&&) = delete;

		ImGuiLayer& operator=(const ImGuiLayer&) = delete;

		ImGuiLayer& operator=(ImGuiLayer&&) = delete;

		~ImGuiLayer();

		void beginFrame();

		void endFrame();

		// True while a widget wants keyboard input, so the app should not handle hotkeys
		[[nodiscard]] bool wantsKeyboard() const;

		// Smoothed frames per second
		[[nodiscard]] float framerate() const;

	private:
		std::string m_iniPath; // io.IniFilename points into it for the lifetime of the context
	};
} // namespace UiModule
