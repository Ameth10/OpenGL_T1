#include "ApplicationCommun.h"

// =====================================================================
//  Application : partie OpenGL (VAO/VBO, construction de l'image, dessin).
// =====================================================================

//  Calcul des tracés         -> ApplicationTraces.cpp
//  Entrées souris / clavier  -> ApplicationEntrees.cpp
//  Gestion des courbes       -> ApplicationCourbes.cpp
//  Panneau ImGui             -> ApplicationUI.cpp
//  Les algorithmes sont dans Bezier.cpp, Geometrie.cpp et BSpline.cpp.

// ---------------------------------------------------------------------
//  Initialisation
// ---------------------------------------------------------------------

bool Application::initialize()
{
    GLenum error = glewInit();   //#//
    if (error != GLEW_OK)
        return false;

    // si un shader manque ou ne compile pas, on arrete proprement au lieu de continuer sans programme
    if (!m_basicShader.LoadVertexShader("basic.vs.glsl")   //#//
        || !m_basicShader.LoadFragmentShader("basic.fs.glsl")
        || !m_basicShader.Create())
        return false;

    // VAO + VBO : un seul buffer qui contient tous les sommets de l'image (reconstruit à chaque update)
    glGenVertexArrays(1, &m_VAO);   //#//
    glBindVertexArray(m_VAO);

    glGenBuffers(1, &m_VBO);   //#//
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);

    // on demande au shader où sont ses attributs
    uint32_t program = m_basicShader.GetProgram();
    GLint locPosition = glGetAttribLocation(program, "a_Position");
    GLint locColor = glGetAttribLocation(program, "a_Color");

    glEnableVertexAttribArray(locPosition);
    glVertexAttribPointer(locPosition, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),   //#//
        (const void*)offsetof(Vertex, position));
    glEnableVertexAttribArray(locColor);
    glVertexAttribPointer(locColor, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),   //#//
        (const void*)offsetof(Vertex, color));

    glBindVertexArray(0);

    m_active = m_curves.end();   // aucune courbe au départ
    return true;
}

void Application::deinitialize()
{
    glDeleteBuffers(1, &m_VBO);   //#//
    glDeleteVertexArrays(1, &m_VAO);

    m_basicShader.Destroy();
}

// ---------------------------------------------------------------------
//  Construction de l'image : on remplit un tableau de sommets + la liste des tracés
// ---------------------------------------------------------------------

void Application::update()
{
    if (m_width <= 0 || m_height <= 0)
        return;   // fenêtre réduite

    m_vertices.clear();
    m_drawCmds.clear();

    // calcule les courbes, polygones, points... et les range avec ajouter()  (ApplicationTraces.cpp)
    construireTraces();   //#//

    // on envoie tous les sommets à la carte graphique, en une seule fois
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, m_vertices.size() * sizeof(Vertex),   //#//
        m_vertices.data(), GL_DYNAMIC_DRAW);
}

// pixels (origine en haut à gauche) -> coordonnées OpenGL entre -1 et 1 (y inversé)
vec3 Application::toNDC(const Point& p) const   //#//
{
    return vec3{ 2.f * p.x / m_width - 1.f, 1.f - 2.f * p.y / m_height, 0.f };
}

// ajoute une suite de points à tracer avec une primitive (lignes reliées, segments, points...)
void Application::ajouter(const std::vector<Point>& pts, vec3 couleur, uint32_t primitive, float taille)   //#//
{
    if (pts.empty())
        return;
    m_drawCmds.push_back(DrawCmd{ primitive, (int)m_vertices.size(), (int)pts.size(), taille });
    for (const Point& p : pts)
        m_vertices.push_back(Vertex{ toNDC(p), couleur });
}

void Application::render()
{
    glViewport(0, 0, m_width, m_height);
    glClearColor(0.9f, 0.9f, 0.97f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);   //#//
    if (m_width <= 0 || m_height <= 0)
        return;

    glUseProgram(m_basicShader.GetProgram());   //#//
    glBindVertexArray(m_VAO);
    for (const DrawCmd& cmd : m_drawCmds)
    {
        if (cmd.mode == GL_POINTS)
            glPointSize(cmd.size);
        else
            glLineWidth(cmd.size);
        glDrawArrays(cmd.mode, cmd.first, cmd.count);   //#//
    }
    glBindVertexArray(0);
    glLineWidth(1.f);
    glUseProgram(0);
}
