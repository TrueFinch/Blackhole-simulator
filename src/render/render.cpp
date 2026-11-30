//
// Created by Vladimir Glushkov on 25.11.2026.
//

#include "render/render.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include "core/constants.h"

namespace {
	constexpr const char* kVertexShader = R"glsl(
#version 330 core
layout(location = 0) in vec2 aPos;    // ColoredPoint::pos
layout(location = 1) in vec4 aColor;  // ColoredPoint::color
uniform mat4 uProjection;
out vec4 vColor;
void main() {
	gl_Position = uProjection * vec4(aPos, 0.0, 1.0);
	vColor = aColor;
}
)glsl";

	constexpr const char* kFragmentShader = R"glsl(
#version 330 core
in vec4 vColor;
uniform bool uRoundPoints;  // gl_PointCoord is only defined while drawing points
out vec4 fragColor;
void main() {
	float alpha = vColor.a;
	if (uRoundPoints) {
		// Fade out over about one pixel at the edge of the inscribed circle
		float d = length(gl_PointCoord - vec2(0.5));
		float edge = fwidth(d);
		alpha *= 1.0 - smoothstep(0.5 - edge, 0.5, d);
	}
	fragColor = vec4(vColor.rgb, alpha);
}
)glsl";

	GLuint compileShader(GLenum type, const char* source) {
		const GLuint shader = glCreateShader(type);
		glShaderSource(shader, 1, &source, nullptr);
		glCompileShader(shader);

		GLint ok = GL_FALSE;
		glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
		if (ok != GL_TRUE) {
			GLint length = 0;
			glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
			std::string log(static_cast<std::size_t>(length), '\0');
			glGetShaderInfoLog(shader, length, nullptr, log.data());
			glDeleteShader(shader);
			throw std::runtime_error("Shader compilation failed: " + log);
		}
		return shader;
	}

	GLuint linkProgram(const char* vertexSource, const char* fragmentSource) {
		const GLuint vertex = compileShader(GL_VERTEX_SHADER, vertexSource);
		// ReSharper disable once CppInitializedValueIsAlwaysRewritten
		GLuint fragment = 0;
		try {
			fragment = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
		} catch (...) {
			glDeleteShader(vertex);
			throw;
		}

		const GLuint program = glCreateProgram();
		glAttachShader(program, vertex);
		glAttachShader(program, fragment);
		glLinkProgram(program);
		// The program keeps the compiled code; the shader objects are no longer needed
		glDeleteShader(vertex);
		glDeleteShader(fragment);

		GLint ok = GL_FALSE;
		glGetProgramiv(program, GL_LINK_STATUS, &ok);
		if (ok != GL_TRUE) {
			GLint length = 0;
			glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
			std::string log(static_cast<std::size_t>(length), '\0');
			glGetProgramInfoLog(program, length, nullptr, log.data());
			glDeleteProgram(program);
			throw std::runtime_error("Shader program linking failed: " + log);
		}
		return program;
	}

	glm::vec2 pointOnCircle(glm::vec2 center, float radius, int i, int segments) {
		const auto angle = static_cast<float>(i) * 2.0f * PhysicsModule::kPi / static_cast<float>(segments);
		return {center.x + radius * std::cos(angle), center.y + radius * std::sin(angle)};
	}

	void GLAPIENTRY onGlDebugMessage(GLenum /*source*/, GLenum /*type*/, GLuint /*id*/,
									const GLenum severity, GLsizei /*length*/, const GLchar* message,
									const void* /*userParam*/) {
		if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) {
			return;
		}
		std::cerr << "GL: " << message << "\n";
	}

	// Appends a triangle strip `2 * halfWidth` wide along the polyline; `closed` joins the last point to the first
	void appendThickStrip(std::span<const RenderModule::ColoredPoint> points, float halfWidth, bool closed,
						  std::vector<RenderModule::ColoredPoint>& out) {
		const std::size_t n = points.size();
		if (n < 2) {
			return;
		}
		const std::size_t base = out.size();
		for (std::size_t i = 0; i < n; ++i) {
			const glm::vec2 p = points[i].pos;
			const bool hasPrev = closed || i > 0;
			const bool hasNext = closed || i + 1 < n;
			const glm::vec2 prev = points[(i + n - 1) % n].pos;
			const glm::vec2 next = points[(i + 1) % n].pos;

			const glm::vec2 dirOut = hasNext ? glm::normalize(next - p) : glm::normalize(p - prev);
			const glm::vec2 dirIn = hasPrev ? glm::normalize(p - prev) : dirOut;
			const glm::vec2 normal{-dirOut.y, dirOut.x};

			glm::vec2 miter = normal;
			float length = halfWidth;
			if (const glm::vec2 sum = dirIn + dirOut; glm::dot(sum, sum) > 1e-6f) {  // not a U-turn
				const glm::vec2 tangent = glm::normalize(sum);
				miter = {-tangent.y, tangent.x};
				// Longer at a corner to keep the width; clamped so sharp turns do not grow spikes
				length = halfWidth / std::max(glm::dot(miter, normal), 0.5f);
			}
			out.push_back({p + miter * length, points[i].color});
			out.push_back({p - miter * length, points[i].color});
		}
		if (closed) {
			// Copies first: push_back may reallocate and invalidate references into `out`
			const auto first = out[base];
			const auto second = out[base + 1];
			out.push_back(first);
			out.push_back(second);
		}
	}
} // namespace

RenderModule::RenderEngine::GlfwContext::GlfwContext() {
	glfwSetErrorCallback([](const int error_code, const char* error_message) {
		std::cerr << "GLFW error: " << error_code << ": " << error_message << std::endl;
	});
	if (glfwInit() == GLFW_FALSE) {
		throw std::runtime_error("GLFW initialization failed");
	}
}

RenderModule::RenderEngine::GlfwContext::~GlfwContext() {
	glfwTerminate();
}

void RenderModule::RenderEngine::drawVertices(unsigned int mode, std::span<const ColoredPoint> vertices) const {
	if (vertices.empty()) {
		return;
	}
	glUseProgram(m_program);
	glBindVertexArray(m_vao);
	glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size_bytes()), vertices.data(),
				 GL_STREAM_DRAW);
	glDrawArrays(mode, 0, static_cast<GLsizei>(vertices.size()));
}

RenderModule::RenderEngine::RenderEngine(int width, int height, std::string_view title)
	: m_window(nullptr, &glfwDestroyWindow) {
	static_assert(std::is_same_v<GLuint, unsigned int>, "GLuint must be unsigned int");
	static_assert(sizeof(ColoredPoint) == 6 * sizeof(float),
				"ColoredPoint must be tightly packed: it is uploaded to the GPU as is");
#ifndef NDEBUG
	glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
#endif

	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);  // macOS only creates forward-compatible contexts
#endif
	// 4x multisample antialiasing for every primitive
	glfwWindowHint(GLFW_SAMPLES, 4);

	m_window.reset(glfwCreateWindow(width, height, title.data(), nullptr, nullptr));

	if (!m_window) {
		throw std::runtime_error("GLFW window creation failed");
	}

	// Make the OpenGL context current for this window
	// Only one context can be current per thread
	// This binds all OpenGL call to this specific window
	glfwMakeContextCurrent(m_window.get());

	// Enable VSync to limit frame rate to monitor refresh rate
	// glfwSwapInterval sets minimum count of the screen updates
	// between buffers swap
	glfwSwapInterval(1);

	// Set glewExperimental to GL_TRUE first
	glewExperimental = GL_TRUE;
	// Then call glewInit and check if it returns GLEW_OK
	if (const auto err_code = glewInit(); err_code != GLEW_OK) {
		std::cerr << "GLEW error: " << glewGetErrorString(err_code) << '\n';
		throw std::runtime_error("GLEW initialization failed");
	}

	// glewInit may query extensions the legacy way, which is an error in a core context: discard it
	glGetError();

	if (glDebugMessageCallback != nullptr) {
		glEnable(GL_DEBUG_OUTPUT);
		// Call the callback inside the failing GL call, so a breakpoint shows the culprit in the stack
		glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
		glDebugMessageCallback(onGlDebugMessage, nullptr);
	}

	// Sets the rendering area within the window
	glfwGetFramebufferSize(m_window.get(), &m_framebufferSize.x, &m_framebufferSize.y);
	glViewport(0, 0, m_framebufferSize.x, m_framebufferSize.y);
	// Follow window resizes; the engine is neither copyable nor movable, so `this` stays valid
	glfwSetWindowUserPointer(m_window.get(), this);
	glfwSetFramebufferSizeCallback(m_window.get(), [](GLFWwindow* window, int width, int height) {
		auto* self = static_cast<RenderEngine*>(glfwGetWindowUserPointer(window));
		self->m_framebufferSize = {width, height};
		glViewport(0, 0, width, height);
	});

	// GL_BLEND with GL_SRC_ALPHA blends those pixels with the background,
	// it also makes the fading ray trails transparent
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	m_program = linkProgram(kVertexShader, kFragmentShader);
	m_projectionLocation = glGetUniformLocation(m_program, "uProjection");
	m_roundPointsLocation = glGetUniformLocation(m_program, "uRoundPoints");

	glGenVertexArrays(1, &m_vao);
	glGenBuffers(1, &m_vbo);

	glBindVertexArray(m_vao);  // from here on, attribute setup is recorded into m_vao
	glBindBuffer(GL_ARRAY_BUFFER, m_vbo);

	constexpr auto kStride = static_cast<GLsizei>(sizeof(ColoredPoint));
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, kStride,
						  reinterpret_cast<const void*>(offsetof(ColoredPoint, pos)));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, kStride,
						  reinterpret_cast<const void*>(offsetof(ColoredPoint, color)));

	glBindVertexArray(0);

#ifndef NDEBUG
	GLint profile = 0;
	glGetIntegerv(GL_CONTEXT_PROFILE_MASK, &profile);
	std::cerr << "OpenGL " << glGetString(GL_VERSION)
			  << ((profile & GL_CONTEXT_CORE_PROFILE_BIT) ? " core" : " compatibility") << '\n';
#endif
}

RenderModule::RenderEngine::~RenderEngine() {
	glDeleteBuffers(1, &m_vbo);
	glDeleteVertexArrays(1, &m_vao);

	glDeleteProgram(m_program);
}

void RenderModule::RenderEngine::beginFrame(const glm::mat4& projection) {
	// Clear screen with the background color
	glClearColor(kBackgroundColor.r, kBackgroundColor.g, kBackgroundColor.b, kBackgroundColor.a);
	glClear(GL_COLOR_BUFFER_BIT);

	// Map world coordinates onto the viewport
	glUseProgram(m_program);
	glUniformMatrix4fv(m_projectionLocation, 1, GL_FALSE, &projection[0][0]);

	// One pixel in world units, to give lines a width in pixels like glLineWidth did
	if (m_framebufferSize.x > 0) {  // 0 while the window is minimized
		m_worldPerPixel = 2.f / (projection[0][0] * static_cast<float>(m_framebufferSize.x));
	}
}

void RenderModule::RenderEngine::endFrame() const {
	// Swap buffers (double buffering)
	glfwSwapBuffers(m_window.get());
	// Process the user input and window events
	glfwPollEvents();
}

std::optional<glm::ivec2> RenderModule::RenderEngine::restorableWindowSize() const {
	GLFWwindow* window = m_window.get();
	if (glfwGetWindowAttrib(window, GLFW_ICONIFIED) == GLFW_TRUE ||
		glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE) {
		return std::nullopt;
	}
	glm::ivec2 size;
	glfwGetWindowSize(window, &size.x, &size.y);
	if (size.x <= 0 || size.y <= 0) {
		return std::nullopt;
	}
	return size;
}

bool RenderModule::RenderEngine::shouldClose() const {
	return glfwWindowShouldClose(m_window.get()) == GLFW_TRUE;
}

float RenderModule::RenderEngine::time() {
	return static_cast<float>(glfwGetTime());
}

void RenderModule::RenderEngine::drawFilledCircle(
	glm::vec2 center, float radius, const Color& color, int segments
) {
	m_scratch.clear();
	m_scratch.push_back({center, color});
	for (auto i = 0; i <= segments; ++i) {
		m_scratch.push_back({pointOnCircle(center, radius, i, segments), color});
	}
	drawVertices(GL_TRIANGLE_FAN, m_scratch);
}

void RenderModule::RenderEngine::drawCircleOutline(
	glm::vec2 center, float radius, const Color& color, float lineWidth, int segments
) {
	m_scratch.clear();
	m_circlePoints.clear();
	m_circlePoints.reserve(segments);
	for (auto i = 0; i < segments; ++i) {
		m_circlePoints.push_back({pointOnCircle(center, radius, i, segments), color});
	}
	appendThickStrip(m_circlePoints, 0.5f * lineWidth * m_worldPerPixel, true, m_scratch);
	drawVertices(GL_TRIANGLE_STRIP, m_scratch);
}

void RenderModule::RenderEngine::drawDashedCircle(
	glm::vec2 center, float radius, const Color& color, float lineWidth, int segments
) {
	const float halfWidth = 0.5f * lineWidth * m_worldPerPixel;
	m_scratch.clear();
	// Every other segment is a dash: an independent quad of two triangles
	for (auto i = 0; i < segments; i += 2) {
		const glm::vec2 p1 = pointOnCircle(center, radius, i, segments);
		const glm::vec2 p2 = pointOnCircle(center, radius, i + 1, segments);
		const glm::vec2 dir = glm::normalize(p2 - p1);
		const glm::vec2 n = glm::vec2{-dir.y, dir.x} * halfWidth;
		const ColoredPoint a{p1 + n, color};
		const ColoredPoint b{p1 - n, color};
		const ColoredPoint c{p2 + n, color};
		const ColoredPoint d{p2 - n, color};
		m_scratch.insert(m_scratch.end(), {a, b, c, c, b, d});
	}
	drawVertices(GL_TRIANGLES, m_scratch);
}

void RenderModule::RenderEngine::drawPoint(glm::vec2 pos, float size, const Color& color) const {
	const ColoredPoint point{pos, color};
	drawPoints({&point, 1}, size);
}

void RenderModule::RenderEngine::drawPoints(std::span<const ColoredPoint> points, float size) const {
	glUseProgram(m_program); // glUniform* writes to the current program
	glUniform1i(m_roundPointsLocation, GL_TRUE);
	glPointSize(size);
	drawVertices(GL_POINTS, points);
	// The uniform stays in the program: switch it off for lines and triangles
	glUniform1i(m_roundPointsLocation, GL_FALSE);
}

void RenderModule::RenderEngine::drawLineStrip(std::span<const ColoredPoint> vertices, float lineWidth) {
	m_scratch.clear();
	appendThickStrip(vertices, 0.5f * lineWidth * m_worldPerPixel, false, m_scratch);
	drawVertices(GL_TRIANGLE_STRIP, m_scratch);
}
