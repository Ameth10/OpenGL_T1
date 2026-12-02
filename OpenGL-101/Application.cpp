#define GLEW_STATIC 1
#include "GL/glew.h"
// ici w dans wglew est pour Windows
#include "GL/wglew.h"
#include <GLFW/glfw3.h>
#include "imgui.h"

#include <chrono>
#include <cstddef>   // offsetof
#include <cstdio>
#include <iterator>
#include <random>
#include "Application.h"

// =====================================================================
//  Application : état du programme, dessin OpenGL, entrées et panneau.
//  Les algorithmes mathématiques sont dans Bezier.cpp.
// =====================================================================

namespace
{
    // couleurs
    const vec3 GRIS_CLAIR   { 0.80f, 0.80f, 0.80f };  // polygone avant transformation
    const vec3 GRIS_INACTIF { 0.62f, 0.62f, 0.62f };  // courbes non actives
    const vec3 GRIS_POLYGONE{ 0.35f, 0.35f, 0.35f };  // polygone de contrôle actif
    const vec3 ROUGE_POINTS { 0.85f, 0.20f, 0.20f };  // points de contrôle actifs
    const vec3 VERT_SELECT  { 0.10f, 0.65f, 0.20f };  // point sélectionné
    const vec3 ORANGE_CAST  { 0.95f, 0.45f, 0.05f };  // courbe De Casteljau
    const vec3 BLEU_PASCAL  { 0.15f, 0.35f, 0.95f };  // courbe Pascal / Bernstein
    const vec3 VIOLET_IMPOSE{ 0.55f, 0.25f, 0.85f };  // points imposés par un raccord (Q10)

    double millisecondes(std::chrono::steady_clock::time_point debut)
    {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - debut).count();
    }

    const char* nomMode(Mode m)
    {
        switch (m)
        {
        case Mode::Ajout: return "Ajout";
        case Mode::Edition: return "Édition";
        default: return "Transformation";
        }
    }


    const char* nomMethode(Methode m)
    {
        switch (m)
        {
        case Methode::Casteljau: return "De Casteljau";
        case Methode::Pascal: return "Pascal";
        default: return "Les deux";
        }
    }
}

// ---------------------------------------------------------------------
//  Initialisation
// ---------------------------------------------------------------------

bool Application::initialize()
{
    GLenum error = glewInit();
    if (error != GLEW_OK)
        return false;

    // si un shader manque ou ne compile pas, on arrete proprement au lieu de continuer sans programme
    if (!m_basicShader.LoadVertexShader("basic.vs.glsl")
        || !m_basicShader.LoadFragmentShader("basic.fs.glsl")
        || !m_basicShader.Create())
        return false;

    // VAO + VBO : un seul buffer qui contient tous les sommets de l'image (reconstruit à chaque update)
    glGenVertexArrays(1, &m_VAO);
    glBindVertexArray(m_VAO);

    glGenBuffers(1, &m_VBO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);

    // on demande au shader où sont ses attributs
    uint32_t program = m_basicShader.GetProgram();
    GLint locPosition = glGetAttribLocation(program, "a_Position");
    GLint locColor = glGetAttribLocation(program, "a_Color");

    glEnableVertexAttribArray(locPosition);
    glVertexAttribPointer(locPosition, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
        (const void*)offsetof(Vertex, position));
    glEnableVertexAttribArray(locColor);
    glVertexAttribPointer(locColor, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
        (const void*)offsetof(Vertex, color));

    glBindVertexArray(0);

    m_active = m_curves.end();   // aucune courbe au départ
    return true;
}

void Application::deinitialize()
{
    glDeleteBuffers(1, &m_VBO);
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

    appliquerRaccords();   // Q10 : les points imposés suivent la courbe précédente

    std::vector<Vertex> vertices;
    m_drawCmds.clear();

    // pixels (origine en haut à gauche) -> coordonnées OpenGL entre -1 et 1 (y inversé)
    auto toNDC = [&](const Point& p) {
        return vec3{ 2.f * p.x / m_width - 1.f, 1.f - 2.f * p.y / m_height, 0.f };
    };
    // ajoute une suite de points à tracer avec une primitive (lignes reliées ou points)
    auto ajouter = [&](const std::vector<Point>& pts, vec3 couleur, uint32_t primitive, float taille) {
        if (pts.empty())
            return;
        m_drawCmds.push_back(DrawCmd{ primitive, (int)vertices.size(), (int)pts.size(), taille });
        for (const Point& p : pts)
            vertices.push_back(Vertex{ toNDC(p), couleur });
    };

    double tempsCasteljau = 0.0, tempsPascal = 0.0;

    for (auto it = m_curves.begin(); it != m_curves.end(); ++it)
    {
        const bool active = (it == m_active);
        std::vector<Point> P = it->points;

        // Q7 : aperçu en direct de la matrice sur la courbe active
        if (active && m_mode == Mode::Transformation)
        {
            // position avant transformation, en gris clair : polygone et courbe
            if (m_afficherPolygone)
                ajouter(P, GRIS_CLAIR, GL_LINE_STRIP, 1.f);
            if (P.size() >= 2)
                ajouter(courbeCasteljau(P, m_nbPas), GRIS_CLAIR, GL_LINE_STRIP, 2.f);
            for (Point& p : P)
                p = m_matrix * p;
        }

        // Q1 : polygone de contrôle
        if (m_afficherPolygone)
            ajouter(P, active ? GRIS_POLYGONE : GRIS_CLAIR, GL_LINE_STRIP, 1.f);

        // Q2 : la courbe, reliée 2 à 2 par des segments
        if (P.size() >= 2)
        {
            const bool lesDeux = (m_methode == Methode::LesDeux);
            if (m_methode != Methode::Pascal)
            {
                auto debut = std::chrono::steady_clock::now();
                std::vector<Point> courbe = courbeCasteljau(P, m_nbPas);
                tempsCasteljau += millisecondes(debut);
                // en mode "les deux", trait épais orange dessous et trait fin bleu dessus
                ajouter(courbe, active ? ORANGE_CAST : GRIS_INACTIF, GL_LINE_STRIP, lesDeux ? 4.f : 2.f);
            }
            if (m_methode != Methode::Casteljau)
            {
                auto debut = std::chrono::steady_clock::now();
                std::vector<Point> courbe = courbePascal(P, m_nbPas);
                tempsPascal += millisecondes(debut);
                ajouter(courbe, active ? BLEU_PASCAL : GRIS_INACTIF, GL_LINE_STRIP, lesDeux ? 1.5f : 2.f);
            }
        }

        // points de contrôle (Q10 : ceux imposés par un raccord sont dessinés en violet)
        const int imposes = (std::min)(nbPointsImposes(it), (int)P.size());
        std::vector<Point> libres(P.begin() + imposes, P.end());
        std::vector<Point> fixes(P.begin(), P.begin() + imposes);
        if (m_afficherPoints)
        {
            ajouter(libres, active ? ROUGE_POINTS : GRIS_INACTIF, GL_POINTS, active ? 8.f : 6.f);
            ajouter(fixes, active ? VIOLET_IMPOSE : GRIS_INACTIF, GL_POINTS, active ? 8.f : 6.f);
        }

        // Q6 : point sélectionné
        if (active && m_selectedPoint >= 0 && m_selectedPoint < (int)P.size())
            ajouter({ P[m_selectedPoint] }, VERT_SELECT, GL_POINTS, 12.f);
    }

    m_tempsCasteljau = tempsCasteljau;
    m_tempsPascal = tempsPascal;

    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex),
        vertices.data(), GL_DYNAMIC_DRAW);
}

void Application::render()
{
    glViewport(0, 0, m_width, m_height);
    glClearColor(0.97f, 0.97f, 0.95f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (m_width <= 0 || m_height <= 0)
        return;

    glUseProgram(m_basicShader.GetProgram());
    glBindVertexArray(m_VAO);
    for (const DrawCmd& cmd : m_drawCmds)
    {
        if (cmd.mode == GL_POINTS)
            glPointSize(cmd.size);
        else
            glLineWidth(cmd.size);
        glDrawArrays(cmd.mode, cmd.first, cmd.count);
    }
    glBindVertexArray(0);
    glLineWidth(1.f);
    glUseProgram(0);
}

// ---------------------------------------------------------------------
//  Gestion des courbes (Q4, Q5)
// ---------------------------------------------------------------------

Curve* Application::activeCurve()
{
    return (m_active == m_curves.end()) ? nullptr : &*m_active;
}

int Application::activeIndex() const
{
    if (m_active == m_curves.end())
        return -1;
    std::list<Curve>::const_iterator a = m_active;
    return (int)std::distance(m_curves.begin(), a);
}

void Application::setActive(std::list<Curve>::iterator it)
{
    m_active = it;
    m_selectedPoint = -1;
    m_dragging = m_rotating = false;
    resetMatrix();
}

void Application::setMode(Mode m)
{
    m_mode = m;
    m_dragging = m_rotating = false;
}

void Application::newCurve()
{
    Curve c;
    c.id = m_nextId++;
    m_curves.push_back(c);
    setActive(std::prev(m_curves.end()));
    setMode(Mode::Ajout);
}

void Application::deleteActiveCurve()
{
    if (m_active == m_curves.end())
        return;
    // les courbes raccordées à celle-ci deviennent libres (elles gardent leurs points)
    for (Curve& c : m_curves)
        if (c.parent == m_active->id)
        {
            c.parent = -1;
            c.raccord = -1;
        }
    auto suivante = m_curves.erase(m_active);   // erase renvoie l'élément qui suivait
    if (suivante == m_curves.end() && !m_curves.empty())
        suivante = std::prev(m_curves.end());
    setActive(suivante);
}

void Application::nextCurve()
{
    if (m_curves.empty())
        return;
    auto it = m_active;
    if (it == m_curves.end() || ++it == m_curves.end())
        it = m_curves.begin();
    setActive(it);
}

void Application::previousCurve()
{
    if (m_curves.empty())
        return;
    auto it = m_active;
    if (it == m_curves.end() || it == m_curves.begin())
        it = m_curves.end();
    setActive(std::prev(it));
}

// Q2 : courbe de test avec beaucoup de points (> 50) pour comparer les temps
void Application::generateRandomCurve(int nbPoints)
{
    std::mt19937 gen(std::random_device{}());
    const float xmax = (float)(std::max)(200, m_width - 400);   // on évite le panneau à droite
    const float ymax = (float)(std::max)(200, m_height - 40);
    std::uniform_real_distribution<float> dx(40.f, xmax), dy(40.f, ymax);

    newCurve();
    for (int i = 0; i < nbPoints; ++i)
        m_active->points.push_back(Point{ dx(gen), dy(gen) });
    benchmark();
}

// Q2 : compare les deux méthodes sur la courbe active (moyenne sur plusieurs tracés complets)
void Application::benchmark()
{
    Curve* c = activeCurve();
    if (!c || c->points.size() < 2)
        return;

    const int repetitions = 20;
    auto debut = std::chrono::steady_clock::now();
    for (int r = 0; r < repetitions; ++r)
        courbeCasteljau(c->points, m_nbPas);
    m_benchCasteljau = millisecondes(debut) / repetitions;

    debut = std::chrono::steady_clock::now();
    for (int r = 0; r < repetitions; ++r)
        courbePascal(c->points, m_nbPas);
    m_benchPascal = millisecondes(debut) / repetitions;

    m_benchNbPoints = (int)c->points.size();
}

// ---------------------------------------------------------------------
//  Points (Q6)
// ---------------------------------------------------------------------

// indice du point de la courbe "it" le plus proche de (x, y), à moins de radius pixels, sinon -1.
// Les points imposés par un raccord (Q10) ne sont pas sélectionnables : ils sont calculés.
int Application::pickInCurve(std::list<Curve>::iterator it, float x, float y, float radius)
{
    if (it == m_curves.end())
        return -1;
    int closest = -1;
    float minDist = radius;
    for (int i = nbPointsImposes(it); i < (int)it->points.size(); i++)
    {
        float dx = it->points[i].x - x;
        float dy = it->points[i].y - y;
        float dist = std::sqrt(dx * dx + dy * dy);
        if (dist < minDist)
        {
            minDist = dist;
            closest = i;
        }
    }
    return closest;
}

int Application::pickPoint(float x, float y, float radius)
{
    return pickInCurve(m_active, x, y, radius);
}

// cherche d'abord dans la courbe active, puis dans les autres (qui devient alors active)
void Application::pickAnyCurve(float x, float y)
{
    m_selectedPoint = pickPoint(x, y);
    if (m_selectedPoint == -1)
    {
        for (auto it = m_curves.begin(); it != m_curves.end(); ++it)
        {
            const int i = pickInCurve(it, x, y, 10.f);
            if (i != -1)
            {
                setActive(it);
                m_selectedPoint = i;
                break;
            }
        }
    }
    m_dragging = (m_selectedPoint != -1);
}

// ---------------------------------------------------------------------
//  Q10 : raccords
// ---------------------------------------------------------------------

Curve* Application::findCurve(int id)
{
    for (Curve& c : m_curves)
        if (c.id == id)
            return &c;
    return nullptr;
}

int Application::indexOf(int id) const
{
    int i = 0;
    for (const Curve& c : m_curves)
    {
        if (c.id == id)
            return i;
        ++i;
    }
    return -1;
}

// nombre de points de la courbe imposés par son raccord avec sa courbe parent
int Application::nbPointsImposes(std::list<Curve>::iterator it) const
{
    if (it == m_curves.end() || it->parent < 0 || it->raccord < 0 || indexOf(it->parent) < 0)
        return 0;
    return it->raccord + 1;
}

// true si raccorder "enfant" à "parent" formerait une boucle (parent descend déjà de enfant)
bool Application::creeraitUneBoucle(int enfant, int parent)
{
    for (int id = parent; id >= 0; )
    {
        if (id == enfant)
            return true;
        Curve* c = findCurve(id);
        id = c ? c->parent : -1;
    }
    return false;
}

// chaque courbe raccordée recalcule ses premiers points à partir de la fin de son parent.
// On répète autant de fois qu'il y a de courbes pour que les chaînes A -> B -> C se propagent
// jusqu'au bout, quel que soit l'ordre des courbes dans la liste.
void Application::appliquerRaccords()
{
    for (size_t passe = 0; passe < m_curves.size(); ++passe)
        for (Curve& c : m_curves)
        {
            if (c.parent < 0 || c.raccord < 0)
                continue;
            if (Curve* p = findCurve(c.parent))
                raccorder(p->points, c.points, c.raccord);
        }
}

// crée une nouvelle courbe qui part de la fin de la courbe active, raccordée en C0, C1 ou C2 :
// ses continuite+1 premiers points sont imposés, on clique ensuite les points libres
void Application::newRaccordCurve(int continuite)
{
    Curve* p = activeCurve();
    if (!p || (int)p->points.size() < (std::max)(2, continuite + 1))
        return;
    Curve c;
    c.id = m_nextId++;
    c.parent = p->id;
    c.raccord = continuite;
    c.points.assign(continuite + 1, p->points.back());   // remplacés par appliquerRaccords
    m_curves.push_back(c);
    setActive(std::prev(m_curves.end()));
    setMode(Mode::Ajout);
    appliquerRaccords();
}

void Application::deleteSelectedPoint()
{
    Curve* c = activeCurve();
    if (!c || m_selectedPoint < 0 || m_selectedPoint >= (int)c->points.size())
        return;
    c->points.erase(c->points.begin() + m_selectedPoint);
    m_selectedPoint = -1;   // les indices ont changé
    m_dragging = false;
}

// Q8 : répète le point sélectionné (la copie est insérée juste après lui dans la liste)
void Application::duplicateSelectedPoint()
{
    Curve* c = activeCurve();
    if (!c || m_selectedPoint < 0 || m_selectedPoint >= (int)c->points.size())
        return;
    const Point copie = c->points[m_selectedPoint];
    c->points.insert(c->points.begin() + m_selectedPoint + 1, copie);
    ++m_selectedPoint;   // on sélectionne la copie : appuyer encore sur M la répète encore
}

// ---------------------------------------------------------------------
//  Q3 : pas
// ---------------------------------------------------------------------

void Application::setNbPas(int n)
{
    if (n < 1) n = 1;
    if (n > 20000) n = 20000;
    m_nbPas = n;
}

// ---------------------------------------------------------------------
//  Q7 : matrice
// ---------------------------------------------------------------------

Point Application::pivot()
{
    Curve* c = activeCurve();
    if (!c || c->points.empty())
        return Point{ m_width / 2.f, m_height / 2.f };
    return barycentre(c->points);
}

// Chaque geste de la souris est une transformation élémentaire E (translation, rotation,
// échelle ou cisaillement) qu'on compose à GAUCHE de la matrice globale :  M <- E' . M
// Pour R, S et Sh, E' = T(C) . E . T(-C) agit autour du centre C de la courbe affichée.
void Application::composer(const Mat3& E, bool autourDuCentre)
{
    if (autourDuCentre)
    {
        const Point C = m_matrix * pivot();   // centre de la courbe telle qu'elle est affichée
        m_matrix = autourDe(E, C) * m_matrix;
    }
    else
        m_matrix = E * m_matrix;
}

// la transformation devient définitive : on remplace les points de contrôle par M * P
void Application::applyMatrix()
{
    Curve* c = activeCurve();
    if (!c)
        return;
    for (Point& p : c->points)
        p = m_matrix * p;
    resetMatrix();
}

void Application::resetMatrix()
{
    m_matrix = Mat3::identity();
}

// ---------------------------------------------------------------------
//  Entrées souris / clavier
// ---------------------------------------------------------------------

void Application::onMouseButton(int button, int action, int mods, double x, double y)
{
    if (action == GLFW_RELEASE)
    {
        m_dragging = false;
        m_rotating = false;
        m_shearing = false;
        return;
    }
    m_lastX = x;
    m_lastY = y;

    switch (m_mode)
    {
    case Mode::Ajout:
        if (button == GLFW_MOUSE_BUTTON_LEFT)
        {
            if (!activeCurve())
                newCurve();
            m_active->points.push_back(Point{ (float)x, (float)y });
            m_selectedPoint = (int)m_active->points.size() - 1;
        }
        else if (button == GLFW_MOUSE_BUTTON_RIGHT)   // raccourci : déplacer sans changer de mode
            pickAnyCurve((float)x, (float)y);
        break;

    case Mode::Edition:
        pickAnyCurve((float)x, (float)y);   // un point de n'importe quelle courbe
        break;

    case Mode::Transformation:
        if (button == GLFW_MOUSE_BUTTON_LEFT && (mods & GLFW_MOD_CONTROL))
            m_shearing = true;    // Ctrl + glisser = cisaillement
        else if (button == GLFW_MOUSE_BUTTON_LEFT)
            m_dragging = true;    // glisser = translation
        else if (button == GLFW_MOUSE_BUTTON_RIGHT)
            m_rotating = true;    // clic droit + glisser = rotation
        break;
    }
}

// molette en mode transformation : mise à l'échelle autour du centre (x1.1 par cran)
void Application::onScroll(double yoffset)
{
    if (m_mode != Mode::Transformation || !activeCurve() || yoffset == 0.0)
        return;
    const float k = std::pow(1.1f, (float)yoffset);
    composer(Mat3::scale(k, k), true);
}

void Application::onCursorPos(double x, double y)
{
    const float dx = (float)(x - m_lastX);
    const float dy = (float)(y - m_lastY);
    m_lastX = x;
    m_lastY = y;

    if (m_mode == Mode::Transformation)
    {
        if (!activeCurve())
            return;
        if (m_dragging)     // translation du déplacement de la souris
            composer(Mat3::translation(dx, dy), false);
        if (m_rotating)     // 0,5 degré par pixel parcouru horizontalement
            composer(Mat3::rotate(dx * 0.5f * 3.14159265f / 180.f), true);
        if (m_shearing)     // 0,005 de cisaillement par pixel
            composer(Mat3::shear(dx * 0.005f, dy * 0.005f), true);
        return;
    }

    Curve* c = activeCurve();
    if (m_dragging && c && m_selectedPoint >= 0 && m_selectedPoint < (int)c->points.size())
        c->points[m_selectedPoint] = Point{ (float)x, (float)y };
}

// touches non imprimables (même position quel que soit le clavier)
void Application::onKey(int key, int action, int mods)
{
    if (action == GLFW_RELEASE)
        return;

    switch (key)
    {
    case GLFW_KEY_TAB:
        if (mods & GLFW_MOD_SHIFT) previousCurve(); else nextCurve();
        break;
    case GLFW_KEY_DELETE:
        if (mods & GLFW_MOD_CONTROL) deleteActiveCurve(); else deleteSelectedPoint();
        break;
    case GLFW_KEY_ESCAPE:
        setMode(Mode::Ajout);
        m_selectedPoint = -1;
        break;
    default:
        break;
    }
}

// caractères tapés : on passe par le caractère et non par la touche,
// sinon les lettres seraient celles d'un clavier QWERTY sur un clavier AZERTY
void Application::onChar(unsigned int c)
{
    switch (c)
    {
    case '+': setNbPas(m_nbPas * 2); break;   // Q3 : courbe plus lisse
    case '-': setNbPas(m_nbPas / 2); break;   // Q3 : courbe plus anguleuse
    case 'a': case 'A': setMode(Mode::Ajout); break;
    case 'e': case 'E': setMode(Mode::Edition); break;
    case 't': case 'T': setMode(Mode::Transformation); break;
    case 'n': case 'N': newCurve(); break;
    case 'g': case 'G': generateRandomCurve(60); break;
    case 'm': case 'M': duplicateSelectedPoint(); break;   // Q8
    case 'x': case 'X':
        m_methode = (m_methode == Methode::Casteljau) ? Methode::Pascal
                  : (m_methode == Methode::Pascal) ? Methode::LesDeux : Methode::Casteljau;
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------
//  Titre de la fenêtre et panneau ImGui
// ---------------------------------------------------------------------

std::string Application::windowTitle() const
{
    char buf[256];
    std::snprintf(buf, sizeof(buf), "Courbes de Bézier  |  Mode : %s  |  Courbe %d/%d  |  Pas : 1/%d  |  %s",
        nomMode(m_mode), activeIndex() + 1, (int)m_curves.size(), m_nbPas, nomMethode(m_methode));
    return buf;
}

// numéros des points de la courbe active, écrits à côté des points.
// Des points confondus n'ont qu'une étiquette, avec leur multiplicité : "P3 x5"
void Application::drawLabels()
{
    Curve* c = activeCurve();
    if (!m_afficherNumeros || !c || c->points.size() > 80)
        return;
    const std::vector<Point>& P = c->points;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    for (int i = 0; i < (int)P.size(); ++i)
    {
        // on n'étiquette que le premier point d'un groupe de points confondus
        bool dejaVu = false;
        for (int j = 0; j < i && !dejaVu; ++j)
            dejaVu = (std::fabs(P[j].x - P[i].x) <= 0.5f && std::fabs(P[j].y - P[i].y) <= 0.5f);
        if (dejaVu)
            continue;

        // même position que le point affiché (transformé pendant l'aperçu de la matrice)
        const Point affiche = (m_mode == Mode::Transformation) ? m_matrix * P[i] : P[i];
        const int k = multiplicite(P, i);
        char label[32];
        if (k > 1)
            std::snprintf(label, sizeof(label), "P%d x%d", i, k);
        else
            std::snprintf(label, sizeof(label), "P%d", i);
        dl->AddText(ImVec2(affiche.x + 7.f, affiche.y - 20.f),
                    k > 1 ? IM_COL32(200, 90, 0, 255) : IM_COL32(70, 70, 70, 255), label);
    }
}

void Application::drawUI()
{
    drawLabels();

    // panneau collé au bord droit, sur toute la hauteur, même quand on agrandit la fenêtre
    // (une barre de défilement apparaît si le contenu dépasse)
    const float largeurPanneau = 360.f;
    ImGui::SetNextWindowPos(ImVec2((float)m_width - largeurPanneau, 0.f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(largeurPanneau, (float)m_height), ImGuiCond_Always);
    ImGui::Begin("Panneau", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize
                                   | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);

    // ----- Mode -----
    ImGui::SeparatorText("Mode");
    if (ImGui::RadioButton("Ajout (A)", m_mode == Mode::Ajout)) setMode(Mode::Ajout);
    ImGui::SameLine();
    if (ImGui::RadioButton("Édition (E)", m_mode == Mode::Edition)) setMode(Mode::Edition);
    ImGui::SameLine();
    if (ImGui::RadioButton("Transfo (T)", m_mode == Mode::Transformation)) setMode(Mode::Transformation);
    switch (m_mode)
    {
    case Mode::Ajout: ImGui::TextDisabled("Clic gauche : ajouter un point. Clic droit : déplacer."); break;
    case Mode::Edition: ImGui::TextDisabled("Glisser un point pour le déplacer. Suppr : le supprimer."); break;
    case Mode::Transformation: ImGui::TextDisabled("Remplit la matrice M (voir en bas du panneau)."); break;
    }

    // ----- Affichage : pastilles à cliquer (bleue = affiché, grise = masqué) -----
    ImGui::SeparatorText("Affichage");
    auto pastille = [](const char* label, bool& actif) {
        ImGui::PushStyleColor(ImGuiCol_Button, actif ? ImVec4(0.26f, 0.59f, 0.98f, 1.f) : ImVec4(0.80f, 0.80f, 0.80f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, actif ? ImVec4(0.36f, 0.66f, 1.f, 1.f) : ImVec4(0.72f, 0.72f, 0.72f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_Text, actif ? ImVec4(1.f, 1.f, 1.f, 1.f) : ImVec4(0.30f, 0.30f, 0.30f, 1.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.f);
        if (ImGui::Button(label))
            actif = !actif;
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
    };
    pastille("P0, P1, ...", m_afficherNumeros);
    ImGui::SameLine();
    pastille("Polygone", m_afficherPolygone);
    ImGui::SameLine();
    pastille("Points", m_afficherPoints);

    // ----- Courbes -----
    ImGui::SeparatorText("Courbes (Q4, Q5)");
    if (ImGui::BeginListBox("##courbes", ImVec2(-FLT_MIN, 4.25f * ImGui::GetTextLineHeightWithSpacing())))
    {
        int i = 1;
        for (auto it = m_curves.begin(); it != m_curves.end(); ++it, ++i)
        {
            char label[64];
            std::snprintf(label, sizeof(label), "Courbe %d  (%d points)##%d", i, (int)it->points.size(), i);
            if (ImGui::Selectable(label, it == m_active))
                setActive(it);
        }
        if (m_curves.empty())
            ImGui::TextDisabled("Cliquez dans la fenêtre pour créer une courbe.");
        ImGui::EndListBox();
    }
    if (ImGui::Button("Nouvelle (N)")) newCurve();
    ImGui::SameLine();
    if (ImGui::Button("Supprimer (Ctrl+Suppr)")) deleteActiveCurve();
    if (ImGui::Button("< Précédente")) previousCurve();
    ImGui::SameLine();
    if (ImGui::Button("Suivante (Tab) >")) nextCurve();

    // ----- Points -----
    ImGui::SeparatorText("Points de contrôle (Q6, Q8)");
    Curve* c = activeCurve();
    if (c && !c->points.empty())
    {
        const std::vector<Point>& P = c->points;
        ImGui::Text("%d points, courbe de degré n = %d", (int)P.size(), (int)P.size() - 1);

        // tableau des points : indice, coordonnées, multiplicité
        const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter
                                    | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
        if (ImGui::BeginTable("##points", 4, flags, ImVec2(-FLT_MIN, 6.5f * ImGui::GetTextLineHeightWithSpacing())))
        {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Point");
            ImGui::TableSetupColumn("x");
            ImGui::TableSetupColumn("y");
            ImGui::TableSetupColumn("Multiplicité");
            ImGui::TableHeadersRow();
            for (int i = 0; i < (int)P.size(); ++i)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                char label[32];
                std::snprintf(label, sizeof(label), "P%d", i);
                if (ImGui::Selectable(label, i == m_selectedPoint, ImGuiSelectableFlags_SpanAllColumns))
                    m_selectedPoint = i;
                ImGui::TableNextColumn(); ImGui::Text("%.0f", P[i].x);
                ImGui::TableNextColumn(); ImGui::Text("%.0f", P[i].y);
                ImGui::TableNextColumn();
                const int k = multiplicite(P, i);
                if (k > 1)
                    ImGui::TextColored(ImVec4(0.8f, 0.35f, 0.f, 1.f), "x%d", k);
                else
                    ImGui::TextDisabled("1");
            }
            ImGui::EndTable();
        }

        if (m_selectedPoint >= 0 && m_selectedPoint < (int)P.size())
        {
            Point& p = c->points[m_selectedPoint];
            ImGui::Text("P%d", m_selectedPoint);
            ImGui::SameLine();
            ImGui::DragFloat2("##coord", &p.x, 1.f, 0.f, 0.f, "%.0f");
            if (ImGui::Button("Supprimer (Suppr)")) deleteSelectedPoint();
            ImGui::SameLine();
            if (ImGui::Button("Répéter le point (M)")) duplicateSelectedPoint();
        }
        else
            ImGui::TextDisabled("Cliquez une ligne ou un point (mode Édition) pour le sélectionner.");
    }
    else
        ImGui::TextDisabled("La courbe active n'a pas encore de point.");

    // ----- Raccords -----
    ImGui::SeparatorText("Raccords (Q10)");
    if (m_active == m_curves.end())
        ImGui::TextDisabled("Aucune courbe active.");
    else
    {
        Curve& Q = *m_active;

        // 1) prolonger la courbe active par une nouvelle courbe déjà raccordée
        ImGui::Text("Nouvelle courbe à la suite de la courbe %d :", activeIndex() + 1);
        if (ImGui::Button("C0")) newRaccordCurve(0);
        ImGui::SameLine();
        if (ImGui::Button("C1")) newRaccordCurve(1);
        ImGui::SameLine();
        if (ImGui::Button("C2")) newRaccordCurve(2);
        ImGui::SameLine();
        ImGui::TextDisabled("puis cliquer ses points");

        // 2) raccorder le début de la courbe active à la fin d'une autre courbe existante
        ImGui::Text("Début de la courbe %d raccordé à la fin de :", activeIndex() + 1);
        char apercu[32] = "aucune";
        if (Q.parent >= 0 && indexOf(Q.parent) >= 0)
            std::snprintf(apercu, sizeof(apercu), "Courbe %d", indexOf(Q.parent) + 1);
        ImGui::SetNextItemWidth(120.f);
        if (ImGui::BeginCombo("##parent", apercu))
        {
            if (ImGui::Selectable("aucune", Q.parent < 0))
            {
                Q.parent = -1;
                Q.raccord = -1;
            }
            int i = 1;
            for (const Curve& c : m_curves)
            {
                // ni elle-même, ni une courbe qui en dépend déjà (sinon boucle de raccords)
                if (c.id != Q.id && !creeraitUneBoucle(Q.id, c.id))
                {
                    char label[32];
                    std::snprintf(label, sizeof(label), "Courbe %d", i);
                    if (ImGui::Selectable(label, Q.parent == c.id))
                    {
                        Q.parent = c.id;
                        if (Q.raccord < 0)
                            Q.raccord = 0;
                        m_selectedPoint = -1;   // le point sélectionné est peut-être devenu imposé
                    }
                }
                ++i;
            }
            ImGui::EndCombo();
        }

        Curve* parent = (Q.parent >= 0) ? findCurve(Q.parent) : nullptr;
        if (parent)
        {
            ImGui::SameLine();
            int r = Q.raccord;
            ImGui::RadioButton("C0##r", &r, 0); ImGui::SameLine();
            ImGui::RadioButton("C1##r", &r, 1); ImGui::SameLine();
            ImGui::RadioButton("C2##r", &r, 2);
            if (r != Q.raccord)
            {
                Q.raccord = r;
                m_selectedPoint = -1;
            }
        }

        if (parent && Q.raccord >= 0)
        {
            const Curve& P = *parent;
            const int besoin = Q.raccord + 1;
            if ((int)Q.points.size() < besoin || (int)P.points.size() < besoin)
                ImGui::TextColored(ImVec4(0.8f, 0.2f, 0.2f, 1.f),
                    "Il faut au moins %d points dans chacune des deux courbes.", besoin);
            else
            {
                // vérification numérique à la jonction : P(1) = Q(0), P'(1) = Q'(0), P''(1) = Q''(0)
                auto ecart = [](Point a, Point b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); };
                const Point Pn = P.points.back();
                ImGui::Text("|P(1) - Q(0)|     = %.3f", ecart(Pn, Q.points.front()));
                ImGui::Text("|P'(1) - Q'(0)|   = %.3f", ecart(deriveeFin(P.points, 1), deriveeDebut(Q.points, 1)));
                ImGui::Text("|P''(1) - Q''(0)| = %.3f", ecart(deriveeFin(P.points, 2), deriveeDebut(Q.points, 2)));
                ImGui::TextDisabled("En violet : les %d point(s) imposé(s) par le raccord.", besoin);
            }
        }
    }
    ImGui::TextWrapped("Contrôle local : déplacer un point (mode E) et regarder quelles courbes changent.");

    // ----- Tracé -----
    ImGui::SeparatorText("Tracé (Q2, Q3)");
    int methode = (int)m_methode;
    ImGui::RadioButton("De Casteljau", &methode, (int)Methode::Casteljau); ImGui::SameLine();
    ImGui::RadioButton("Pascal", &methode, (int)Methode::Pascal); ImGui::SameLine();
    ImGui::RadioButton("Les deux (X)", &methode, (int)Methode::LesDeux);
    m_methode = (Methode)methode;

    int pas = m_nbPas;
    if (ImGui::InputInt("Nb de pas (+/-)", &pas, 50, 500))
        setNbPas(pas);
    ImGui::TextDisabled("pas = 1/%d = %.5f (%d segments)", m_nbPas, 1.0 / m_nbPas, m_nbPas);
    ImGui::Text("Calcul par image : Casteljau %.2f ms, Pascal %.2f ms", m_tempsCasteljau, m_tempsPascal);

    if (ImGui::Button("Générer 60 points (G)")) generateRandomCurve(60);
    ImGui::SameLine();
    if (ImGui::Button("Comparer les méthodes")) benchmark();
    if (m_benchNbPoints > 0)
        ImGui::Text("%d points, %d pas : Casteljau %.2f ms, Pascal %.2f ms",
            m_benchNbPoints, m_nbPas, m_benchCasteljau, m_benchPascal);

    // ----- Matrice -----
    ImGui::SeparatorText("Matrice homogène (Q7)");
    ImGui::TextWrapped("Souris (mode T) : glisser = translation, clic droit + glisser = rotation, "
                       "molette = échelle, Ctrl + glisser = cisaillement.");
    ImGui::TextWrapped("Ou bien : cliquer une case de M et taper sa valeur.");

    // écriture homogène : P = (x, y, 1)  et  P' = M . P
    ImGui::Spacing();
    ImGui::Text("P = (x, y, 1)       P' = M . P");

    // la matrice 3x3 complète : les deux premières lignes sont modifiables,
    // la dernière (0 0 1) est imposée par l'écriture homogène d'une transformation affine
    bool caseModifiee = false;
    if (ImGui::BeginTable("##M", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame))
    {
        for (int row = 0; row < 3; ++row)
        {
            ImGui::TableNextRow();
            for (int col = 0; col < 3; ++col)
            {
                ImGui::TableNextColumn();
                if (row < 2)
                {
                    char id[16];
                    std::snprintf(id, sizeof(id), "##m%d%d", row, col);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    caseModifiee |= ImGui::InputFloat(id, &m_matrix(row, col), 0.f, 0.f, "%.3f");
                }
                else
                    ImGui::TextDisabled("%d", col == 2 ? 1 : 0);
            }
        }
        ImGui::EndTable();
    }
    if (caseModifiee)
        setMode(Mode::Transformation);   // pour voir l'aperçu

    // exemple de calcul sur le point sélectionné
    if (c && m_selectedPoint >= 0 && m_selectedPoint < (int)c->points.size())
    {
        const PointH p = versHomogene(c->points[m_selectedPoint]);
        const PointH q = m_matrix * p;
        ImGui::Text("M . P%d = M . (%.0f, %.0f, %.0f) = (%.0f, %.0f, %.0f)",
            m_selectedPoint, p.x, p.y, p.w, q.x, q.y, q.w);
    }

    if (ImGui::Button("Appliquer aux points")) applyMatrix();
    ImGui::SameLine();
    if (ImGui::Button("Réinitialiser")) resetMatrix();
    ImGui::TextDisabled("En gris clair : la courbe avant transformation.");

    ImGui::End();
}
