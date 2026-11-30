//
// Created by Vladimir Glushkov on 27.11.2026.
// Co-Authored-By: Claude Opus 5.5
//

#include "ui/imgui_layer.h"

#include <iostream>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

namespace {
	constexpr float kFontSize = 16.f;

	// Latin and Cyrillic as in GetGlyphRangesCyrillic(), plus the arrows used in the control panel.
	// ImGui keeps the pointer until the font atlas is built, so the array is static.
	constexpr ImWchar kGlyphRanges[] = {
		0x0020, 0x00FF, // Basic Latin + Latin-1 Supplement
		0x0400, 0x052F, // Cyrillic + Cyrillic Supplement
		0x2190, 0x2193, // ← ↑ → ↓
		0x25B6, 0x25B6, // ▶
		0x25C0, 0x25C0, // ◀
		0x2DE0, 0x2DFF, // Cyrillic Extended-A
		0xA640, 0xA69F, // Cyrillic Extended-B
		0,
	};
} // namespace

UiModule::ImGuiLayer::ImGuiLayer(
	GLFWwindow* window, const std::filesystem::path& fontPath, const std::filesystem::path& iniPath
) : m_iniPath(iniPath.string()) {
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	// imgui reads the file on the first frame and writes it every few seconds and on shutdown, but
	// does not create the folder
	if (std::error_code ec; !std::filesystem::create_directories(iniPath.parent_path(), ec) && ec) {
		std::cerr << "Cannot create " << iniPath.parent_path().string() << ": " << ec.message()
				<< ", window positions will not be kept\n";
	}
	io.IniFilename = m_iniPath.c_str();
	ImGui::StyleColorsDark();

	if (std::error_code ec; std::filesystem::exists(fontPath, ec)) {
		if (io.Fonts->AddFontFromFileTTF(fontPath.string().c_str(), kFontSize, nullptr,
										kGlyphRanges) == nullptr) {
			std::cerr << "Failed to load the UI font: " << fontPath.string() << ", using the default font\n";
			io.Fonts->AddFontDefault();
		}
	} else {
		std::cerr << "UI font not found: " << fontPath.string() << ", using the default font\n";
		io.Fonts->AddFontDefault();
	}

	// install_callbacks = true: chains the callbacks already set on the window
	ImGui_ImplGlfw_InitForOpenGL(window, true);
	ImGui_ImplOpenGL3_Init();
}

UiModule::ImGuiLayer::~ImGuiLayer() {
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImGui::DestroyContext();
}

void UiModule::ImGuiLayer::beginFrame() { // NOLINT(*-convert-member-functions-to-static)
	ImGui_ImplOpenGL3_NewFrame();
	ImGui_ImplGlfw_NewFrame();
	ImGui::NewFrame();
}

void UiModule::ImGuiLayer::endFrame() { // NOLINT(*-convert-member-functions-to-static)
	ImGui::Render();
	ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool UiModule::ImGuiLayer::wantsKeyboard() const { // NOLINT(*-convert-member-functions-to-static)
	const ImGuiIO& io = ImGui::GetIO();
	return io.WantCaptureKeyboard || io.WantTextInput;
}

float UiModule::ImGuiLayer::framerate() const { // NOLINT(*-convert-member-functions-to-static)
	return ImGui::GetIO().Framerate;
}
