#include "ApplicationCommun.h"

// =====================================================================
//  Application : gestion des courbes, points, matrice, raccords, splines.
// =====================================================================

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
