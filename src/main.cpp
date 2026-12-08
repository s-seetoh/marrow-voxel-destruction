#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cstdio>
#include <exception>

#include "Camera.h"
#include "Shader.h"

namespace {

// Unit cube, 36 vertices: position (xyz) + normal (xyz).
const float kCube[] = {
    // -Z
    -0.5f,-0.5f,-0.5f, 0,0,-1,  0.5f, 0.5f,-0.5f, 0,0,-1,  0.5f,-0.5f,-0.5f, 0,0,-1,
     0.5f, 0.5f,-0.5f, 0,0,-1, -0.5f,-0.5f,-0.5f, 0,0,-1, -0.5f, 0.5f,-0.5f, 0,0,-1,
    // +Z
    -0.5f,-0.5f, 0.5f, 0,0,1,   0.5f,-0.5f, 0.5f, 0,0,1,   0.5f, 0.5f, 0.5f, 0,0,1,
     0.5f, 0.5f, 0.5f, 0,0,1,  -0.5f, 0.5f, 0.5f, 0,0,1,  -0.5f,-0.5f, 0.5f, 0,0,1,
    // -X
    -0.5f, 0.5f, 0.5f, -1,0,0, -0.5f, 0.5f,-0.5f, -1,0,0, -0.5f,-0.5f,-0.5f, -1,0,0,
    -0.5f,-0.5f,-0.5f, -1,0,0, -0.5f,-0.5f, 0.5f, -1,0,0, -0.5f, 0.5f, 0.5f, -1,0,0,
    // +X
     0.5f, 0.5f, 0.5f, 1,0,0,   0.5f,-0.5f,-0.5f, 1,0,0,   0.5f, 0.5f,-0.5f, 1,0,0,
     0.5f,-0.5f,-0.5f, 1,0,0,   0.5f, 0.5f, 0.5f, 1,0,0,   0.5f,-0.5f, 0.5f, 1,0,0,
    // -Y
    -0.5f,-0.5f,-0.5f, 0,-1,0,  0.5f,-0.5f,-0.5f, 0,-1,0,  0.5f,-0.5f, 0.5f, 0,-1,0,
     0.5f,-0.5f, 0.5f, 0,-1,0, -0.5f,-0.5f, 0.5f, 0,-1,0, -0.5f,-0.5f,-0.5f, 0,-1,0,
    // +Y
    -0.5f, 0.5f,-0.5f, 0,1,0,   0.5f, 0.5f, 0.5f, 0,1,0,   0.5f, 0.5f,-0.5f, 0,1,0,
     0.5f, 0.5f, 0.5f, 0,1,0,  -0.5f, 0.5f,-0.5f, 0,1,0,  -0.5f, 0.5f, 0.5f, 0,1,0,
};

void glfwError(int code, const char* msg) { std::fprintf(stderr, "GLFW %d: %s\n", code, msg); }

float axis(GLFWwindow* w, int pos, int neg) {
    return float(glfwGetKey(w, pos) == GLFW_PRESS) - float(glfwGetKey(w, neg) == GLFW_PRESS);
}

int run() {
    glfwSetErrorCallback(glfwError);
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "Renderer", nullptr, nullptr);
    if (!window) { glfwTerminate(); return 1; }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) { std::fprintf(stderr, "glewInit failed\n"); return 1; }
    std::printf("OpenGL %s | %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_MULTISAMPLE);

    GLuint vao, vbo;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof kCube, kCube, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    {
        Shader lit(SHADER_DIR "lit.vert", SHADER_DIR "lit.frag");
        Camera cam;
        double lastX = 0, lastY = 0, lastTime = glfwGetTime();
        glfwGetCursorPos(window, &lastX, &lastY);

        while (!glfwWindowShouldClose(window)) {
            const double now = glfwGetTime();
            const float dt = float(now - lastTime);
            lastTime = now;
            glfwPollEvents();
            if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, true);

            // Hold right mouse to look around; WASD + Q/E to fly.
            double x, y;
            glfwGetCursorPos(window, &x, &y);
            const bool looking = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
            glfwSetInputMode(window, GLFW_CURSOR, looking ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
            if (looking) cam.look(float(x - lastX), float(y - lastY));
            lastX = x; lastY = y;
            cam.move({axis(window, GLFW_KEY_D, GLFW_KEY_A), axis(window, GLFW_KEY_E, GLFW_KEY_Q),
                      axis(window, GLFW_KEY_W, GLFW_KEY_S)}, dt);

            int fbw, fbh;
            glfwGetFramebufferSize(window, &fbw, &fbh);
            if (fbw == 0 || fbh == 0) continue; // minimized
            glViewport(0, 0, fbw, fbh);
            glClearColor(0.05f, 0.06f, 0.08f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            const glm::vec3 lightPos(2.0f * std::cos(float(now)), 3.0f, 2.0f * std::sin(float(now)));
            lit.use();
            lit.set("uView", cam.view());
            lit.set("uProj", cam.projection(float(fbw) / float(fbh)));
            lit.set("uCameraPos", cam.position);
            lit.set("uLightPos", lightPos);
            lit.set("uLightColor", glm::vec3(1.0f, 0.95f, 0.9f));
            lit.set("uShininess", 64.0f);
            glBindVertexArray(vao);

            // Floor
            lit.set("uModel", glm::scale(glm::translate(glm::mat4(1), {0, -0.55f, 0}), {10, 0.1f, 10}));
            lit.set("uAlbedo", glm::vec3(0.6f));
            glDrawArrays(GL_TRIANGLES, 0, 36);

            // Spinning cube
            lit.set("uModel", glm::rotate(glm::translate(glm::mat4(1), {0, 0.5f, 0}), float(now) * 0.6f,
                                          glm::normalize(glm::vec3(0.3f, 1, 0.2f))));
            lit.set("uAlbedo", glm::vec3(0.9f, 0.35f, 0.2f));
            glDrawArrays(GL_TRIANGLES, 0, 36);

            glfwSwapBuffers(window);
        }
    } // Shader destroyed while the GL context still exists

    glDeleteBuffers(1, &vbo);
    glDeleteVertexArrays(1, &vao);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

} // namespace

int main() {
    try {
        return run();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Fatal: %s\n", e.what());
        glfwTerminate();
        return 1;
    }
}
