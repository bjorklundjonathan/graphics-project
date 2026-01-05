/*
 *  main.cpp
 *  swTracer
 *
 *  Created by Michael Doggett on 2021-09-23.
 *  Copyright (c) 2021 Michael Doggett
 */
#define _USE_MATH_DEFINES
#include <cfloat>
#include <cmath>
#include <chrono>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include "swCamera.h"
#include "swIntersection.h"
#include "swMaterial.h"
#include "swRay.h"
#include "swScene.h"
#include "swSphere.h"
#include "swVec3.h"
#include <omp.h>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <vector>

#include <fstream>
#include <sstream>
#include <string>
#include <iostream>
#include <filesystem>
#include <random>

#include "core/opengl.hpp"
#include "core/ShaderProgramManager.hpp"

#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>

// OpenGL variables
GLuint quadVAO, quadVBO;
GLuint shaderProgram;
GLuint accumulationFBO = 0;
GLuint accumulatedTextures[2] = {0, 0};
int currentAccumTexture = 0;
int accumulationSamples = 0;
bool needsReset = false;
sw::Vec3 cameraPos, cameraLookAt, cameraUp;
float fov;
int width, height;
int frameCount = 0;
sw::Vec3 lightPos;
int maxDepth = 10;
const float CAMERA_SPEED = 20.0f; // units per second
float yaw = 0.0f;
float pitch = 0.0f;
bool yawPitchInitialized = false;

// Shader manager
ShaderProgramManager shaderManager;

using namespace sw;

// Cross product function for Vec3
sw::Vec3 cross(const sw::Vec3& a, const sw::Vec3& b) {
    return sw::Vec3(a.y() * b.z() - a.z() * b.y(),
                    a.z() * b.x() - a.x() * b.z(),
                    a.x() * b.y() - a.y() * b.x());
}

inline float clamp(float x, float min, float max) {
    if (x < min) return min;
    if (x > max) return max;
    return x;
}

float uniform() {
    // Will be used to obtain a seed for the random number engine
    static std::random_device rd;
    // Standard mersenne_twister_engine seeded with rd()
    static std::mt19937 gen(rd());
    static std::uniform_real_distribution<float> dis(0.0f, 1.0f);
    return dis(gen);
}

void writeColor(int index, Vec3 p, uint8_t *pixels) {
    // gamma correct for gamma=2.2, x^(1/gamma), more see :
    // https://www.geeks3d.com/20101001/tutorial-gamma-correction-a-story-of-linearity/
    for (int n = 0; n < 3; n++) {
        p.m[n] = pow(p.m[n], 1.0f / 2.2f);
        pixels[index + n] = (uint8_t)(256 * clamp(p.m[n], 0.0f, 0.999f));
    }
}

inline double randomDouble() {
    // Returns a random real in [0,1).
    static std::uniform_real_distribution<double> distribution(0.0, 1.0);
    static std::mt19937 generator;
    return distribution(generator);
}

static Vec3 randomVector() {
    return Vec3(randomDouble(), randomDouble(), randomDouble());
}

static Vec3 randomVector(float min, float max) {
    return Vec3(min + (max - min) * randomDouble(),
                min + (max - min) * randomDouble(),
                min + (max - min) * randomDouble());
}

inline Vec3 randomUnitVector() {
    while (true) {
        auto p = randomVector(-1.0f, 1.0f);
        auto lensqr = p.x() * p.x() + p.y() * p.y() + p.z() * p.z();
        if (1e-160 < lensqr && lensqr <= 1) {
            return p.normalize();
        }
    }
}

inline Vec3 ranomdOnHemisphere(const Vec3 &normal) {
    Vec3 inUnitSphere = randomUnitVector();
    if (inUnitSphere * normal > 0.0f) // In the same hemisphere as the normal
        return inUnitSphere;
    else
        return -inUnitSphere;
}

Color computeSSS(const Intersection& hit,
                 const Vec3& lightPos,
                 Scene& scene)
{
    const float epsilon = 1e-2f;

    Vec3 outwardN = hit.frontFacing ? hit.normal : -hit.normal;
    Vec3 entryPoint = hit.position - outwardN * epsilon;

    Vec3 toLight = lightPos - hit.position;
    float distToLight = toLight.norm();
    Vec3 lightDir = toLight.normalize();

    float backlight = std::max(0.0f, -(outwardN * lightDir));
    if (backlight <= 0.0f)
        return Color(0.0f, 0.0f, 0.0f);

    Ray thicknessRay(entryPoint, -lightDir, epsilon, FLT_MAX);

    Intersection backHit;
    float transmission = 1.0f;
    if (scene.intersect(thicknessRay, backHit)) {
        float thickness = backHit.hitT;
        float sigma_t = hit.material.sssDensity;
        transmission = std::exp(-thickness * sigma_t); //  Exponential falloff
        //return Color(thickness, thickness, thickness); // Debug thickness
    }
    float attenuation = 1.0f / (distToLight * distToLight); // Inverse square law

    return Color(0.0f, 1.0f, 0.0f) * backlight; // Debug backlight
    //return hit.material.sssColor * backlight * transmission * 10.0f; // Scale SSS effect
}


Vec3 lerp (const Vec3 &a, const Vec3 &b, float t) {
    return (1.0f - t) * a + t * b;
}


Color traceRay(const Ray &r, Scene scene, int depth) {
    Color c, directColor, reflectedColor, refractedColor, indirectColor, sssColor;
    if (depth < 0) return c;

    Intersection hit, shadow;
    if (!scene.intersect(r, hit)) return Color(0.0f, 0.0f, 0.0f); // Background color

    const Vec3 lightPos(0.0f, 4.0f, 0.0f);
    Vec3 lightDir = lightPos - hit.position;
    Vec3 normal = hit.normal;
    lightDir.normalize();
    float epsilon = 0.01f;

    //Vec3 offsetPos = hit.position + normal * epsilon;

    Ray reflectedRay = hit.getReflectedRay();
    reflectedRay.minT = epsilon;
    Ray refractedRay = hit.getRefractedRay();
    refractedRay.minT = epsilon;
    Ray shadowRay = hit.getShadowRay(lightPos);
    shadowRay.minT = epsilon;
    Ray diffusedRay = Ray(hit.position, ranomdOnHemisphere(normal), epsilon);
    Color materialColor = hit.material.color;
    float diffuseLight = lightDir * normal;

    if (scene.intersect(shadowRay, hit, true)) diffuseLight = 0.0f; // In shadow

    if (hit.material.reflectivity > 0.0f) {
        bool isSpecularBounce = hit.material.specularProbability > uniform();
        Vec3 diffuseDir = ranomdOnHemisphere(normal);
        Vec3 specularDir = reflectedRay.direction();
        Vec3 reflectDir = lerp(diffuseDir, specularDir, hit.material.smoothness * (isSpecularBounce ? 1.0f : 0.0f));
        reflectDir.normalize();

        Ray reflectedRayNew = Ray(hit.position, reflectDir, epsilon);

        Color reflectedLight = traceRay(reflectedRayNew, scene, depth - 1);
        Color tint = isSpecularBounce ? Color(1.0f, 1.0f, 1.0f) : materialColor;
        reflectedColor = Color(reflectedLight.x() * tint.x(), reflectedLight.y() * tint.y(), reflectedLight.z() * tint.z());
    }

    if (hit.material.transparency > 0.0f) {
        refractedColor = traceRay(refractedRay, scene, depth - 1);
    }

    //if (hit.material.sssDensity > 0.0f) {
    //    sssColor = computeSSS(hit, lightPos, scene);
        //std::cout << "SSS Color: " << sssColor.x() << ", " << sssColor.y() << ", " << sssColor.z() << std::endl;
    //}

    if ((hit.material.reflectivity < 1.0f) && (hit.material.transparency < 1.0f)) {
        Color pure = traceRay(diffusedRay, scene, depth - 1);
        indirectColor = Vec3(pure.x() * materialColor.x(), pure.y() * materialColor.y(), pure.z() * materialColor.z());
    }

    directColor = materialColor * std::max(0.0f, diffuseLight);

    float diffuseFactor = (1.0f - hit.material.reflectivity - hit.material.transparency);

    c = diffuseFactor * (directColor + indirectColor * 0.5f)
        + hit.material.reflectivity * reflectedColor
        + hit.material.transparency * refractedColor;
        //+ hit.material.sssDensity * sssColor;

    return c;
}

void setupRayTracingQuad() {
    float vertices[] = {
        -1.0f, -1.0f, 0.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 0.0f, 1.0f, 0.0f,
         1.0f,  1.0f, 0.0f, 1.0f, 1.0f,
         1.0f,  1.0f, 0.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 0.0f, 1.0f,
        -1.0f, -1.0f, 0.0f, 0.0f, 0.0f
    };

    glGenVertexArrays(1, &quadVAO);
    glGenBuffers(1, &quadVBO);
    glBindVertexArray(quadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);
}

void initAccumulationBuffers() {
    glGenFramebuffers(1, &accumulationFBO);

    glGenTextures(2, accumulatedTextures);

    for (int i = 0; i < 2; i++) {
        glBindTexture(GL_TEXTURE_2D, accumulatedTextures[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, width, height, 0, GL_RGBA, GL_FLOAT, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
}

void resetAccumulation() {
    needsReset = true;
    accumulationSamples = 0;
}

void cleanupAccumulationBuffers() {
    glDeleteTextures(2, accumulatedTextures);
    glDeleteFramebuffers(1, &accumulationFBO);
}

void setupShaders() {
    ShaderProgramManager::ProgramData programData;

    std::cerr << "setting programdata" << std::endl;
    programData[ShaderType::vertex] = "vertex_shader.vert";
    programData[ShaderType::fragment] = "fragment_shader.frag";


    std::cerr << "creating program" << std::endl;
    shaderManager.CreateAndRegisterProgram("raytracer", programData, shaderProgram);
    if (shaderProgram == 0) {
        std::cerr << "Failed to create shader program\n";
    }
    std::cerr << "finished creating program" << std::endl;

    // Check for OpenGL errors
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        std::cerr << "OpenGL error after shader setup: " << err << std::endl;
    }
}

std::string loadTextFile(const std::string& path)
{

    std::ifstream file(path);
    if (!file)
    {
        throw std::runtime_error("Failed to open file: " + path);
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

GLuint createProgram(GLuint vertexShader, GLuint fragmentShader)
{
    GLuint program = glCreateProgram();

    glAttachShader(program, vertexShader);
    glAttachShader(program, fragmentShader);
    glLinkProgram(program);

    GLint success = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &success);

    if (!success)
    {
        GLint logLength = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLength);

        std::vector<char> log(logLength);
        glGetProgramInfoLog(program, logLength, nullptr, log.data());

        std::cerr << "Program linking failed:\n"
                  << log.data() << std::endl;

        glDeleteProgram(program);
        return 0;
    }

    glDetachShader(program, vertexShader);
    glDetachShader(program, fragmentShader);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    return program;
}

GLuint compileShader(GLenum type, const char* source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint success = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);

    if (!success)
    {
        GLint logLength = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);

        std::vector<char> log(logLength);
        glGetShaderInfoLog(shader, logLength, nullptr, log.data());

        std::cerr << "Shader compilation failed:\n"
                  << log.data() << std::endl;

        glDeleteShader(shader);
        return 0;
    }

    return shader;
}

GLuint buildShaderProgram(
    const char* vertexSrc,
    const char* fragmentSrc)
{
    GLuint vert = compileShader(GL_VERTEX_SHADER, vertexSrc);
    if (!vert) return 0;

    GLuint frag = compileShader(GL_FRAGMENT_SHADER, fragmentSrc);
    if (!frag)
    {
        glDeleteShader(vert);
        return 0;
    }

    GLuint program = createProgram(vert, frag);
    return program;
}

void renderFrame(GLuint program) {
    if (program == 0) return; // Skip if shader failed

    // Render directly to screen
    //glViewport(0, 0, width, height);
    //glClear(GL_COLOR_BUFFER_BIT);

    glUseProgram(program);

    // Set uniforms
    auto setUniform3fv = [&](const char* name, const float* value) {
        glUniform3fv(glGetUniformLocation(program, name), 1, value);
    };
    auto setUniform1f = [&](const char* name, float value) {
        glUniform1f(glGetUniformLocation(program, name), value);
    };
    auto setUniform2f = [&](const char* name, float x, float y) {
        glUniform2f(glGetUniformLocation(program, name), x, y);
    };
    auto setUniform1i = [&](const char* name, int value) {
        glUniform1i(glGetUniformLocation(program, name), value);
    };

    setUniform3fv("cameraPos", &cameraPos.m[0]);
    setUniform3fv("cameraLookAt", &cameraLookAt.m[0]);
    setUniform3fv("cameraUp", &cameraUp.m[0]);
    setUniform1f("cameraFov", fov);
    setUniform2f("resolution", width, height);
    setUniform1i("frameCount", frameCount++);
    setUniform3fv("lightPos", &lightPos.m[0]);
    setUniform1i("maxDepth", maxDepth);

    if (needsReset) {
        glBindFramebuffer(GL_FRAMEBUFFER, accumulationFBO);

        for (int i = 0; i < 2; i++) {
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, accumulatedTextures[i], 0);
            glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        needsReset = false;
        accumulationSamples = 0;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, accumulationFBO);
    int readTexture = currentAccumTexture;
    int writeTexture = 1 - currentAccumTexture;

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, accumulatedTextures[writeTexture], 0);
    glViewport(0, 0, width, height);

    setUniform1i("accumulationMode", 1);  // Compute ray trace
    setUniform1i("accumulationSamples", accumulationSamples);
    setUniform1i("prevFrameTex", 0); // Bind black texture

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, accumulatedTextures[readTexture]);  // Black texture

    // Render the fullscreen quad
    glBindVertexArray(quadVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    accumulationSamples++;
    currentAccumTexture = writeTexture;

    // Now render accumulated texture to screen
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);

    setUniform1i("accumulationMode", 0);  // Display accumulated texture
    setUniform1i("accumulationSamples", accumulationSamples);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, accumulatedTextures[currentAccumTexture]);

    glDrawArrays(GL_TRIANGLES, 0, 6);
}

int main(int argc, char* argv[]) {
    std::cout << "Starting program" << std::endl;
    const int imageWidth = 1024;
    const int imageHeight = imageWidth;
    const int numChannels = 3;
    uint8_t *pixels = new uint8_t[imageWidth * imageHeight * numChannels];

    // Initialize GLFW
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW\n";
        return -1;
    }
    std::cout << "GLFW initialized" << std::endl;

    // Set OpenGL version
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_COMPAT_PROFILE);

    GLFWwindow* window = glfwCreateWindow(imageWidth, imageHeight, "swTracer", NULL, NULL);
    if (!window) {
        std::cerr << "Failed to create GLFW window\n";
        glfwTerminate();
        return -1;
    }
    std::cout << "Window created" << std::endl;

    glfwMakeContextCurrent(window);
    glfwSwapInterval(0); // Limit to 60 FPS or monitor refresh rate
    std::cout << "Context made current" << std::endl;

    // Initialize GLAD
    std::cout << "About to initialize GLAD..." << std::endl;
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "Failed to initialize GLAD\n";
        return -1;
    }
    std::cout << "GLAD loaded" << std::endl;

    // Initialize ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    std::cout << "ImGui initialized" << std::endl;

    // Get OpenGL version info
    std::cout << "OpenGL Vendor: " << glGetString(GL_VENDOR) << std::endl;
    std::cout << "OpenGL Renderer: " << glGetString(GL_RENDERER) << std::endl;
    std::cout << "OpenGL Version: " << glGetString(GL_VERSION) << std::endl;
    std::cout << "GLSL Version: " << glGetString(GL_SHADING_LANGUAGE_VERSION) << std::endl;

    // Verify specific function pointers are loaded
    if (glGetError == nullptr) {
        std::cerr << "ERROR: glGetError not loaded by GLAD!\n";
        return -1;
    }
    if (glCreateShader == nullptr) {
        std::cerr << "ERROR: glCreateShader not loaded by GLAD!\n";
        return -1;
    }
    std::cout << "Critical GL functions loaded successfully" << std::endl;

    // ADD THIS: Test glGetError itself
    std::cout << "About to call glGetError for the first time..." << std::endl;
    std::cout.flush(); // Force output before potential crash
    

    // Check for OpenGL errors
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        std::cerr << "OpenGL error after GLAD init: " << err << std::endl;
    }

    // Initialize OpenGL variables
    width = imageWidth;
    height = imageHeight;
    fov = 52.0f;
    cameraPos = sw::Vec3(0.0f, 0.0f, 10.0f);
    cameraLookAt = sw::Vec3(0.0f, 0.0f, -5.0f);
    cameraUp = sw::Vec3(0.0f, 1.0f, 0.0f);
    lightPos = sw::Vec3(0.0f, 9.8f, 0.0f);

    // Setup shaders and quad
    std::cerr << "Setting up shaders" << err << std::endl;


    std::filesystem::path vertPath = "D:/Programmering/graphics/Project-RayTracing/shaders/vertex_shader.vert";
    std::filesystem::path fragPath = "D:/Programmering/graphics/Project-RayTracing/shaders/fragment_shader.frag";


    std::string vertexSrcStr = loadTextFile(vertPath.string());
    std::string fragmentSrcStr = loadTextFile(fragPath.string());

    const char* vertexShaderSource   = vertexSrcStr.c_str();
    const char* fragmentShaderSource = fragmentSrcStr.c_str();
    
    //std::cout << "Vertex shader:\n" << vertexShaderSource << "\n";
    //std::cout << "Fragment shader:\n" << fragmentShaderSource << "\n";

    GLuint program = buildShaderProgram(vertexShaderSource, fragmentShaderSource);

    if (!program) {
        std::cerr << "Failed to create shader program\n";
    }
    std::cerr << "Setting up ray tracing quad" << err << std::endl;
    setupRayTracingQuad();
    std::cerr << "Setup shaders complete" << err << std::endl;
    initAccumulationBuffers();
    std::cerr << "Initialization of accumulation complete" << err << std::endl;

    // Check for OpenGL errors
    err = glGetError();
    if (err != GL_NO_ERROR) {
        std::cerr << "OpenGL error after quad setup: " << err << std::endl;
    }
    std::cout << "Setup complete, entering loop" << std::endl;

    // Setup camera
    Vec3 eye(0.0f, 10.0f, 30.0f);
    Vec3 lookAt(0.0f, 10.0f, -5.0f);
    Vec3 up(0.0f, 1.0f, 0.0f);

    // Main render loop glsl implementation
    bool rPressed = false;
    auto lastTime = std::chrono::high_resolution_clock::now();
    int frameCountFPS = 0;
    float timeAccumulator = 0.0f;
    float fps = 0.0f;
    while (!glfwWindowShouldClose(window)) {
        // Calculate FPS
        auto currentTime = std::chrono::high_resolution_clock::now();
        float deltaTime = std::chrono::duration<float>(currentTime - lastTime).count();
        lastTime = currentTime;
        timeAccumulator += deltaTime;
        frameCountFPS++;
        if (timeAccumulator >= 1.0f) {
            fps = frameCountFPS / timeAccumulator;
            frameCountFPS = 0;
            timeAccumulator = 0.0f;
        }

        // Initialize yaw and pitch from current camera direction
        if (!yawPitchInitialized) {
            sw::Vec3 forward = (cameraLookAt - cameraPos).normalize();
            yaw = atan2(forward.z(), forward.x());
            pitch = asin(forward.y());
            yawPitchInitialized = true;
        }

        // Handle mouse rotation
        static bool mousePressed = false;
        static double lastMouseX = 0.0, lastMouseY = 0.0;
        if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_1) == GLFW_PRESS) {
            if (!mousePressed) {
                glfwGetCursorPos(window, &lastMouseX, &lastMouseY);
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                mousePressed = true;
            } else {
                double mouseX, mouseY;
                glfwGetCursorPos(window, &mouseX, &mouseY);
                double deltaX = mouseX - lastMouseX;
                double deltaY = mouseY - lastMouseY;
                lastMouseX = mouseX;
                lastMouseY = mouseY;
                // Apply rotation
                float sensitivity = 0.005f;
                yaw += deltaX * sensitivity;
                pitch -= deltaY * sensitivity;
                // Clamp pitch to avoid gimbal lock
                if (pitch > M_PI / 2.0f - 0.01f) pitch = M_PI / 2.0f - 0.01f;
                if (pitch < -M_PI / 2.0f + 0.01f) pitch = -M_PI / 2.0f + 0.01f;
                // Compute new forward direction
                sw::Vec3 forward;
                forward.m[0] = cos(pitch) * cos(yaw);
                forward.m[1] = sin(pitch);
                forward.m[2] = cos(pitch) * sin(yaw);
                forward.normalize();
                // Maintain distance to look-at point
                float distance = (cameraLookAt - cameraPos).norm();
                cameraLookAt = cameraPos + forward * distance;
                resetAccumulation();
            }
        } else {
            if (mousePressed) {
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }
            mousePressed = false;
        }

        // Handle R key for shader reload
        int rState = glfwGetKey(window, GLFW_KEY_T);
        if (rState == GLFW_PRESS && !rPressed) {
            std::cout << "Reloading shaders..." << std::endl;
            if (program) glDeleteProgram(program);
            std::string vertexSrcStr = loadTextFile(vertPath.string());
            std::string fragmentSrcStr = loadTextFile(fragPath.string());
            const char* vertexShaderSource = vertexSrcStr.c_str();
            const char* fragmentShaderSource = fragmentSrcStr.c_str();
            program = buildShaderProgram(vertexShaderSource, fragmentShaderSource);
            resetAccumulation();
            if (!program) {
                std::cerr << "Failed to reload shader program\n";
            } else {
                std::cout << "Shaders reloaded successfully\n";
            }
            rPressed = true;
        } else if (rState == GLFW_RELEASE) {
            rPressed = false;
        }

        // Handle camera movement
        sw::Vec3 forward = (cameraLookAt - cameraPos).normalize();
        sw::Vec3 right = cross(forward, cameraUp).normalize();
        float speed = CAMERA_SPEED * deltaTime;
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
            cameraPos = cameraPos + forward * speed;
            cameraLookAt = cameraLookAt + forward * speed;
            resetAccumulation();
        }
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
            cameraPos = cameraPos - forward * speed;
            cameraLookAt = cameraLookAt - forward * speed;
            resetAccumulation();
        }
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
            cameraPos = cameraPos - right * speed;
            cameraLookAt = cameraLookAt - right * speed;
            resetAccumulation();
        }
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
            cameraPos = cameraPos + right * speed;
            cameraLookAt = cameraLookAt + right * speed;
            resetAccumulation();
        }
        if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS) {
            cameraPos = cameraPos + cameraUp * speed;
            cameraLookAt = cameraLookAt + cameraUp * speed;
            resetAccumulation();
        }
        if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS) {
            cameraPos = cameraPos - cameraUp * speed;
            cameraLookAt = cameraLookAt - cameraUp * speed;
            resetAccumulation();
        }
        if (glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS) {
            cameraLookAt = cameraLookAt + cameraUp * speed;
            resetAccumulation();
        }
        if (glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS) {
            cameraLookAt = cameraLookAt - cameraUp * speed;
            resetAccumulation();
        }

        // Start ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // ImGui UI
        ImGui::SetNextWindowSize(ImVec2(250, 200));
        ImGui::Begin("Parameters");
        ImGui::Text("FPS: %.1f", fps);
        ImGui::SliderFloat("Light X", &lightPos.m[0], -10.0f, 10.0f);
        ImGui::SliderFloat("Light Y", &lightPos.m[1], 0.0f, 10.0f);
        ImGui::SliderFloat("Light Z", &lightPos.m[2], -10.0f, 10.0f);
        ImGui::SliderFloat("FOV", &fov, 10.0f, 120.0f);
        ImGui::SliderInt("Max Depth", &maxDepth, 1, 20);
        ImGui::End();

        ImGui::Render();

        renderFrame(program);

        // Render ImGui
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    cleanupAccumulationBuffers();
    glDeleteVertexArrays(1, &quadVAO);
    glDeleteBuffers(1, &quadVBO);
    if (program) glDeleteProgram(program);
    glfwTerminate();
    return 0;
}
