#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cstdio>
#include <exception>
#include <string>
#include <vector>

#include "Camera.h"
#include "Model.h"
#include "Physics.h"
#include "Shader.h"
#include "ShadowMap.h"
#include "Zombie.h"

#include <memory>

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

// World-space direction from the camera through the mouse cursor.
glm::vec3 mouseRay(GLFWwindow* window, const Camera& cam, float aspect) {
    double mx, my;
    int ww, wh;
    glfwGetCursorPos(window, &mx, &my);
    glfwGetWindowSize(window, &ww, &wh);
    const glm::vec4 ndc(2.0f * float(mx) / float(ww) - 1.0f, 1.0f - 2.0f * float(my) / float(wh), 1.0f, 1.0f);
    glm::vec4 farPoint = glm::inverse(cam.projection(aspect) * cam.view()) * ndc;
    farPoint /= farPoint.w;
    return glm::normalize(glm::vec3(farPoint) - cam.position);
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
    std::string modelPath; // empty = zombie demo
    std::string skinPath;
    const char* screenshotPath = nullptr;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--screenshot" && i + 1 < argc) screenshotPath = argv[++i];
        else if (arg == "--skin" && i + 1 < argc) skinPath = argv[++i];
        else if (arg == "--export-skin" && i + 1 < argc) {
            const bool ok = Zombie::exportDefaultSkin(argv[++i]);
            std::printf(ok ? "Wrote %s\n" : "Could not write %s\n", argv[i]);
            return ok ? 0 : 1;
        } else modelPath = arg;
    }

    glfwSetErrorCallback(glfwError);
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "Marrow", nullptr, nullptr);
    if (!window) { glfwTerminate(); return 1; }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) { std::fprintf(stderr, "glewInit failed\n"); return 1; }
    std::printf("OpenGL %s | %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));

    glEnable(GL_DEPTH_TEST);
    // Attribute 3 (voxel layer look) is only supplied by the zombie; everything else reads this constant (= textured).
    glVertexAttrib4f(3, 0.0f, 0.0f, 0.0f, 0.0f);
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

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr; // don't litter imgui.ini next to the exe
    // Bake the font at 2x so the panel stays sharp when scaled up for big windows.
    constexpr float kFontOversample = 2.0f;
    ImFontConfig fontCfg;
    fontCfg.SizePixels = 13.0f * kFontOversample;
    ImGui::GetIO().Fonts->AddFontDefault(&fontCfg);
    float uiScale = 0.0f;
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 460 core");

    int exitCode = 0;
    {
        Shader lit(SHADER_DIR "lit.vert", SHADER_DIR "lit.frag");
        Shader depth(SHADER_DIR "depth.vert", SHADER_DIR "depth.frag");
        ShadowMap shadowMap(2048);
        constexpr float kShadowRadius = 7.5f; // covers the 10x10 floor at any sun angle
        std::unique_ptr<Model> model;
        glm::mat4 fit(1.0f);
        if (!modelPath.empty()) {
            model = std::make_unique<Model>(modelPath);
            fit = fitToUnit(*model);
        }

        // Physics world: the floor plus the zombie's parts (zombie demo only).
        Physics physics;
        physics.addBox({5.0f, 0.05f, 5.0f}, {0, -0.55f, 0}, glm::quat(1, 0, 0, 0), JPH::EMotionType::Static);
        std::unique_ptr<Zombie> zombie;
        if (!model) {
            zombie = std::make_unique<Zombie>(skinPath);
            zombie->reset(physics, 0.0f);
        }
        constexpr float kStep = 1.0f / 60.0f;
        float simTime = 0.0f, accumulator = 0.0f;
        bool wasClicking = false, wasResetting = false;

        Camera cam;
        double lastX = 0, lastY = 0, lastTime = glfwGetTime();
        glfwGetCursorPos(window, &lastX, &lastY);
        int frame = 0;

        // Tweakable from the debug panel.
        float sunAngle = 5.2f, sunHeight = 0.33f, skyLight = 1.0f, shadowBias = 0.0015f;
        bool sunMoving = true, shadows = true;
        glm::vec3 lightColor(1.0f, 0.95f, 0.9f);
        float lightIntensity = 3.5f, floorMetallic = 0.0f, floorRoughness = 0.5f, zombieRoughness = 0.85f;

        while (!glfwWindowShouldClose(window)) {
            // Screenshot mode uses fixed time steps so the image is reproducible.
            const float dt = screenshotPath ? kStep : std::min(float(glfwGetTime() - lastTime), 0.1f);
            lastTime = glfwGetTime();
            glfwPollEvents();
            // The panel scales with the window: 1.0 at the default 720 px height.
            int logicalW, logicalH;
            glfwGetWindowSize(window, &logicalW, &logicalH);
            if (const float s = std::clamp(float(logicalH) / 720.0f, 0.75f, 3.0f); logicalH > 0 && s != uiScale) {
                uiScale = s;
                ImGuiStyle style; // ScaleAllSizes compounds, so start from a fresh style each time
                ImGui::StyleColorsDark(&style);
                style.ScaleAllSizes(uiScale);
                ImGui::GetStyle() = style;
                ImGui::GetIO().FontGlobalScale = uiScale / kFontOversample;
            }
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();
            // Mouse/keys over the panel belong to the panel, not the scene.
            const bool uiMouse = ImGui::GetIO().WantCaptureMouse, uiKeys = ImGui::GetIO().WantCaptureKeyboard;
            if (!uiKeys && glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS) glfwSetWindowShouldClose(window, true);

            int winW, winH;
            glfwGetFramebufferSize(window, &winW, &winH);
            const float aspect = winH > 0 ? float(winW) / float(winH) : 1.0f;
            if (zombie) {
                // Left click breaks off whatever is under the cursor; R puts the zombie back together.
                const bool clicking = !uiMouse && glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
                if (clicking && !wasClicking) {
                    const glm::vec3 dir = mouseRay(window, cam, aspect);
                    if (auto body = physics.castRay(cam.position, dir, 100.0f)) zombie->hit(physics, *body, dir);
                }
                wasClicking = clicking;
                const bool resetting = !uiKeys && glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS;
                if (resetting && !wasResetting) zombie->reset(physics, simTime);
                wasResetting = resetting;

                // Scripted shots so the screenshot shows limbs flying.
                if (screenshotPath && frame == 10)
                    for (Zombie::Part p : {Zombie::Head, Zombie::ArmR}) {
                        const glm::vec3 dir = glm::normalize(zombie->partCenter(p, physics) - cam.position);
                        if (auto body = physics.castRay(cam.position, dir, 100.0f)) zombie->hit(physics, *body, dir);
                    }

                accumulator += dt;
                while (accumulator >= kStep) {
                    simTime += kStep;
                    zombie->drive(physics, simTime, kStep);
                    physics.step(kStep);
                    accumulator -= kStep;
                }
            } else {
                simTime += dt;
            }
            const double now = screenshotPath && model ? 0.8 : simTime;

            // Hold right mouse to look around; WASD + Q/E to fly.
            double x, y;
            glfwGetCursorPos(window, &x, &y);
            const bool looking = !uiMouse && glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
            glfwSetInputMode(window, GLFW_CURSOR, looking ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
            if (looking) cam.look(float(x - lastX), float(y - lastY));
            lastX = x; lastY = y;
            if (!uiKeys)
                cam.move({axis(window, GLFW_KEY_D, GLFW_KEY_A), axis(window, GLFW_KEY_E, GLFW_KEY_Q),
                          axis(window, GLFW_KEY_W, GLFW_KEY_S)}, dt);

            ImGui::SetNextWindowPos({10, 10}, ImGuiCond_FirstUseEver);
            ImGui::Begin("Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
            ImGui::Text("%.1f FPS (%.2f ms)", ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);
            // One tab per tool; Lighting is the base every other tab builds on.
            if (ImGui::BeginTabBar("Tools")) {
                if (ImGui::BeginTabItem("Lighting")) {
                    ImGui::SeparatorText("Sun");
                    ImGui::Checkbox("Orbit", &sunMoving);
                    ImGui::SliderAngle("Angle", &sunAngle, 0.0f, 360.0f);
                    ImGui::SliderFloat("Height", &sunHeight, 0.2f, 5.0f);
                    ImGui::ColorEdit3("Colour", &lightColor.x);
                    ImGui::SliderFloat("Intensity", &lightIntensity, 0.0f, 10.0f);
                    ImGui::SeparatorText("Sky");
                    ImGui::SliderFloat("Sky light", &skyLight, 0.0f, 2.0f);
                    ImGui::SeparatorText("Shadows");
                    ImGui::Checkbox("Enabled", &shadows);
                    ImGui::SliderFloat("Bias", &shadowBias, 0.0f, 0.01f, "%.4f");
                    ImGui::SeparatorText("Materials");
                    ImGui::SliderFloat("Floor metallic", &floorMetallic, 0.0f, 1.0f);
                    ImGui::SliderFloat("Floor roughness", &floorRoughness, 0.0f, 1.0f);
                    if (zombie) ImGui::SliderFloat("Model roughness", &zombieRoughness, 0.0f, 1.0f);
                    ImGui::EndTabItem();
                }
                if (zombie && ImGui::BeginTabItem("Zombie")) {
                    if (bool cut = zombie->cutaway(); ImGui::Checkbox("Cutaway (hide front half)", &cut)) zombie->setCutaway(cut);
                    if (ImGui::Button("Reassemble (R)")) zombie->reset(physics, simTime);
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::End();

            int fbw, fbh;
            glfwGetFramebufferSize(window, &fbw, &fbh);
            if (fbw == 0 || fbh == 0) { ImGui::EndFrame(); continue; } // minimized
            // Draws everything with the given shader; used for both the shadow and the main pass.
            auto drawScene = [&](const Shader& s) {
                glActiveTexture(GL_TEXTURE2); // metallic-roughness: white = use the factors as-is
                glBindTexture(GL_TEXTURE_2D, whiteTex);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, whiteTex);
                s.set("uModel", glm::scale(glm::translate(glm::mat4(1), {0, -0.55f, 0}), {10, 0.1f, 10}));
                s.set("uBaseColor", glm::vec4(0.6f, 0.6f, 0.6f, 1.0f));
                s.set("uMetallic", floorMetallic);
                s.set("uRoughness", floorRoughness);
                glBindVertexArray(vao);
                glDrawArrays(GL_TRIANGLES, 0, 36); // floor

                if (model) { // slowly turning on the floor
                    const glm::mat4 turn =
                        glm::rotate(glm::translate(glm::mat4(1), {0, -0.5f, 0}), float(now) * 0.4f, {0, 1, 0});
                    model->draw(s, turn * fit);
                }
                if (zombie) {
                    s.set("uMetallic", 0.0f);
                    s.set("uRoughness", zombieRoughness);
                    zombie->draw(s, physics);
                }
            };

            // Sun slowly circling at a fixed height so shadows sweep across the floor.
            if (sunMoving && !(screenshotPath && model)) sunAngle = std::fmod(sunAngle + dt * 0.15f, glm::two_pi<float>());
            const glm::vec3 lightDir = glm::normalize(glm::vec3(std::cos(sunAngle), sunHeight, std::sin(sunAngle)));
            const glm::mat4 lightSpace = ShadowMap::lightSpace(lightDir, kShadowRadius);

            if (shadows) {
                shadowMap.beginDepthPass();
                depth.use();
                depth.set("uLightSpace", lightSpace);
                drawScene(depth);
                shadowMap.endDepthPass(fbw, fbh);
            }

            glClearColor(0.05f, 0.06f, 0.08f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            lit.use();
            lit.set("uView", cam.view());
            lit.set("uProj", cam.projection(float(fbw) / float(fbh)));
            lit.set("uCameraPos", cam.position);
            lit.set("uLightDir", lightDir);
            lit.set("uLightColor", lightColor);
            lit.set("uLightIntensity", lightIntensity);
            lit.set("uMetallicRoughnessTex", 2);
            lit.set("uEmissive", 0.0f);
            lit.set("uLightSpace", lightSpace);
            lit.set("uShadowMap", 1);
            lit.set("uShadows", int(shadows));
            lit.set("uShadowBias", shadowBias);
            lit.set("uSkyLight", skyLight);
            shadowMap.bind(1);

            // Sky (with the sun disc): the inside of a big cube centred on the camera, drawn first
            // without depth writes so the scene covers it.
            lit.set("uSky", 1);
            lit.set("uModel", glm::scale(glm::translate(glm::mat4(1), cam.position), glm::vec3(50.0f)));
            glCullFace(GL_FRONT);
            glDepthMask(GL_FALSE);
            glBindVertexArray(vao);
            glDrawArrays(GL_TRIANGLES, 0, 36);
            glDepthMask(GL_TRUE);
            glCullFace(GL_BACK);
            lit.set("uSky", 0);
            drawScene(lit);

            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            // Model shots need a few frames for the driver to settle; zombie shots wait for limbs to fly.
            if (screenshotPath && ++frame == (zombie ? 40 : 3)) {
                if (saveScreenshot(screenshotPath, fbw, fbh)) std::printf("Saved %s\n", screenshotPath);
                else { std::fprintf(stderr, "Could not write %s\n", screenshotPath); exitCode = 1; }
                break;
            }
            glfwSwapBuffers(window);
        }
    } // GL objects destroyed while the context still exists

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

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
