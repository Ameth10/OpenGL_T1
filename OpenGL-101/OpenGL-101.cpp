// 1. definir les chemins vers les includes
// 2. definir les chemins vers les libraries
// 3. configurer en fonction de la plateforme (optionnel)

// glew doit toujours etre le premier include OpenGL
// comme on link en static, il faut le specifier
#define GLEW_STATIC 1
#include "GL/glew.h"
// ici w dans wglew est pour Windows
#include "GL/wglew.h"
#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "Application.h"
#include <fstream>
#include <iostream>

// ---------------------------------------------------------------------
//  Callbacks GLFW : on transmet à Application, sauf si la souris / le clavier
//  sont utilisés par le panneau ImGui
// ---------------------------------------------------------------------

static Application* getApp(GLFWwindow* window)
{
    return (Application*)glfwGetWindowUserPointer(window);
}

void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods)
{
    // un clic sur le panneau ne doit pas ajouter de point (le relâchement passe toujours)
    if (action == GLFW_PRESS && ImGui::GetIO().WantCaptureMouse)
        return;
    double x, y;
    glfwGetCursorPos(window, &x, &y);
    getApp(window)->onMouseButton(button, action, mods, x, y);
}

void scrollCallback(GLFWwindow* window, double xoffset, double yoffset)
{
    if (ImGui::GetIO().WantCaptureMouse)   // molette sur le panneau = défilement du panneau
        return;
    getApp(window)->onScroll(yoffset);
}

void cursorPosCallback(GLFWwindow* window, double x, double y)
{
    getApp(window)->onCursorPos(x, y);
}

void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    if (ImGui::GetIO().WantTextInput)   // on est en train de taper dans un champ du panneau
        return;
    getApp(window)->onKey(key, action, mods);
}

void charCallback(GLFWwindow* window, unsigned int codepoint)
{
    if (ImGui::GetIO().WantTextInput)
        return;
    getApp(window)->onChar(codepoint);
}

int main(void)
{
    Application app;

    /* Initialize the library */
    if (!glfwInit())   //#//
        return -1;

    /* Create a windowed mode window and its OpenGL context */
    GLFWwindow* window = glfwCreateWindow(1280, 720, "Courbes de Bézier", NULL, NULL);   //#//
    if (!window)
    {
        glfwTerminate();
        return -1;
    }

    /* Make the window's context current */
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);   // synchronisation verticale

    // nos callbacks sont installés AVANT ImGui : ImGui les rappelle ensuite (chaînage)
    glfwSetWindowUserPointer(window, &app);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);   //#//
    glfwSetCursorPosCallback(window, cursorPosCallback);
    glfwSetKeyCallback(window, keyCallback);
    glfwSetCharCallback(window, charCallback);
    glfwSetScrollCallback(window, scrollCallback);

    if (!app.initialize())   //#//
    {
        std::cout << "Echec de l'initialisation (voir le message ci-dessus)." << std::endl;
        std::cout << "Appuyez sur Entree pour quitter..." << std::endl;
        std::cin.get();   // garde la console ouverte quand on lance le .exe par double-clic
        glfwTerminate();
        return -1;
    }

    // ----- Dear ImGui -----
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;   // pas de fichier imgui.ini
    // un simple clic dans un champ numérique permet de taper la valeur au clavier
    // (sans ça il faut double-cliquer ; glisser horizontalement change toujours la valeur)
    io.ConfigDragClickToInputText = true;
    const char* police = "C:\\Windows\\Fonts\\segoeui.ttf";   // police avec les accents
    if (std::ifstream(police).good())
        io.Fonts->AddFontFromFileTTF(police, 16.f);
    ImGui::StyleColorsLight();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    std::string titre;

    /* Loop until the user closes the window */
    while (!glfwWindowShouldClose(window))   //#//
    {
        /* Poll for and process events */
        glfwPollEvents();

        int width, height;
        glfwGetFramebufferSize(window, &width, &height);
        app.setSize(width, height);

        // panneau
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        app.drawUI();

        // scène
        app.update();   //#//
        app.render();   //#//

        // le panneau est dessiné par-dessus la scène
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        // le titre rappelle le mode, la courbe active et le pas
        std::string nouveauTitre = app.windowTitle();
        if (nouveauTitre != titre)
        {
            titre = nouveauTitre;
            glfwSetWindowTitle(window, titre.c_str());
        }

        /* Swap front and back buffers */
        glfwSwapBuffers(window);   //#//
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    app.deinitialize();

    glfwTerminate();
    return 0;
}
