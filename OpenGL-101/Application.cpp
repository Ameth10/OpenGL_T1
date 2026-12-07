#define GLEW_STATIC 1
#include "GL/glew.h"
// ici w dans wglew est pour Windows
#include "GL/wglew.h"
#include <GLFW/glfw3.h>
#include "imgui.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>   // offsetof
#include <cstdio>
#include <iterator>
#include <random>
#include <sstream>
#include "Application.h"

// =====================================================================
//  Application : état du programme, dessin OpenGL, entrées et panneau.
//  Les algorithmes sont dans Bezier.cpp, Geometrie.cpp et BSpline.cpp.
// =====================================================================

namespace
{
    // couleurs
    const vec3 GRIS_CLAIR   { 0.80f, 0.80f, 0.80f };  // polygone avant transformation, parties découpées
    const vec3 GRIS_INACTIF { 0.62f, 0.62f, 0.62f };  // courbes non actives
    const vec3 GRIS_POLYGONE{ 0.35f, 0.35f, 0.35f };  // polygone de contrôle actif
    const vec3 ROUGE_POINTS { 0.85f, 0.20f, 0.20f };  // points de contrôle actifs
    const vec3 VERT_SELECT  { 0.10f, 0.65f, 0.20f };  // points sélectionnés
    const vec3 ORANGE_CAST  { 0.95f, 0.45f, 0.05f };  // Bézier, De Casteljau
    const vec3 BLEU_PASCAL  { 0.15f, 0.35f, 0.95f };  // Bézier, Pascal / Bernstein
    const vec3 VIOLET_IMPOSE{ 0.55f, 0.25f, 0.85f };  // points imposés (raccord, fermeture)
    const vec3 TURQUOISE    { 0.00f, 0.55f, 0.55f };  // B-spline
    const vec3 MAGENTA      { 0.80f, 0.10f, 0.55f };  // NURBS
    const vec3 VERT_LOCAL   { 0.20f, 0.80f, 0.30f };  // morceaux recalculés (contrôle local)
    const vec3 FENETRE      { 0.10f, 0.50f, 0.45f };  // fenêtre de découpage
    const vec3 REMPLI_ACTIF { 1.00f, 0.85f, 0.65f };  // remplissage de la courbe active
    const vec3 REMPLI       { 0.88f, 0.88f, 0.88f };  // remplissage des autres courbes
    const vec3 ENVELOPPE_A  { 0.95f, 0.65f, 0.35f };
    const vec3 ENVELOPPE_B  { 0.45f, 0.60f, 0.95f };
    const vec3 NOIR         { 0.05f, 0.05f, 0.05f };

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
        case Mode::Transformation: return "Transformation";
        default: return "Fenêtre";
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

    const char* nomType(TypeCourbe t)
    {
        switch (t)
        {
        case TypeCourbe::Bezier: return "Bézier";
        case TypeCourbe::BSpline: return "B-spline";
        default: return "NURBS";
        }
    }

    // pastille : bouton arrondi bleu (actif) ou gris (inactif)
    bool pastille(const char* label, bool& actif)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, actif ? ImVec4(0.26f, 0.59f, 0.98f, 1.f) : ImVec4(0.80f, 0.80f, 0.80f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, actif ? ImVec4(0.36f, 0.66f, 1.f, 1.f) : ImVec4(0.72f, 0.72f, 0.72f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_Text, actif ? ImVec4(1.f, 1.f, 1.f, 1.f) : ImVec4(0.30f, 0.30f, 0.30f, 1.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.f);
        const bool clic = ImGui::Button(label);
        if (clic)
            actif = !actif;
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        return clic;
    }

    float distance(Point a, Point b)
    {
        return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
    }

    const ImVec4 ROUGE_TEXTE(0.80f, 0.20f, 0.20f, 1.f);
    const ImVec4 VERT_TEXTE(0.10f, 0.55f, 0.20f, 1.f);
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

    for (Curve& c : m_curves)
        if (c.type != TypeCourbe::Bezier)
            preparerSpline(c);          // poids et vecteur nodal à la bonne taille
    appliquerRaccords();                // Q9 / Q10 : points imposés par les raccords et fermetures

    std::vector<Vertex> vertices;
    m_drawCmds.clear();

    // pixels (origine en haut à gauche) -> coordonnées OpenGL entre -1 et 1 (y inversé)
    auto toNDC = [&](const Point& p) {
        return vec3{ 2.f * p.x / m_width - 1.f, 1.f - 2.f * p.y / m_height, 0.f };
    };
    // ajoute une suite de points à tracer avec une primitive (lignes reliées, segments, points...)
    auto ajouter = [&](const std::vector<Point>& pts, vec3 couleur, uint32_t primitive, float taille) {
        if (pts.empty())
            return;
        m_drawCmds.push_back(DrawCmd{ primitive, (int)vertices.size(), (int)pts.size(), taille });
        for (const Point& p : pts)
            vertices.push_back(Vertex{ toNDC(p), couleur });
    };

    const bool decouper = m_decoupage && fenetreValide();

    // ----- 1. calcul des tracés de toutes les courbes -----
    struct Trace
    {
        std::list<Curve>::iterator it;
        std::vector<Point> P;        // points affichés (transformés pendant l'aperçu de M)
        std::vector<Point> courbe;   // tracé principal
        std::vector<Point> courbe2;  // 2e tracé (Pascal en mode "les deux")
        std::vector<Point> avant;    // tracé avant transformation (aperçu)
        bool ferme = false;
    };
    std::vector<Trace> traces;
    double tC = 0.0, tP = 0.0, tS = 0.0;

    for (auto it = m_curves.begin(); it != m_curves.end(); ++it)
    {
        Trace tr;
        tr.it = it;
        tr.P = it->points;
        const bool active = (it == m_active);
        const bool apercu = active && m_mode == Mode::Transformation;
        if (apercu)
            for (Point& p : tr.P)
                p = m_matrix * p;    // Q7 : P' = M . P

        if (it->type == TypeCourbe::Bezier)
        {
            if (tr.P.size() >= 2)
            {
                if (apercu)
                    tr.avant = courbeCasteljau(it->points, m_nbPas);
                if (m_methode != Methode::Pascal)
                {
                    auto debut = std::chrono::steady_clock::now();
                    tr.courbe = courbeCasteljau(tr.P, m_nbPas);
                    tC += millisecondes(debut);
                }
                if (m_methode != Methode::Casteljau)
                {
                    auto debut = std::chrono::steady_clock::now();
                    std::vector<Point> c = courbePascal(tr.P, m_nbPas);
                    tP += millisecondes(debut);
                    if (tr.courbe.empty())
                        tr.courbe = c;
                    else
                        tr.courbe2 = c;
                }
            }
        }
        else
        {
            const int p = degreEffectif(*it);
            static const std::vector<float> sansPoids;
            const std::vector<float>& w = (it->type == TypeCourbe::NURBS) ? it->poids : sansPoids;
            if (p >= 1 && tr.P.size() >= 2)
            {
                auto debut = std::chrono::steady_clock::now();
                if (apercu)
                {
                    tr.avant = courbeBSpline(it->points, w, p, it->noeuds, m_nbPas);
                    tr.courbe = courbeBSpline(tr.P, w, p, it->noeuds, m_nbPas);
                }
                else
                {
                    // Partie 2, bonus : seuls les morceaux touchés par une modification sont recalculés
                    tr.courbe = courbeBSplineCache(tr.P, w, p, it->noeuds, m_nbPas, it->cache);
                    const int nbRecalcules = (int)it->cache.recalcules.size();
                    if (active && nbRecalcules > 0)
                    {
                        m_morceauxRecalcules = nbRecalcules;
                        m_morceauxTotal = it->cache.nbMorceaux;
                        // on garde en mémoire les morceaux recalculés lors d'une modification locale
                        if (nbRecalcules < it->cache.nbMorceaux)
                        {
                            m_idSurligne = it->id;
                            m_morceauxSurlignes = it->cache.recalcules;
                        }
                        else if (m_idSurligne == it->id)
                            m_morceauxSurlignes.clear();
                    }
                }
                tS += millisecondes(debut);
            }
        }
        tr.ferme = estFermee(*it);
        traces.push_back(tr);
    }
    m_tempsCasteljau = tC;
    m_tempsPascal = tP;
    m_tempsSpline = tS;

    // ----- 2. remplissages (Q9), dessinés en premier, sous les courbes -----
    for (const Trace& tr : traces)
    {
        if (!tr.it->remplie || !tr.ferme || tr.courbe.size() < 3)
            continue;
        std::vector<Point> poly = tr.courbe;
        if (decouper)
            poly = sutherlandHodgman(poly, m_fenetre);
        ajouter(remplissageLCA(poly), tr.it == m_active ? REMPLI_ACTIF : REMPLI, GL_LINES, 1.f);
    }

    // ----- 3. fenêtre de découpage (Q9) -----
    if (!m_fenetre.empty())
    {
        std::vector<Point> contour = m_fenetre;
        if (m_fenetreFermee)
            contour.push_back(m_fenetre.front());
        ajouter(contour, FENETRE, GL_LINE_STRIP, 2.f);
        ajouter(m_fenetre, FENETRE, GL_POINTS, 7.f);
    }

    // ----- 4. polygones, courbes et points -----
    for (const Trace& tr : traces)
    {
        const bool active = (tr.it == m_active);
        const Curve& c = *tr.it;

        // aperçu de la matrice : position avant transformation en gris clair
        if (!tr.avant.empty())
        {
            if (m_afficherPolygone)
                ajouter(c.points, GRIS_CLAIR, GL_LINE_STRIP, 1.f);
            ajouter(tr.avant, GRIS_CLAIR, GL_LINE_STRIP, 2.f);
        }

        // Q1 : polygone de contrôle
        if (m_afficherPolygone)
            ajouter(tr.P, active ? GRIS_POLYGONE : GRIS_CLAIR, GL_LINE_STRIP, 1.f);

        // Q2 : la courbe, reliée 2 à 2 par des segments
        vec3 couleur = GRIS_INACTIF;
        if (active)
            couleur = (c.type == TypeCourbe::BSpline) ? TURQUOISE : (c.type == TypeCourbe::NURBS) ? MAGENTA : ORANGE_CAST;
        if (active && c.type == TypeCourbe::Bezier && m_methode == Methode::Pascal)
            couleur = BLEU_PASCAL;
        const bool lesDeux = !tr.courbe2.empty();

        if (decouper && tr.courbe.size() >= 2)
        {
            // Q9 : partie hors de la fenêtre en gris clair, partie visible en couleur
            ajouter(tr.courbe, GRIS_CLAIR, GL_LINE_STRIP, 1.f);
            if (tr.ferme)
            {
                const std::vector<Point> visible = sutherlandHodgman(tr.courbe, m_fenetre);   // polygone
                if (visible.size() >= 2)
                    ajouter(visible, couleur, GL_LINE_LOOP, 2.5f);
            }
            else
                for (const std::vector<Point>& morceau : decouperPolyligne(tr.courbe, m_fenetre))   // Cyrus-Beck
                    ajouter(morceau, couleur, GL_LINE_STRIP, 2.5f);
        }
        else
        {
            ajouter(tr.courbe, couleur, GL_LINE_STRIP, lesDeux ? 4.f : 2.f);
            if (lesDeux)   // trait épais orange (Casteljau) dessous, trait fin bleu (Pascal) dessus
                ajouter(tr.courbe2, active ? BLEU_PASCAL : GRIS_INACTIF, GL_LINE_STRIP, 1.5f);
        }

        // Partie 2, Q4 : morceaux recalculés lors du dernier déplacement (contrôle local)
        if (active && m_afficherControleLocal && c.type != TypeCourbe::Bezier && m_idSurligne == c.id
            && !tr.avant.size())
        {
            const int p = degreEffectif(c);
            static const std::vector<float> sansPoids;
            const std::vector<float>& w = (c.type == TypeCourbe::NURBS) ? c.poids : sansPoids;
            for (int j : m_morceauxSurlignes)
                if (j + 1 < (int)c.noeuds.size() && c.noeuds[j] < c.noeuds[j + 1])
                    ajouter(morceauBSpline(tr.P, w, p, c.noeuds, j, 40), VERT_LOCAL, GL_LINE_STRIP, 5.f);
        }

        // points de contrôle (imposés par un raccord ou une fermeture : en violet)
        if (m_afficherPoints)
        {
            const int imposes = (std::min)(nbPointsImposes(tr.it), (int)tr.P.size());
            std::vector<Point> libres(tr.P.begin() + imposes, tr.P.end());
            std::vector<Point> fixes(tr.P.begin(), tr.P.begin() + imposes);
            ajouter(libres, active ? ROUGE_POINTS : GRIS_INACTIF, GL_POINTS, active ? 8.f : 6.f);
            ajouter(fixes, active ? VIOLET_IMPOSE : GRIS_INACTIF, GL_POINTS, active ? 8.f : 6.f);
        }

        // Q6 : points sélectionnés
        if (active)
        {
            std::vector<Point> sel;
            for (int i : m_selection)
                if (i >= 0 && i < (int)tr.P.size())
                    sel.push_back(tr.P[i]);
            ajouter(sel, VERT_SELECT, GL_POINTS, 12.f);
        }
    }

    // ----- 5. bonus : enveloppes convexes des deux courbes et intersections -----
    m_intersections.clear();
    m_enveloppesSeCoupent = false;
    Curve* A = activeCurve();
    Curve* B = (m_bonusAutre >= 0) ? findCurve(m_bonusAutre) : nullptr;
    if (m_afficherEnveloppes && A && B && A != B && !A->points.empty() && !B->points.empty())
    {
        const std::vector<Point> eA = jarvis(A->points);
        const std::vector<Point> eB = jarvis(B->points);
        std::vector<Point> boucleA = eA, boucleB = eB;
        boucleA.push_back(eA.front());
        boucleB.push_back(eB.front());
        ajouter(boucleA, ENVELOPPE_A, GL_LINE_STRIP, 2.f);
        ajouter(boucleB, ENVELOPPE_B, GL_LINE_STRIP, 2.f);
        m_enveloppesSeCoupent = convexesSeCoupent(eA, eB);
        if (m_enveloppesSeCoupent && A->type == TypeCourbe::Bezier && B->type == TypeCourbe::Bezier)
            m_intersections = intersectionsBezier(A->points, B->points);
        ajouter(m_intersections, NOIR, GL_POINTS, 11.f);
    }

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

void Application::setActive(std::list<Curve>::iterator it)
{
    m_active = it;
    clearSelection();
    m_dragging = m_rotating = m_shearing = m_rectSelect = false;
    m_erreurNoeuds.clear();
    m_messageFermeture.clear();
    resetMatrix();
}

void Application::setMode(Mode m)
{
    m_mode = m;
    m_dragging = m_rotating = m_shearing = m_rectSelect = false;
}

void Application::newCurve(TypeCourbe type)
{
    Curve c;
    c.id = m_nextId++;
    c.type = type;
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
    if (m_bonusAutre == m_active->id)
        m_bonusAutre = -1;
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

// changer le type d'une courbe garde ses points de contrôle
void Application::setType(Curve& c, TypeCourbe type)
{
    if (c.type == type)
        return;
    c.type = type;
    c.cache = CacheSpline{};
    if (type != TypeCourbe::Bezier)
    {
        // les raccords et fermetures de la partie 1 utilisent les formules de Bézier
        c.parent = -1;
        c.raccord = -1;
        c.fermeture = -1;
        for (Curve& autre : m_curves)
            if (autre.parent == c.id)
            {
                autre.parent = -1;
                autre.raccord = -1;
            }
        c.poids.assign(c.points.size(), 1.f);
    }
    clearSelection();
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
//  Points (Q6, Q8)
// ---------------------------------------------------------------------

// indice du point de la courbe "it" le plus proche de (x, y), à moins de radius pixels, sinon -1.
// Les points imposés (raccord, fermeture) ne sont pas sélectionnables : ils sont calculés.
int Application::pickInCurve(std::list<Curve>::iterator it, float x, float y, float radius)
{
    if (it == m_curves.end())
        return -1;
    int closest = -1;
    float minDist = radius;
    for (int i = nbPointsImposes(it); i < (int)it->points.size(); i++)
    {
        const float dist = distance(it->points[i], Point{ x, y });
        if (dist < minDist)
        {
            minDist = dist;
            closest = i;
        }
    }
    return closest;
}

bool Application::isSelected(int i) const
{
    return std::find(m_selection.begin(), m_selection.end(), i) != m_selection.end();
}

void Application::selectOnly(int i)
{
    m_selection.clear();
    if (i >= 0)
        m_selection.push_back(i);
    m_selectedPoint = i;
}

void Application::toggleSelection(int i)
{
    auto pos = std::find(m_selection.begin(), m_selection.end(), i);
    if (pos != m_selection.end())
    {
        m_selection.erase(pos);
        m_selectedPoint = m_selection.empty() ? -1 : m_selection.back();
    }
    else
    {
        m_selection.push_back(i);
        m_selectedPoint = i;
    }
}

void Application::clearSelection()
{
    m_selection.clear();
    m_selectedPoint = -1;
}

// Q6 : supprime tous les points sélectionnés (du plus grand indice au plus petit,
// pour que les indices restants ne soient pas décalés pendant la suppression)
void Application::deleteSelectedPoint()
{
    Curve* c = activeCurve();
    if (!c)
        return;
    std::vector<int> aSupprimer = m_selection;
    std::sort(aSupprimer.rbegin(), aSupprimer.rend());
    for (int i : aSupprimer)
        if (i >= 0 && i < (int)c->points.size())
            c->points.erase(c->points.begin() + i);
    clearSelection();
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
    if (!c->poids.empty() && m_selectedPoint < (int)c->poids.size())
        c->poids.insert(c->poids.begin() + m_selectedPoint + 1, c->poids[m_selectedPoint]);
    selectOnly(m_selectedPoint + 1);   // on sélectionne la copie : appuyer encore sur M la répète encore
}

// nombre de premiers points imposés par le raccord avec la courbe parent (Q10)
// ou par la fermeture de la courbe (Q9)
int Application::nbPointsImposes(std::list<Curve>::iterator it) const
{
    if (it == m_curves.end() || it->type != TypeCourbe::Bezier)
        return 0;
    if (it->fermeture >= 0)
        return it->fermeture + 1;
    if (it->parent >= 0 && it->raccord >= 0 && indexOf(it->parent) >= 0)
        return it->raccord + 1;
    return 0;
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
//  Q9 : courbes fermées, fenêtre de découpage
// ---------------------------------------------------------------------

// fermée = fermeture demandée, ou premier et dernier points de contrôle confondus
// (cas du cercle NURBS, ou d'une courbe dessinée en recliquant sur P0)
bool Application::estFermee(const Curve& c) const
{
    if (c.points.size() < 3)
        return false;
    if (c.type == TypeCourbe::Bezier && c.fermeture >= 0)
        return true;
    return distance(c.points.front(), c.points.back()) < 0.5f;
}

/*
    Fermer une courbe de Bézier : son dernier point devient égal au premier (Pn = P0, raccord C0).
    Pour une fermeture sans point anguleux, on raccorde la courbe à elle-même :
        C1 : P1 = 2 P0 - Pn-1                (même tangente au point de fermeture)
        C2 : P2 = 2 P1 - P0 + (Pn - 2 Pn-1 + Pn-2)
    ce sont exactement les formules du raccord (Q10) avec Q = P.
    Il faut assez de points pour que les points imposés (début) et utilisés (fin) soient distincts.
*/
void Application::fermerCourbe(int continuite)
{
    Curve* c = activeCurve();
    m_messageFermeture.clear();
    if (!c || c->type != TypeCourbe::Bezier)
        return;
    const bool dejaFermee = c->fermeture >= 0;
    const int nbApres = (int)c->points.size() + (dejaFermee ? 0 : 1);
    const int minimum = 2 * continuite + 3;      // n >= 2k + 2 pour que début et fin ne se chevauchent pas
    if (nbApres < (std::max)(4, minimum))
    {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "Il faut au moins %d points de contrôle pour une fermeture C%d.",
                      (std::max)(3, minimum - 1), continuite);
        m_messageFermeture = buf;
        return;
    }
    if (!dejaFermee)
        c->points.push_back(c->points.front());   // Pn = P0
    c->fermeture = continuite;
    c->parent = -1;                               // une courbe fermée n'est pas raccordée à une autre
    c->raccord = -1;
    clearSelection();
}

void Application::ouvrirCourbe()
{
    Curve* c = activeCurve();
    if (c)
        c->fermeture = -1;
}

bool Application::fenetreValide() const
{
    return m_fenetreFermee && m_fenetre.size() >= 3 && estConvexe(m_fenetre);
}

// ---------------------------------------------------------------------
//  Q10 : raccords
// ---------------------------------------------------------------------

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
// Puis chaque courbe fermée se raccorde à elle-même (Q9).
void Application::appliquerRaccords()
{
    for (size_t passe = 0; passe < m_curves.size(); ++passe)
        for (Curve& c : m_curves)
        {
            if (c.type != TypeCourbe::Bezier || c.parent < 0 || c.raccord < 0 || c.fermeture >= 0)
                continue;
            Curve* p = findCurve(c.parent);
            if (p && p->type == TypeCourbe::Bezier)
                raccorder(p->points, c.points, c.raccord);
        }
    for (Curve& c : m_curves)
        if (c.type == TypeCourbe::Bezier && c.fermeture >= 0)
        {
            const std::vector<Point> copie = c.points;
            raccorder(copie, c.points, c.fermeture);
        }
}

// crée une nouvelle courbe qui part de la fin de la courbe active, raccordée en C0, C1 ou C2 :
// ses continuite+1 premiers points sont imposés, on clique ensuite les points libres
void Application::newRaccordCurve(int continuite)
{
    Curve* p = activeCurve();
    if (!p || p->type != TypeCourbe::Bezier || (int)p->points.size() < (std::max)(2, continuite + 1))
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

// ---------------------------------------------------------------------
//  Partie 2 : B-splines et NURBS
// ---------------------------------------------------------------------

// il faut au moins p+1 points pour une B-spline de degré p : sinon on baisse le degré
int Application::degreEffectif(const Curve& c) const
{
    return (std::min)(c.degre, (int)c.points.size() - 1);
}

void Application::preparerSpline(Curve& c)
{
    const int nb = (int)c.points.size();
    c.poids.resize(nb, 1.f);
    const int p = degreEffectif(c);
    if (p < 1)
    {
        c.noeuds.clear();
        return;
    }
    if (c.typeNoeuds == TypeNoeuds::Personnalise && (int)c.noeuds.size() != nb + p + 1)
        c.typeNoeuds = TypeNoeuds::Ouvert;   // le nombre de points a changé : on repart des noeuds ouverts
    if (c.typeNoeuds == TypeNoeuds::Uniforme)
        c.noeuds = noeudsUniformes(nb, p);
    else if (c.typeNoeuds == TypeNoeuds::Ouvert)
        c.noeuds = noeudsOuverts(nb, p);
}

// Q3 : faire passer la courbe par le point sélectionné en répétant un noeud p fois
void Application::interpolerParNoeuds()
{
    Curve* c = activeCurve();
    if (!c || c->type == TypeCourbe::Bezier || m_selectedPoint < 0)
        return;
    const int p = degreEffectif(*c);
    std::vector<float> T = noeudsInterpolantPoint(c->noeuds, p, m_selectedPoint);
    std::string erreur;
    if (!noeudsValides(T, (int)c->points.size(), p, erreur))
    {
        m_erreurNoeuds = "Impossible pour ce point : " + erreur;
        return;
    }
    c->noeuds = T;
    c->typeNoeuds = TypeNoeuds::Personnalise;
    m_erreurNoeuds.clear();
}

// Q3 : faire passer la courbe par le point sélectionné en le répétant p fois
void Application::interpolerParRepetition()
{
    Curve* c = activeCurve();
    if (!c || c->type == TypeCourbe::Bezier || m_selectedPoint < 0)
        return;
    const int p = (std::max)(1, c->degre);
    for (int k = multiplicite(c->points, m_selectedPoint); k < p; ++k)
        duplicateSelectedPoint();
}

// Q7 : coniques exactes
void Application::ajouterConique(int genre)
{
    const float cx = (m_width - 360.f) * 0.5f;
    const float cy = m_height * 0.5f;
    const float r = (std::min)(cx, cy) * 0.55f;
    DefinitionNurbs d;
    switch (genre)
    {
    case 0: d = nurbsCercle(Point{ cx, cy }, r); break;
    case 1: d = nurbsEllipse(Point{ cx, cy }, 1.6f * r, r); break;
    case 2: d = nurbsArcConique(Point{ cx - 1.2f * r, cy + 0.8f * r }, Point{ cx, cy - 1.4f * r },
                                Point{ cx + 1.2f * r, cy + 0.8f * r }, 1.f); break;        // parabole
    default: d = nurbsArcConique(Point{ cx - 1.2f * r, cy + 0.8f * r }, Point{ cx, cy - 1.4f * r },
                                 Point{ cx + 1.2f * r, cy + 0.8f * r }, 3.f); break;       // hyperbole
    }
    Curve c;
    c.id = m_nextId++;
    c.type = TypeCourbe::NURBS;
    c.degre = d.p;
    c.points = d.points;
    c.poids = d.poids;
    c.noeuds = d.noeuds;
    c.typeNoeuds = TypeNoeuds::Personnalise;
    m_curves.push_back(c);
    setActive(std::prev(m_curves.end()));
    setMode(Mode::Edition);
}

// ---------------------------------------------------------------------
//  Entrées souris / clavier
// ---------------------------------------------------------------------

void Application::onMouseButton(int button, int action, int mods, double x, double y)
{
    const Point souris{ (float)x, (float)y };

    if (action == GLFW_RELEASE)
    {
        // Q6 : fin de la sélection par rectangle
        if (m_rectSelect && activeCurve())
        {
            const float x0 = (std::min)(m_rectA.x, m_rectB.x), x1 = (std::max)(m_rectA.x, m_rectB.x);
            const float y0 = (std::min)(m_rectA.y, m_rectB.y), y1 = (std::max)(m_rectA.y, m_rectB.y);
            const std::vector<Point>& P = m_active->points;
            for (int i = nbPointsImposes(m_active); i < (int)P.size(); ++i)
                if (P[i].x >= x0 && P[i].x <= x1 && P[i].y >= y0 && P[i].y <= y1 && !isSelected(i))
                {
                    m_selection.push_back(i);
                    m_selectedPoint = i;
                }
        }
        m_rectSelect = false;
        m_dragging = m_rotating = m_shearing = false;
        return;
    }
    m_lastX = x;
    m_lastY = y;
    const bool shift = (mods & GLFW_MOD_SHIFT) != 0;

    // cherche un point sous la souris : d'abord dans la courbe active, puis dans les autres
    auto chercherPoint = [&](std::list<Curve>::iterator& trouve) {
        int i = pickInCurve(m_active, souris.x, souris.y);
        trouve = m_active;
        if (i == -1)
            for (auto it = m_curves.begin(); it != m_curves.end() && i == -1; ++it)
            {
                i = pickInCurve(it, souris.x, souris.y);
                trouve = it;
            }
        return i;
    };

    switch (m_mode)
    {
    case Mode::Ajout:
        if (button == GLFW_MOUSE_BUTTON_LEFT)
        {
            if (!activeCurve())
                newCurve();
            std::vector<Point>& P = m_active->points;
            // courbe fermée : le nouveau point s'insère avant le point de fermeture Pn = P0
            if (m_active->type == TypeCourbe::Bezier && m_active->fermeture >= 0 && !P.empty())
            {
                P.insert(P.end() - 1, souris);
                selectOnly((int)P.size() - 2);
            }
            else
            {
                P.push_back(souris);
                if (m_active->type == TypeCourbe::NURBS)
                    m_active->poids.push_back(1.f);
                selectOnly((int)P.size() - 1);
            }
        }
        else if (button == GLFW_MOUSE_BUTTON_RIGHT)   // raccourci : déplacer sans changer de mode
        {
            std::list<Curve>::iterator trouve;
            const int i = chercherPoint(trouve);
            if (i != -1)
            {
                if (trouve != m_active)
                    setActive(trouve);
                selectOnly(i);
                m_dragging = true;
            }
        }
        break;

    case Mode::Edition:
    {
        // Q6 : clic = sélectionner, Shift + clic = ajouter / retirer, glisser dans le vide = rectangle
        std::list<Curve>::iterator trouve;
        const int i = chercherPoint(trouve);
        if (i != -1)
        {
            if (trouve != m_active)
                setActive(trouve);
            if (shift)
                toggleSelection(i);
            else if (!isSelected(i))
                selectOnly(i);
            else
                m_selectedPoint = i;
            m_dragging = isSelected(i);     // on déplace tous les points sélectionnés ensemble
        }
        else
        {
            if (!shift)
                clearSelection();
            m_rectSelect = true;
            m_rectA = m_rectB = souris;
        }
        break;
    }

    case Mode::Transformation:
        if (button == GLFW_MOUSE_BUTTON_LEFT && (mods & GLFW_MOD_CONTROL))
            m_shearing = true;    // Ctrl + glisser = cisaillement
        else if (button == GLFW_MOUSE_BUTTON_LEFT)
            m_dragging = true;    // glisser = translation
        else if (button == GLFW_MOUSE_BUTTON_RIGHT)
            m_rotating = true;    // clic droit + glisser = rotation
        break;

    case Mode::Fenetre:
        // Q9 : clic gauche = sommet de la fenêtre, clic droit = fermer la fenêtre
        if (button == GLFW_MOUSE_BUTTON_LEFT)
        {
            if (m_fenetreFermee)
            {
                m_fenetre.clear();
                m_fenetreFermee = false;
            }
            m_fenetre.push_back(souris);
        }
        else if (button == GLFW_MOUSE_BUTTON_RIGHT && m_fenetre.size() >= 3)
            m_fenetreFermee = true;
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

    if (m_rectSelect)
    {
        m_rectB = Point{ (float)x, (float)y };
        return;
    }

    // Q6 : tous les points sélectionnés suivent la souris
    Curve* c = activeCurve();
    if (m_dragging && c)
    {
        const int imposes = nbPointsImposes(m_active);
        for (int i : m_selection)
            if (i >= imposes && i < (int)c->points.size())
            {
                c->points[i].x += dx;
                c->points[i].y += dy;
            }
    }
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
        clearSelection();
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
    case 'w': case 'W': setMode(Mode::Fenetre); break;
    case 'n': case 'N': newCurve(TypeCourbe::Bezier); break;
    case 'b': case 'B': newCurve(TypeCourbe::BSpline); break;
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
//  Titre de la fenêtre, étiquettes et panneau ImGui
// ---------------------------------------------------------------------

std::string Application::windowTitle() const
{
    char buf[256];
    const char* type = (m_active != m_curves.end()) ? nomType(m_active->type) : "-";
    std::snprintf(buf, sizeof(buf), "Courbes de Bézier, B-splines et NURBS  |  Mode : %s  |  Courbe %d/%d (%s)  |  Pas : 1/%d  |  %s",
        nomMode(m_mode), activeIndex() + 1, (int)m_curves.size(), type, m_nbPas, nomMethode(m_methode));
    return buf;
}

// numéros des points de la courbe active, écrits à côté des points.
// Des points confondus n'ont qu'une étiquette, avec leur multiplicité : "P3 x5"
void Application::drawLabels()
{
    ImDrawList* dl = ImGui::GetBackgroundDrawList();

    // Q6 : rectangle de sélection
    if (m_rectSelect)
    {
        dl->AddRectFilled(ImVec2(m_rectA.x, m_rectA.y), ImVec2(m_rectB.x, m_rectB.y), IM_COL32(40, 160, 60, 40));
        dl->AddRect(ImVec2(m_rectA.x, m_rectA.y), ImVec2(m_rectB.x, m_rectB.y), IM_COL32(40, 160, 60, 200));
    }

    Curve* c = activeCurve();
    if (!m_afficherNumeros || !c || c->points.size() > 80)
        return;
    const std::vector<Point>& P = c->points;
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
        char label[48];
        if (k > 1)
            std::snprintf(label, sizeof(label), "P%d x%d", i, k);
        else
            std::snprintf(label, sizeof(label), "P%d", i);
        // NURBS : on affiche le poids quand il n'est pas égal à 1
        if (c->type == TypeCourbe::NURBS && c->poids.size() == P.size() && c->poids[i] != 1.f)
        {
            const std::string base = label;
            std::snprintf(label, sizeof(label), "%s (w=%.2f)", base.c_str(), c->poids[i]);
        }
        dl->AddText(ImVec2(affiche.x + 7.f, affiche.y - 20.f),
                    k > 1 ? IM_COL32(200, 90, 0, 255) : IM_COL32(70, 70, 70, 255), label);
    }
}

void Application::drawUI()
{
    drawLabels();

    // panneau collé au bord droit, sur toute la hauteur, même quand on agrandit la fenêtre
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
    if (ImGui::RadioButton("Transfo (T)", m_mode == Mode::Transformation)) setMode(Mode::Transformation);
    ImGui::SameLine();
    if (ImGui::RadioButton("Fenêtre (W)", m_mode == Mode::Fenetre)) setMode(Mode::Fenetre);
    switch (m_mode)
    {
    case Mode::Ajout: ImGui::TextDisabled("Clic gauche : ajouter un point. Clic droit : déplacer."); break;
    case Mode::Edition: ImGui::TextDisabled("Clic / Shift+clic / rectangle : sélectionner. Suppr."); break;
    case Mode::Transformation: ImGui::TextDisabled("Remplit la matrice M (section Q7)."); break;
    case Mode::Fenetre: ImGui::TextDisabled("Clic gauche : sommet. Clic droit : fermer la fenêtre."); break;
    }

    // ----- Affichage -----
    ImGui::SeparatorText("Affichage");
    pastille("P0, P1, ...", m_afficherNumeros);
    ImGui::SameLine();
    pastille("Polygone", m_afficherPolygone);
    ImGui::SameLine();
    pastille("Points", m_afficherPoints);

    uiCourbes();
    uiPoints();
    uiTrace();
    uiMatrice();
    uiFermetureDecoupage();
    uiRaccords();
    uiBonus();
    uiSpline();
    uiTests();

    ImGui::End();
}

// ----- Q4, Q5 : la liste des courbes -----
void Application::uiCourbes()
{
    if (!ImGui::CollapsingHeader("Courbes (Q4, Q5)", ImGuiTreeNodeFlags_DefaultOpen))
        return;
    if (ImGui::BeginListBox("##courbes", ImVec2(-FLT_MIN, 4.25f * ImGui::GetTextLineHeightWithSpacing())))
    {
        int i = 1;
        for (auto it = m_curves.begin(); it != m_curves.end(); ++it, ++i)
        {
            char label[96];
            std::snprintf(label, sizeof(label), "Courbe %d  -  %s, %d points%s##%d", i, nomType(it->type),
                          (int)it->points.size(), estFermee(*it) ? ", fermée" : "", i);
            if (ImGui::Selectable(label, it == m_active))
                setActive(it);
        }
        if (m_curves.empty())
            ImGui::TextDisabled("Cliquez dans la fenêtre pour créer une courbe.");
        ImGui::EndListBox();
    }
    if (ImGui::Button("Nouvelle (N)")) newCurve(TypeCourbe::Bezier);
    ImGui::SameLine();
    if (ImGui::Button("Supprimer (Ctrl+Suppr)")) deleteActiveCurve();
    if (ImGui::Button("< Précédente")) previousCurve();
    ImGui::SameLine();
    if (ImGui::Button("Suivante (Tab) >")) nextCurve();

    Curve* c = activeCurve();
    if (c)
    {
        int type = (int)c->type;
        ImGui::Text("Type :");
        ImGui::SameLine();
        ImGui::RadioButton("Bézier", &type, (int)TypeCourbe::Bezier); ImGui::SameLine();
        ImGui::RadioButton("B-spline", &type, (int)TypeCourbe::BSpline); ImGui::SameLine();
        ImGui::RadioButton("NURBS", &type, (int)TypeCourbe::NURBS);
        if (type != (int)c->type)
            setType(*c, (TypeCourbe)type);
    }
}

// ----- Q6, Q8 : les points de contrôle -----
void Application::uiPoints()
{
    if (!ImGui::CollapsingHeader("Points de contrôle (Q6, Q8)", ImGuiTreeNodeFlags_DefaultOpen))
        return;
    Curve* c = activeCurve();
    if (!c || c->points.empty())
    {
        ImGui::TextDisabled("La courbe active n'a pas encore de point.");
        return;
    }
    const bool nurbs = (c->type == TypeCourbe::NURBS) && c->poids.size() == c->points.size();
    std::vector<Point>& P = c->points;
    if (c->type == TypeCourbe::Bezier)
        ImGui::Text("%d points, courbe de degré n = %d", (int)P.size(), (int)P.size() - 1);
    else
        ImGui::Text("%d points, degré p = %d", (int)P.size(), degreEffectif(*c));

    // tableau des points : indice, coordonnées, multiplicité (et poids pour une NURBS)
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter
                                | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
    const int imposes = nbPointsImposes(m_active);
    if (ImGui::BeginTable("##points", nurbs ? 5 : 4, flags, ImVec2(-FLT_MIN, 6.5f * ImGui::GetTextLineHeightWithSpacing())))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Point");
        ImGui::TableSetupColumn("x");
        ImGui::TableSetupColumn("y");
        ImGui::TableSetupColumn("Mult.");
        if (nurbs)
            ImGui::TableSetupColumn("Poids w");
        ImGui::TableHeadersRow();
        for (int i = 0; i < (int)P.size(); ++i)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            char label[32];
            std::snprintf(label, sizeof(label), i < imposes ? "P%d (imposé)" : "P%d", i);
            if (ImGui::Selectable(label, isSelected(i), ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap) && i >= imposes)
            {
                if (ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift)
                    toggleSelection(i);
                else
                    selectOnly(i);
            }
            ImGui::TableNextColumn(); ImGui::Text("%.0f", P[i].x);
            ImGui::TableNextColumn(); ImGui::Text("%.0f", P[i].y);
            ImGui::TableNextColumn();
            const int k = multiplicite(P, i);
            if (k > 1)
                ImGui::TextColored(ImVec4(0.8f, 0.35f, 0.f, 1.f), "x%d", k);
            else
                ImGui::TextDisabled("1");
            if (nurbs)
            {
                ImGui::TableNextColumn();
                char id[16];
                std::snprintf(id, sizeof(id), "##w%d", i);
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::DragFloat(id, &c->poids[i], 0.01f, 0.01f, 50.f, "%.2f");
            }
        }
        ImGui::EndTable();
    }

    if (m_selection.size() > 1)
        ImGui::Text("%d points sélectionnés (ils se déplacent ensemble)", (int)m_selection.size());
    if (m_selectedPoint >= 0 && m_selectedPoint < (int)P.size())
    {
        Point& p = P[m_selectedPoint];
        ImGui::Text("P%d", m_selectedPoint);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150.f);
        ImGui::DragFloat2("##coord", &p.x, 1.f, 0.f, 0.f, "%.0f");
        if (ImGui::Button(m_selection.size() > 1 ? "Supprimer la sélection (Suppr)" : "Supprimer (Suppr)"))
            deleteSelectedPoint();
        ImGui::SameLine();
        if (ImGui::Button("Répéter le point (M)")) duplicateSelectedPoint();
    }
    else
        ImGui::TextDisabled("Mode Édition : clic, Shift+clic ou rectangle pour sélectionner.");
}

// ----- Q2, Q3 : méthode, pas, temps -----
void Application::uiTrace()
{
    if (!ImGui::CollapsingHeader("Tracé de Bézier (Q2, Q3)"))
        return;
    int methode = (int)m_methode;
    ImGui::RadioButton("De Casteljau", &methode, (int)Methode::Casteljau); ImGui::SameLine();
    ImGui::RadioButton("Pascal", &methode, (int)Methode::Pascal); ImGui::SameLine();
    ImGui::RadioButton("Les deux (X)", &methode, (int)Methode::LesDeux);
    m_methode = (Methode)methode;

    int pas = m_nbPas;
    if (ImGui::InputInt("Nb de pas (+/-)", &pas, 50, 500))
        setNbPas(pas);
    ImGui::TextDisabled("pas = 1/%d = %.5f (%d segments)", m_nbPas, 1.0 / m_nbPas, m_nbPas);
    ImGui::Text("Par image : Casteljau %.2f ms, Pascal %.2f ms", m_tempsCasteljau, m_tempsPascal);

    if (ImGui::Button("Générer 60 points (G)")) generateRandomCurve(60);
    ImGui::SameLine();
    if (ImGui::Button("Comparer les méthodes")) benchmark();
    if (m_benchNbPoints > 0)
        ImGui::Text("%d points, %d pas : Casteljau %.2f ms, Pascal %.2f ms",
            m_benchNbPoints, m_nbPas, m_benchCasteljau, m_benchPascal);
}

// ----- Q7 : matrice homogène -----
void Application::uiMatrice()
{
    if (!ImGui::CollapsingHeader("Matrice homogène (Q7)"))
        return;
    ImGui::TextWrapped("Souris (mode T) : glisser = translation, clic droit + glisser = rotation, "
                       "molette = échelle, Ctrl + glisser = cisaillement.");
    ImGui::TextWrapped("Ou bien : cliquer une case de M et taper sa valeur.");
    ImGui::Text("P = (x, y, 1)       P' = M . P");

    // les deux premières lignes sont modifiables, la dernière (0 0 1) est imposée
    // par l'écriture homogène d'une transformation affine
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

    Curve* c = activeCurve();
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
}

// ----- Q9 : fermeture, découpage, remplissage -----
void Application::uiFermetureDecoupage()
{
    if (!ImGui::CollapsingHeader("Fermeture, découpage, remplissage (Q9)"))
        return;
    Curve* c = activeCurve();

    ImGui::SeparatorText("Courbe fermée");
    if (c && c->type == TypeCourbe::Bezier)
    {
        ImGui::Text("Fermer la courbe active :");
        if (ImGui::Button("C0##f")) fermerCourbe(0);
        ImGui::SameLine();
        if (ImGui::Button("C1##f")) fermerCourbe(1);
        ImGui::SameLine();
        if (ImGui::Button("C2##f")) fermerCourbe(2);
        ImGui::SameLine();
        if (ImGui::Button("Ouvrir")) ouvrirCourbe();
        if (c->fermeture >= 0)
            ImGui::TextDisabled("Fermée en C%d : Pn = P0, %d point(s) imposé(s) en violet.", c->fermeture, c->fermeture + 1);
        if (!m_messageFermeture.empty())
            ImGui::TextColored(ROUGE_TEXTE, "%s", m_messageFermeture.c_str());
    }
    else if (c)
        ImGui::TextDisabled("Une B-spline / NURBS est fermée si P0 = Pn (ex. le cercle).");
    if (c)
    {
        if (pastille("Remplir (LCA)", c->remplie)) {}
        if (c->remplie && !estFermee(*c))
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(la courbe doit être fermée)");
        }
    }

    ImGui::SeparatorText("Fenêtre de découpage");
    ImGui::TextWrapped("Mode Fenêtre (W) : cliquer les sommets d'un polygone convexe, clic droit pour le fermer.");
    if (ImGui::Button("Mode Fenêtre (W)")) setMode(Mode::Fenetre);
    ImGui::SameLine();
    if (ImGui::Button("Effacer la fenêtre"))
    {
        m_fenetre.clear();
        m_fenetreFermee = false;
    }
    if (!m_fenetre.empty())
    {
        if (!m_fenetreFermee)
            ImGui::TextDisabled("%d sommet(s), fenêtre ouverte.", (int)m_fenetre.size());
        else if (estConvexe(m_fenetre))
            ImGui::TextColored(VERT_TEXTE, "Fenêtre convexe de %d sommets.", (int)m_fenetre.size());
        else
            ImGui::TextColored(ROUGE_TEXTE, "Fenêtre non convexe : Cyrus-Beck et Sutherland-Hodgman demandent un polygone convexe.");
    }
    pastille("Découper", m_decoupage);
    ImGui::SameLine();
    ImGui::TextDisabled("ouvertes : Cyrus-Beck, fermées : Sutherland-Hodgman");
}

// ----- Q10 : raccords -----
void Application::uiRaccords()
{
    if (!ImGui::CollapsingHeader("Raccords C0, C1, C2 (Q10)"))
        return;
    if (m_active == m_curves.end() || m_active->type != TypeCourbe::Bezier)
    {
        ImGui::TextDisabled("Sélectionnez une courbe de Bézier.");
        return;
    }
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

    if (Q.fermeture >= 0)
    {
        ImGui::TextDisabled("Courbe fermée : elle n'est pas raccordée à une autre.");
        return;
    }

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
        for (const Curve& autre : m_curves)
        {
            // ni elle-même, ni une courbe qui en dépend déjà (sinon boucle de raccords)
            if (autre.id != Q.id && autre.type == TypeCourbe::Bezier && !creeraitUneBoucle(Q.id, autre.id))
            {
                char label[32];
                std::snprintf(label, sizeof(label), "Courbe %d", i);
                if (ImGui::Selectable(label, Q.parent == autre.id))
                {
                    Q.parent = autre.id;
                    if (Q.raccord < 0)
                        Q.raccord = 0;
                    clearSelection();   // le point sélectionné est peut-être devenu imposé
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
            clearSelection();
        }
    }

    if (parent && Q.raccord >= 0)
    {
        const Curve& P = *parent;
        const int besoin = Q.raccord + 1;
        if ((int)Q.points.size() < besoin || (int)P.points.size() < besoin)
            ImGui::TextColored(ROUGE_TEXTE, "Il faut au moins %d points dans chacune des deux courbes.", besoin);
        else
        {
            // vérification numérique à la jonction : P(1) = Q(0), P'(1) = Q'(0), P''(1) = Q''(0)
            ImGui::Text("|P(1) - Q(0)|     = %.3f", distance(P.points.back(), Q.points.front()));
            ImGui::Text("|P'(1) - Q'(0)|   = %.3f", distance(deriveeFin(P.points, 1), deriveeDebut(Q.points, 1)));
            ImGui::Text("|P''(1) - Q''(0)| = %.3f", distance(deriveeFin(P.points, 2), deriveeDebut(Q.points, 2)));
            ImGui::TextDisabled("En violet : les %d point(s) imposé(s) par le raccord.", besoin);
        }
    }
    ImGui::TextWrapped("Contrôle local : déplacer un point (mode E) et regarder quelles courbes changent.");
}

// ----- Bonus partie 1 : enveloppes convexes -----
void Application::uiBonus()
{
    if (!ImGui::CollapsingHeader("Bonus : enveloppes convexes"))
        return;
    Curve* A = activeCurve();
    if (!A)
    {
        ImGui::TextDisabled("Aucune courbe active.");
        return;
    }
    ImGui::Text("Courbe %d avec :", activeIndex() + 1);
    ImGui::SameLine();
    char apercu[32] = "choisir";
    if (m_bonusAutre >= 0 && indexOf(m_bonusAutre) >= 0)
        std::snprintf(apercu, sizeof(apercu), "Courbe %d", indexOf(m_bonusAutre) + 1);
    ImGui::SetNextItemWidth(120.f);
    if (ImGui::BeginCombo("##autre", apercu))
    {
        int i = 1;
        for (const Curve& autre : m_curves)
        {
            if (autre.id != A->id)
            {
                char label[32];
                std::snprintf(label, sizeof(label), "Courbe %d", i);
                if (ImGui::Selectable(label, m_bonusAutre == autre.id))
                    m_bonusAutre = autre.id;
            }
            ++i;
        }
        ImGui::EndCombo();
    }
    pastille("Enveloppes (Jarvis)", m_afficherEnveloppes);
    if (m_afficherEnveloppes && m_bonusAutre >= 0 && findCurve(m_bonusAutre) && m_bonusAutre != A->id)
    {
        if (m_enveloppesSeCoupent)
        {
            ImGui::TextColored(VERT_TEXTE, "Les enveloppes s'intersectent.");
            ImGui::Text("%d point(s) d'intersection des deux courbes (en noir)", (int)m_intersections.size());
            for (size_t k = 0; k < m_intersections.size() && k < 6; ++k)
                ImGui::BulletText("(%.1f, %.1f)", m_intersections[k].x, m_intersections[k].y);
        }
        else
            ImGui::TextDisabled("Enveloppes disjointes : les courbes ne peuvent pas se couper.");
    }
}

// ----- Partie 2 : B-splines et NURBS -----
void Application::uiSpline()
{
    if (!ImGui::CollapsingHeader("B-splines et NURBS (partie 2)"))
        return;

    if (ImGui::Button("Nouvelle B-spline (B)")) newCurve(TypeCourbe::BSpline);
    ImGui::SameLine();
    if (ImGui::Button("Nouvelle NURBS")) newCurve(TypeCourbe::NURBS);

    ImGui::Text("Coniques (Q7) :");
    ImGui::SameLine();
    if (ImGui::SmallButton("Cercle")) ajouterConique(0);
    ImGui::SameLine();
    if (ImGui::SmallButton("Ellipse")) ajouterConique(1);
    ImGui::SameLine();
    if (ImGui::SmallButton("Parabole")) ajouterConique(2);
    ImGui::SameLine();
    if (ImGui::SmallButton("Hyperbole")) ajouterConique(3);

    Curve* c = activeCurve();
    if (!c || c->type == TypeCourbe::Bezier)
    {
        ImGui::TextDisabled("La courbe active est une Bézier : changez son type (section Courbes).");
        return;
    }

    // degré p
    int degre = c->degre;
    ImGui::SetNextItemWidth(110.f);
    if (ImGui::InputInt("Degré p", &degre))
    {
        c->degre = (std::max)(1, (std::min)(degre, 12));
        if (c->typeNoeuds == TypeNoeuds::Personnalise)
            c->typeNoeuds = TypeNoeuds::Ouvert;
    }
    const int p = degreEffectif(*c);
    if (p < c->degre)
        ImGui::TextDisabled("Seulement %d points : degré utilisé p = %d (il faut p+1 points).", (int)c->points.size(), p);

    // vecteur nodal
    int tn = (int)c->typeNoeuds;
    ImGui::Text("Noeuds :");
    ImGui::SameLine();
    ImGui::RadioButton("uniformes", &tn, (int)TypeNoeuds::Uniforme); ImGui::SameLine();
    ImGui::RadioButton("ouverts", &tn, (int)TypeNoeuds::Ouvert); ImGui::SameLine();
    ImGui::RadioButton("saisis", &tn, (int)TypeNoeuds::Personnalise);
    if (tn != (int)c->typeNoeuds)
    {
        c->typeNoeuds = (TypeNoeuds)tn;
        preparerSpline(*c);
    }
    if (c->typeNoeuds == TypeNoeuds::Ouvert)
        ImGui::TextDisabled("p+1 noeuds égaux aux bouts : la courbe passe par P0 et Pn.");

    // saisie clavier du vecteur nodal (Entrée pour valider)
    static char texte[1024] = "";
    static int idTexte = -1;
    static bool enEdition = false;
    if (!enEdition || idTexte != c->id)
    {
        std::ostringstream os;
        for (size_t k = 0; k < c->noeuds.size(); ++k)
            os << (k ? ", " : "") << c->noeuds[k];
        std::snprintf(texte, sizeof(texte), "%s", os.str().c_str());
        idTexte = c->id;
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool valide = ImGui::InputText("##noeuds", texte, sizeof(texte), ImGuiInputTextFlags_EnterReturnsTrue);
    enEdition = ImGui::IsItemActive();
    if (valide)
    {
        std::vector<float> T;
        std::string s = texte;
        std::replace(s.begin(), s.end(), ',', ' ');
        std::replace(s.begin(), s.end(), ';', ' ');
        std::istringstream is(s);
        float v;
        while (is >> v)
            T.push_back(v);
        std::string erreur;
        if (noeudsValides(T, (int)c->points.size(), p, erreur))
        {
            c->noeuds = T;
            c->typeNoeuds = TypeNoeuds::Personnalise;
            m_erreurNoeuds.clear();
        }
        else
            m_erreurNoeuds = erreur;
    }
    ImGui::TextDisabled("Saisir les %d noeuds puis Entrée (m = n + p + 1).", (int)c->points.size() + p + 1);
    if (!m_erreurNoeuds.empty())
        ImGui::TextColored(ROUGE_TEXTE, "%s", m_erreurNoeuds.c_str());
    if (p >= 1 && (int)c->noeuds.size() == (int)c->points.size() + p + 1)
    {
        float d0, d1;
        domaine(c->noeuds, p, (int)c->points.size(), d0, d1);
        ImGui::Text("Domaine : t dans [t_%d, t_%d] = [%g, %g]", p, (int)c->points.size(), d0, d1);
    }

    // Q3 : interpolation d'un point de contrôle quelconque
    ImGui::SeparatorText("Faire passer la courbe par le point sélectionné");
    if (m_selectedPoint < 0)
        ImGui::TextDisabled("Sélectionnez d'abord un point (mode Édition).");
    else
    {
        if (ImGui::Button("Noeud répété p fois")) interpolerParNoeuds();
        ImGui::SameLine();
        if (ImGui::Button("Point répété p fois")) interpolerParRepetition();
    }

    // Q4 : contrôle local
    ImGui::SeparatorText("Contrôle local (Q4)");
    pastille("Surligner les morceaux recalculés", m_afficherControleLocal);
    ImGui::Text("Dernier recalcul : %d morceau(x) sur %d", m_morceauxRecalcules, m_morceauxTotal);
    ImGui::TextDisabled("P_i n'agit que sur [t_i, t_i+p+1] : au plus p+1 morceaux.");

    if (c->type == TypeCourbe::NURBS)
        ImGui::TextDisabled("Poids w_i : colonne \"Poids w\" du tableau des points.");
}

// ----- Partie 2, Q6 : tests -----
void Application::uiTests()
{
    if (!ImGui::CollapsingHeader("Tests (partie 2, Q6)"))
        return;
    if (ImGui::Button("Lancer les tests"))
        m_tests = lancerTests();
    int ok = 0;
    for (const ResultatTest& r : m_tests)
        ok += r.ok ? 1 : 0;
    if (!m_tests.empty())
        ImGui::Text("%d / %d tests réussis", ok, (int)m_tests.size());
    for (const ResultatTest& r : m_tests)
    {
        ImGui::TextColored(r.ok ? VERT_TEXTE : ROUGE_TEXTE, r.ok ? "OK" : "KO");
        ImGui::SameLine();
        ImGui::TextWrapped("%s", r.nom.c_str());
        ImGui::TextDisabled("     %s", r.detail.c_str());
    }
}
