#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <stb_image_write.h>

#include <algorithm>
#include <cstdio>
#include <exception>
#include <string>
#include <vector>

#include "Camera.h"
#include "Model.h"
#include "Shader.h"

namespace {

// Unit cube, 36 vertices: position (xyz) + normal (xyz). Used for the floor.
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

// Scales and moves a model so it is ~2 units tall/wide and stands on the origin.
glm::mat4 fitToUnit(const Model& model) {
    const glm::vec3 size = model.boundsMax - model.boundsMin;
    const float extent = std::max({size.x, size.y, size.z, 1e-4f});
    const glm::vec3 base((model.boundsMin.x + model.boundsMax.x) * 0.5f, model.boundsMin.y,
                         (model.boundsMin.z + model.boundsMax.z) * 0.5f);
    return glm::scale(glm::mat4(1.0f), glm::vec3(2.0f / extent)) * glm::translate(glm::mat4(1.0f), -base);
}

bool saveScreenshot(const char* path, int w, int h) {
    std::vector<unsigned char> pixels(size_t(w) * size_t(h) * 3);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    stbi_flip_vertically_on_write(1); // GL rows start at the bottom
    return stbi_write_png(path, w, h, 3, pixels.data(), w * 3) != 0;
}

int run(int argc, char** argv) {
    std::string modelPath = ASSET_DIR "models/Cube/Cube.gltf";
    const char* screenshotPath = nullptr;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--screenshot" && i + 1 < argc) screenshotPath = argv[++i];
        else modelPath = arg;
    }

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
    const GLuint whiteTex = makeWhiteTexture();

    int exitCode = 0;
    {
        Shader lit(SHADER_DIR "lit.vert", SHADER_DIR "lit.frag");
        Model model(modelPath);
        const glm::mat4 fit = fitToUnit(model);
        Camera cam;
        double lastX = 0, lastY = 0, lastTime = glfwGetTime();
        glfwGetCursorPos(window, &lastX, &lastY);
        int frame = 0;

        while (!glfwWindowShouldClose(window)) {
            // Screenshot mode uses a fixed time so the image is reproducible.
            const double now = screenshotPath ? 0.8 : glfwGetTime();
            const float dt = float(glfwGetTime() - lastTime);
            lastTime = glfwGetTime();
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

            const glm::vec3 lightPos(3.0f * std::cos(float(now)), 4.0f, 3.0f * std::sin(float(now)));
            lit.use();
            lit.set("uView", cam.view());
            lit.set("uProj", cam.projection(float(fbw) / float(fbh)));
            lit.set("uCameraPos", cam.position);
            lit.set("uLightPos", lightPos);
            lit.set("uLightColor", glm::vec3(1.0f, 0.95f, 0.9f));
            lit.set("uShininess", 64.0f);

            // Floor
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, whiteTex);
            lit.set("uModel", glm::scale(glm::translate(glm::mat4(1), {0, -0.55f, 0}), {10, 0.1f, 10}));
            lit.set("uBaseColor", glm::vec4(0.6f, 0.6f, 0.6f, 1.0f));
            glBindVertexArray(vao);
            glDrawArrays(GL_TRIANGLES, 0, 36);

            // Model, slowly turning on the floor
            const glm::mat4 turn = glm::rotate(glm::translate(glm::mat4(1), {0, -0.5f, 0}), float(now) * 0.4f, {0, 1, 0});
            model.draw(lit, turn * fit);

            if (screenshotPath && ++frame == 3) { // a few frames so the driver has settled
                if (saveScreenshot(screenshotPath, fbw, fbh)) std::printf("Saved %s\n", screenshotPath);
                else { std::fprintf(stderr, "Could not write %s\n", screenshotPath); exitCode = 1; }
                break;
            }
            glfwSwapBuffers(window);
        }
    } // Shader and Model destroyed while the GL context still exists

    glDeleteTextures(1, &whiteTex);
    glDeleteBuffers(1, &vbo);
    glDeleteVertexArrays(1, &vao);
    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Fatal: %s\n", e.what());
        glfwTerminate();
        return 1;
    }
}
