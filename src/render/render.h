//
// Created by Vladimir Glushkov on 25.11.2026.
//

#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

struct GLFWwindow;

namespace RenderModule {
	using Color = glm::vec4; // RGBA, each component in 0..1

	struct ColoredPoint {
		glm::vec2 pos;
		Color color;
	};

	// Low-level rendering backend: owns the window, the OpenGL 3.3 core context and the shader
	// program, and draws generic primitives in world coordinates. Knows nothing about
	// the simulation and its objects.
	class RenderEngine {
	public:
		RenderEngine(int width, int height, std::string_view title);

		RenderEngine(const RenderEngine&) = delete;

		RenderEngine(RenderEngine&&) = delete;

		RenderEngine& operator=(const RenderEngine&) = delete;

		RenderEngine& operator=(RenderEngine&&) = delete;

		~RenderEngine();

		// Clear the screen and use the projection to map world coordinates onto the window
		void beginFrame(const glm::mat4& projection);

		// Current framebuffer size in pixels, kept up to date by the resize callback
		[[nodiscard]] glm::ivec2 framebufferSize() const { return m_framebufferSize; }

		// Window size in screen coordinates (what the constructor takes), or nullopt while the window
		// is minimized or maximized: then it is not the size to restore next time
		[[nodiscard]] std::optional<glm::ivec2> restorableWindowSize() const;

		// Native window handle, for attaching UI backends
		[[nodiscard]] GLFWwindow* nativeWindow() const { return m_window.get(); }

		// Swap buffers and poll events
		void endFrame() const;

		// Check if window should close
		[[nodiscard]] bool shouldClose() const;

		// Seconds since the engine was created
		[[nodiscard]] static float time();

		void drawFilledCircle(glm::vec2 center, float radius, const Color& color, int segments = 100);

		void drawCircleOutline(glm::vec2 center, float radius, const Color& color, float lineWidth,
								int segments = 100);

		// Draws every other segment of the circle
		void drawDashedCircle(glm::vec2 center, float radius, const Color& color, float lineWidth,
							int segments = 100);

		void drawPoint(glm::vec2 pos, float size, const Color& color) const;

		// Round points with a soft edge, `size` pixels across
		void drawPoints(std::span<const ColoredPoint> points, float size) const;

		// Polyline with a color per vertex (interpolated along the segments)
		void drawLineStrip(std::span<const ColoredPoint> vertices, float lineWidth);

	private:
		static constexpr Color kBackgroundColor{0.06f, 0.06f, 0.08f, 1.0f};

		struct GlfwContext {
			GlfwContext();

			GlfwContext(const GlfwContext&) = delete;

			GlfwContext& operator=(const GlfwContext&) = delete;

			~GlfwContext();
		};

		// Uploads the vertices and draws them; mode is a GL primitive type (GL_LINE_STRIP, ...)
		void drawVertices(unsigned int mode, std::span<const ColoredPoint> vertices) const;

		// Reused vertex storage for primitives built on the CPU (circles, thick lines)
		std::vector<ColoredPoint> m_scratch;
		// Reused storage for the points of a circle outline before it becomes a thick strip
		std::vector<ColoredPoint> m_circlePoints;
		// Declared before m_window so glfwTerminate runs after the window is destroyed
		// Do not change order
		GlfwContext m_glfw;
		std::unique_ptr<GLFWwindow, void(*)(GLFWwindow*)> m_window;
		glm::ivec2 m_framebufferSize{0};

		unsigned int m_program = 0;      // GLuint
		int m_projectionLocation = -1;   // GLint
		int m_roundPointsLocation = -1;  // GLint

		unsigned int m_vao = 0;
		unsigned int m_vbo = 0;
		float m_worldPerPixel = 1.f;
	};
} // namespace RenderModule
