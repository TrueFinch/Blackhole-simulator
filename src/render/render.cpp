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
out vec4 fragColor;
void main() {
	fragColor = vColor;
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

	void setColor(const RenderModule::Color& color) {
		glColor4f(color.r, color.g, color.b, color.a);
	}

	void GLAPIENTRY onGlDebugMessage(GLenum /*source*/, GLenum /*type*/, GLuint /*id*/,
									const GLenum severity, GLsizei /*length*/, const GLchar* message,
									const void* /*userParam*/) {
		if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) {
			return;
		}
		std::cerr << "GL: " << message << "\n";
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

RenderModule::RenderEngine::RenderEngine(int width, int height, std::string_view title)
	: m_window(nullptr, &glfwDestroyWindow) {
	static_assert(std::is_same_v<GLuint, unsigned int>, "GLuint must be unsigned int");
	static_assert(sizeof(ColoredPoint) == 6 * sizeof(float),
				"ColoredPoint must be tightly packed: it is uploaded to the GPU as is");
#ifndef NDEBUG
	glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GL_TRUE);
#endif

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

	// todo move parameter to settings
	// Enable visual polish features (GL_LINE_SMOOTH, GL_BLEND, GL_NICEST hint)
	// Generates partially transparent edge pixels
	glEnable(GL_LINE_SMOOTH);
	glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
	// GL_BLEND with GL_SRC_ALPHA blends those pixels with the background,
	// it also makes the fading ray trails transparent
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	m_program = linkProgram(kVertexShader, kFragmentShader);
	m_projectionLocation = glGetUniformLocation(m_program, "uProjection");

	// buffer and vertex array must inited after program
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
}

RenderModule::RenderEngine::~RenderEngine() {
	// buffer and vertex array must be deleted before program
	glDeleteBuffers(1, &m_vbo);
	glDeleteVertexArrays(1, &m_vao);

	glDeleteProgram(m_program);
}

void RenderModule::RenderEngine::beginFrame(const glm::mat4& projection) { // NOLINT(*-convert-member-functions-to-static)
	// Clear screen with the background color
	glClearColor(kBackgroundColor.r, kBackgroundColor.g, kBackgroundColor.b, kBackgroundColor.a);
	glClear(GL_COLOR_BUFFER_BIT);

	// todo glMatrixMode, glLoadMatrixf, glBegin/glVertex/glColor is legacy API -> replace later
	// Map world coordinates onto the viewport
	glMatrixMode(GL_PROJECTION);
	glLoadMatrixf(&projection[0][0]);
	glMatrixMode(GL_MODELVIEW);
	glLoadIdentity();
}

void RenderModule::RenderEngine::endFrame() const {
	// Swap buffers (double buffering)
	glfwSwapBuffers(m_window.get());
	// Process the user input and window events
	glfwPollEvents();
}

bool RenderModule::RenderEngine::shouldClose() const {
	return glfwWindowShouldClose(m_window.get()) == GLFW_TRUE;
}

float RenderModule::RenderEngine::time() {
	return static_cast<float>(glfwGetTime());
}

void RenderModule::RenderEngine::drawFilledCircle( // NOLINT(*-convert-member-functions-to-static)
	glm::vec2 center, float radius, const Color& color, int segments
) {
	setColor(color);
	glBegin(GL_TRIANGLE_FAN);
	glVertex2f(center.x, center.y);
	for (auto i = 0; i <= segments; ++i) {
		const auto p = pointOnCircle(center, radius, i, segments);
		glVertex2f(p.x, p.y);
	}
	glEnd();
}

void RenderModule::RenderEngine::drawCircleOutline( // NOLINT(*-convert-member-functions-to-static)
	glm::vec2 center, float radius, const Color& color, float lineWidth, int segments
) {
	setColor(color);
	glLineWidth(lineWidth);
	glBegin(GL_LINE_LOOP);
	for (auto i = 0; i < segments; ++i) {
		const auto p = pointOnCircle(center, radius, i, segments);
		glVertex2f(p.x, p.y);
	}
	glEnd();
}

void RenderModule::RenderEngine::drawDashedCircle( // NOLINT(*-convert-member-functions-to-static)
	glm::vec2 center, float radius, const Color& color, float lineWidth, int segments
) {
	setColor(color);
	glLineWidth(lineWidth);
	glBegin(GL_LINES);
	// Draw every other segment to create dashes
	for (auto i = 0; i < segments; i += 2) {
		const auto p1 = pointOnCircle(center, radius, i, segments);
		const auto p2 = pointOnCircle(center, radius, i + 1, segments);
		glVertex2f(p1.x, p1.y);
		glVertex2f(p2.x, p2.y);
	}
	glEnd();
}

void RenderModule::RenderEngine::drawPoint(glm::vec2 pos, float size, const Color& color) {
	const ColoredPoint point{pos, color};
	drawPoints({&point, 1}, size);
}

void RenderModule::RenderEngine::drawPoints(std::span<const ColoredPoint> points, float size) { // NOLINT(*-convert-member-functions-to-static)
	glPointSize(size);
	glBegin(GL_POINTS);
	for (const auto& [pos, color]: points) {
		setColor(color);
		glVertex2f(pos.x, pos.y);
	}
	glEnd();
}

void RenderModule::RenderEngine::drawLineStrip(std::span<const ColoredPoint> vertices, float lineWidth) { // NOLINT(*-convert-member-functions-to-static)
	if (vertices.size() < 2) {
		return;
	}
	glLineWidth(lineWidth);
	glBegin(GL_LINE_STRIP);
	for (const auto& [pos, color]: vertices) {
		setColor(color);
		glVertex2f(pos.x, pos.y);
	}
	glEnd();
}
