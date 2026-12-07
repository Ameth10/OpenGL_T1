#include "BSpline.h"
#include "Bezier.h"
#include "Geometrie.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

// =====================================================================
//  Vecteurs nodaux
// =====================================================================

// t_j = j pour j = 0..m, m = n + p + 1
std::vector<float> noeudsUniformes(int nbPoints, int p)
{
    std::vector<float> T(nbPoints + p + 1);
    for (int j = 0; j < (int)T.size(); ++j)
        T[j] = (float)j;
    return T;
}

// 0 répété p+1 fois, puis 1, 2, ..., puis L répété p+1 fois (L = nombre d'intervalles du domaine)
// Avec p+1 noeuds égaux au début, seule N_{0,p} vaut 1 en t_p : la courbe part de P0 (idem à la fin).
std::vector<float> noeudsOuverts(int nbPoints, int p)
{
    const int m = nbPoints + p;          // dernier indice
    const int L = nbPoints - p;          // valeur du dernier noeud
    std::vector<float> T(m + 1);
    for (int j = 0; j <= m; ++j)
    {
        if (j <= p)
            T[j] = 0.f;
        else if (j >= m - p)
            T[j] = (float)L;
        else
            T[j] = (float)(j - p);
    }
    return T;
}

bool noeudsValides(const std::vector<float>& T, int nbPoints, int p, std::string& erreur)
{
    const int attendu = nbPoints + p + 1;
    if ((int)T.size() != attendu)
    {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "Il faut %d noeuds (n + p + 2), il y en a %d.", attendu, (int)T.size());
        erreur = buf;
        return false;
    }
    for (size_t j = 1; j < T.size(); ++j)
        if (T[j] < T[j - 1])
        {
            erreur = "Les noeuds doivent être croissants.";
            return false;
        }
    if (!(T[p] < T[nbPoints]))
    {
        erreur = "Le domaine [t_p, t_{n+1}] est vide.";
        return false;
    }
    erreur.clear();
    return true;
}

void domaine(const std::vector<float>& T, int p, int nbPoints, float& debut, float& fin)
{
    debut = T[p];
    fin = T[nbPoints];       // t_{n+1}, avec n = nbPoints - 1
}

// =====================================================================
//  Q1 : récurrence de Cox-de Boor
// =====================================================================

float coxDeBoor(int i, int p, float t, const std::vector<float>& T)
{
    // degré 0 : fonction "porte" sur l'intervalle [t_i, t_{i+1}[
    if (p == 0)
        return (T[i] <= t && t < T[i + 1]) ? 1.f : 0.f;

    // degré p : combinaison des deux fonctions de degré p-1 ; un dénominateur nul
    // (noeuds répétés) donne un terme nul : c'est la convention 0/0 = 0 du sujet
    float gauche = 0.f, droite = 0.f;
    const float d1 = T[i + p] - T[i];
    if (d1 != 0.f)
        gauche = (t - T[i]) / d1 * coxDeBoor(i, p - 1, t, T);
    const float d2 = T[i + p + 1] - T[i + 1];
    if (d2 != 0.f)
        droite = (T[i + p + 1] - t) / d2 * coxDeBoor(i + 1, p - 1, t, T);
    return gauche + droite;
}

// Sur l'intervalle [t_j, t_{j+1}[, seules N_{j-p,p}, ..., N_{j,p} sont non nulles :
// on ne somme que ces p+1 termes (et non les n+1).
static Point pointSurIntervalle(const std::vector<Point>& P, const std::vector<float>& poids, int p,
                                const std::vector<float>& T, int j, float t)
{
    // les intervalles sont semi-ouverts : on reste à l'intérieur de [t_j, t_{j+1}[
    const float marge = 1e-5f * (T[j + 1] - T[j]);
    if (t > T[j + 1] - marge)
        t = T[j + 1] - marge;
    if (t < T[j])
        t = T[j];

    float x = 0.f, y = 0.f, denominateur = 0.f;
    for (int i = j - p; i <= j; ++i)
    {
        if (i < 0 || i >= (int)P.size())
            continue;
        const float w = poids.empty() ? 1.f : poids[i];   // NURBS : poids w_i, B-spline : w_i = 1
        const float N = coxDeBoor(i, p, t, T);
        x += w * N * P[i].x;
        y += w * N * P[i].y;
        denominateur += w * N;
    }
    if (denominateur == 0.f)
        return P[j];
    // B-spline : le dénominateur vaut 1 (partition de l'unité) ; NURBS : division rationnelle
    return Point{ x / denominateur, y / denominateur };
}

static int intervalleDe(const std::vector<float>& T, int p, int nbPoints, float t)
{
    for (int j = p; j < nbPoints; ++j)
        if (T[j] <= t && t < T[j + 1])
            return j;
    for (int j = nbPoints - 1; j >= p; --j)     // t = fin du domaine : dernier intervalle non vide
        if (T[j] < T[j + 1])
            return j;
    return p;
}

Point pointBSpline(const std::vector<Point>& P, const std::vector<float>& poids, int p,
                   const std::vector<float>& T, float t)
{
    return pointSurIntervalle(P, poids, p, T, intervalleDe(T, p, (int)P.size(), t), t);
}

std::vector<Point> morceauBSpline(const std::vector<Point>& P, const std::vector<float>& poids, int p,
                                  const std::vector<float>& T, int j, int nbPas)
{
    std::vector<Point> morceau;
    if (nbPas < 1)
        nbPas = 1;
    for (int k = 0; k <= nbPas; ++k)
        morceau.push_back(pointSurIntervalle(P, poids, p, T, j,
                                             T[j] + (T[j + 1] - T[j]) * (float)k / nbPas));
    return morceau;
}

static std::vector<int> intervallesNonVides(const std::vector<float>& T, int p, int nbPoints)
{
    std::vector<int> js;
    for (int j = p; j < nbPoints; ++j)
        if (T[j] < T[j + 1])
            js.push_back(j);
    return js;
}

std::vector<Point> courbeBSpline(const std::vector<Point>& P, const std::vector<float>& poids, int p,
                                 const std::vector<float>& T, int nbPas)
{
    CacheSpline cache;   // cache vide : tout est calculé
    return courbeBSplineCache(P, poids, p, T, nbPas, cache);
}

std::vector<Point> courbeBSplineCache(const std::vector<Point>& P, const std::vector<float>& poids, int p,
                                      const std::vector<float>& T, int nbPas, CacheSpline& cache)
{
    const int nb = (int)P.size();
    std::vector<Point> courbe;
    cache.recalcules.clear();
    if (nb < 2 || p < 1 || p >= nb || (int)T.size() != nb + p + 1)
        return courbe;

    const std::vector<int> js = intervallesNonVides(T, p, nb);
    cache.nbMorceaux = (int)js.size();
    if (js.empty())
        return courbe;
    const int pasParMorceau = (std::max)(1, nbPas / (int)js.size());

    // tout recalculer si le degré, les noeuds, le pas ou le nombre de points ont changé
    const bool toutRecalculer = cache.p != p || cache.nbPas != nbPas || cache.noeuds != T
                             || cache.points.size() != P.size() || cache.poids.size() != poids.size()
                             || (int)cache.morceaux.size() != nb;
    std::vector<bool> aRecalculer(nb, toutRecalculer);
    if (!toutRecalculer)
    {
        // sinon : seuls les points (ou poids) modifiés, et leurs p+1 intervalles d'influence
        for (int i = 0; i < nb; ++i)
        {
            const bool change = P[i].x != cache.points[i].x || P[i].y != cache.points[i].y
                             || (!poids.empty() && poids[i] != cache.poids[i]);
            if (change)
                for (int j = i; j <= i + p && j < nb; ++j)
                    aRecalculer[j] = true;   // N_{i,p} est non nulle sur [t_i, t_{i+p+1}]
        }
    }

    cache.morceaux.resize(nb);
    for (int j : js)
        if (aRecalculer[j])
        {
            cache.morceaux[j] = morceauBSpline(P, poids, p, T, j, pasParMorceau);
            cache.recalcules.push_back(j);
        }

    cache.points = P;
    cache.poids = poids;
    cache.noeuds = T;
    cache.p = p;
    cache.nbPas = nbPas;

    for (size_t k = 0; k < js.size(); ++k)
    {
        const std::vector<Point>& m = cache.morceaux[js[k]];
        courbe.insert(courbe.end(), m.begin() + (k == 0 ? 0 : 1), m.end());   // sans doubler les jonctions
    }
    return courbe;
}

// =====================================================================
//  Q3 : interpolation d'un point de contrôle par répétition de noeuds
// =====================================================================
/*
    Si le noeud u = t_{i+1} est répété p fois (t_{i+1} = ... = t_{i+p}), alors en t = u
    toutes les fonctions de base sont nulles sauf N_{i,p}(u) = 1 : la courbe passe par P_i.
    (Autre méthode : répéter p fois le point P_i dans la liste des points de contrôle.)
*/
std::vector<float> noeudsInterpolantPoint(const std::vector<float>& T, int p, int i)
{
    std::vector<float> R = T;
    const int k0 = i + 1;
    const int dernier = (int)R.size() - 2;
    if (k0 < 1 || k0 > dernier)
        return R;
    for (int k = k0 + 1; k <= k0 + p - 1 && k <= dernier; ++k)
        R[k] = R[k0];
    return R;
}

// =====================================================================
//  Q7 : coniques exactes (NURBS de degré 2)
// =====================================================================
/*
    Un arc de conique est une Bézier rationnelle de degré 2 (A, S, B) de poids (1, w, 1) :
        w < 1 : arc d'ellipse,   w = 1 : arc de parabole,   w > 1 : arc d'hyperbole.
    Le cercle complet = 4 quarts de cercle (w = cos 45° = sqrt(2)/2) recollés,
    avec les noeuds doubles 1/4, 1/2, 3/4 : 9 points de contrôle, 12 noeuds.
    Une B-spline polynomiale ne peut PAS représenter un cercle exactement : il faut les poids.
*/
DefinitionNurbs nurbsEllipse(Point c, float rx, float ry)
{
    const float s = std::sqrt(2.f) / 2.f;
    const float ux[9] = { 1, 1, 0, -1, -1, -1, 0, 1, 1 };
    const float uy[9] = { 0, 1, 1, 1, 0, -1, -1, -1, 0 };
    DefinitionNurbs d;
    d.p = 2;
    for (int k = 0; k < 9; ++k)
    {
        d.points.push_back(Point{ c.x + rx * ux[k], c.y + ry * uy[k] });
        d.poids.push_back((k % 2 == 1) ? s : 1.f);
    }
    d.noeuds = { 0, 0, 0, 0.25f, 0.25f, 0.5f, 0.5f, 0.75f, 0.75f, 1, 1, 1 };
    return d;
}

DefinitionNurbs nurbsCercle(Point c, float r)
{
    return nurbsEllipse(c, r, r);
}

DefinitionNurbs nurbsArcConique(Point A, Point S, Point B, float w)
{
    DefinitionNurbs d;
    d.p = 2;
    d.points = { A, S, B };
    d.poids = { 1.f, w, 1.f };
    d.noeuds = { 0, 0, 0, 1, 1, 1 };
    return d;
}

// =====================================================================
//  Q6 : tests (propriétés mathématiques vérifiées numériquement)
// =====================================================================

namespace
{
    float distance(Point a, Point b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

    std::string fmt(const char* f, double v)
    {
        char buf[96];
        std::snprintf(buf, sizeof(buf), f, v);
        return buf;
    }

    std::vector<Point> pointsTest(int nb)
    {
        std::vector<Point> P;
        for (int i = 0; i < nb; ++i)
            P.push_back(Point{ 50.f + 60.f * i, 300.f + ((i % 2) ? -120.f : 80.f) + 7.f * i });
        return P;
    }
}

std::vector<ResultatTest> lancerTests()
{
    std::vector<ResultatTest> R;
    auto ajouter = [&](const std::string& nom, bool ok, const std::string& detail) { R.push_back({ nom, ok, detail }); };

    // 1. partition de l'unité et positivité
    {
        const int nb = 8, p = 3;
        const std::vector<float> T = noeudsUniformes(nb, p);
        float d0, d1;
        domaine(T, p, nb, d0, d1);
        double ecart = 0, minN = 1;
        for (int k = 0; k < 200; ++k)
        {
            const float t = d0 + (d1 - d0) * k / 200.f;
            double s = 0;
            for (int i = 0; i < nb; ++i)
            {
                const float N = coxDeBoor(i, p, t, T);
                s += N;
                minN = (std::min)(minN, (double)N);
            }
            ecart = (std::max)(ecart, std::fabs(s - 1.0));
        }
        ajouter("Partition de l'unité : somme des N_{i,3}(t) = 1", ecart < 1e-4, fmt("écart max %.2e", ecart));
        ajouter("Positivité : N_{i,p}(t) >= 0", minN >= -1e-6, fmt("minimum %.2e", minN));
    }

    // 2. noeuds ouverts : interpolation des extrémités
    {
        const std::vector<Point> P = pointsTest(7);
        const std::vector<float> T = noeudsOuverts(7, 3);
        float d0, d1;
        domaine(T, 3, 7, d0, d1);
        const float e = (std::max)(distance(pointBSpline(P, {}, 3, T, d0), P.front()),
                                   distance(pointBSpline(P, {}, 3, T, d1), P.back()));
        ajouter("Noeuds ouverts : la courbe passe par P0 et Pn", e < 0.05f, fmt("écart %.4f px", e));
    }

    // 3. B-spline de noeuds (0,0,0,0,1,1,1,1) = Bézier cubique
    {
        const std::vector<Point> P = pointsTest(4);
        const std::vector<float> T = noeudsOuverts(4, 3);
        float e = 0;
        for (int k = 0; k <= 50; ++k)
        {
            const float t = k / 50.f;
            e = (std::max)(e, distance(pointBSpline(P, {}, 3, T, t), deCasteljau(P, t)));
        }
        ajouter("B-spline à noeuds (0,0,0,0,1,1,1,1) = Bézier", e < 0.05f, fmt("écart max %.4f px", e));
    }

    // 4. NURBS de poids tous égaux = B-spline
    {
        const std::vector<Point> P = pointsTest(9);
        const std::vector<float> T = noeudsUniformes(9, 3);
        const std::vector<float> w(9, 2.5f);
        float d0, d1, e = 0;
        domaine(T, 3, 9, d0, d1);
        for (int k = 0; k <= 100; ++k)
        {
            const float t = d0 + (d1 - d0) * k / 100.f;
            e = (std::max)(e, distance(pointBSpline(P, w, 3, T, t), pointBSpline(P, {}, 3, T, t)));
        }
        ajouter("NURBS à poids égaux = B-spline", e < 0.05f, fmt("écart max %.4f px", e));
    }

    // 5. cercle NURBS exact
    {
        const Point c{ 400.f, 300.f };
        const DefinitionNurbs d = nurbsCercle(c, 150.f);
        const std::vector<Point> courbe = courbeBSpline(d.points, d.poids, d.p, d.noeuds, 400);
        float e = 0;
        for (const Point& q : courbe)
            e = (std::max)(e, std::fabs(distance(q, c) - 150.f));
        ajouter("Cercle NURBS : distance au centre constante", e < 0.05f, fmt("écart max au rayon %.4f px", e));
    }

    // 6. contrôle local : déplacer P_4 ne change la courbe que sur [t_4, t_8]
    {
        std::vector<Point> P = pointsTest(10);
        const int p = 3;
        const std::vector<float> T = noeudsUniformes(10, p);
        float d0, d1;
        domaine(T, p, 10, d0, d1);
        std::vector<Point> Q = P;
        Q[4].y += 80.f;
        float horsZone = 0, dansZone = 0;
        for (int k = 0; k <= 300; ++k)
        {
            const float t = d0 + (d1 - d0) * k / 300.f;
            const float e = distance(pointBSpline(P, {}, p, T, t), pointBSpline(Q, {}, p, T, t));
            if (t < T[4] || t > T[8])
                horsZone = (std::max)(horsZone, e);
            else
                dansZone = (std::max)(dansZone, e);
        }
        ajouter("Contrôle local : P4 n'agit que sur [t4, t8]", horsZone < 1e-3f && dansZone > 1.f,
                fmt("hors zone %.1e px", horsZone) + fmt(", dans la zone %.1f px", dansZone));
    }

    // 7. interpolation d'un point par un noeud de multiplicité p
    {
        const std::vector<Point> P = pointsTest(8);
        const int p = 3, i = 4;
        const std::vector<float> T = noeudsInterpolantPoint(noeudsOuverts(8, p), p, i);
        const float e = distance(pointBSpline(P, {}, p, T, T[i + 1]), P[i]);
        ajouter("Noeud de multiplicité p : la courbe passe par P4", e < 0.05f, fmt("écart %.4f px", e));
    }

    // 8. interpolation par un point répété p fois
    {
        std::vector<Point> P = pointsTest(9);
        P[4] = P[3];
        P[5] = P[3];
        const std::vector<float> T = noeudsUniformes(9, 3);
        const std::vector<Point> courbe = courbeBSpline(P, {}, 3, T, 2000);
        float e = 1e30f;
        for (const Point& q : courbe)
            e = (std::min)(e, distance(q, P[3]));
        ajouter("Point répété p fois : la courbe passe par ce point", e < 0.5f, fmt("distance mini %.3f px", e));
    }

    // 9. Partie 1 : De Casteljau = formule de Bernstein (triangle de Pascal)
    {
        const std::vector<Point> P = pointsTest(12);
        const std::vector<double> c = lignePascal(11);
        float e = 0;
        for (int k = 0; k <= 100; ++k)
            e = (std::max)(e, distance(deCasteljau(P, k / 100.f), Bernstein(P, c, k / 100.f)));
        ajouter("De Casteljau = formule avec le triangle de Pascal", e < 0.05f, fmt("écart max %.4f px", e));
    }

    // 10. Partie 1 : raccord C2
    {
        const std::vector<Point> A = pointsTest(4);
        std::vector<Point> B = { {0, 0}, {0, 0}, {0, 0}, {700, 250} };
        raccorder(A, B, 2);
        const float e = (std::max)(distance(deriveeFin(A, 1), deriveeDebut(B, 1)),
                                   distance(deriveeFin(A, 2), deriveeDebut(B, 2)));
        ajouter("Raccord C2 : P'(1) = Q'(0) et P''(1) = Q''(0)", e < 0.05f, fmt("écart max %.4f", e));
    }

    // 11. subdivision de De Casteljau
    {
        const std::vector<Point> P = pointsTest(5);
        std::vector<Point> G, D;
        subdiviser(P, 0.3f, G, D);
        float e = 0;
        for (int k = 0; k <= 50; ++k)
        {
            const float s = k / 50.f;
            e = (std::max)(e, distance(deCasteljau(G, s), deCasteljau(P, 0.3f * s)));
            e = (std::max)(e, distance(deCasteljau(D, s), deCasteljau(P, 0.3f + 0.7f * s)));
        }
        ajouter("Subdivision : les deux moitiés redonnent la courbe", e < 0.05f, fmt("écart max %.4f px", e));
    }

    // 12. Q9 : Cyrus-Beck, Sutherland-Hodgman, LCA
    {
        const std::vector<Point> carre = { {0, 0}, {100, 0}, {100, 100}, {0, 100} };
        Point a{ -50, 50 }, b{ 150, 50 };
        const bool vu = cyrusBeck(a, b, carre);
        const float e = distance(a, Point{ 0, 50 }) + distance(b, Point{ 100, 50 });
        ajouter("Cyrus-Beck : segment coupé aux bords de la fenêtre", vu && e < 1e-3f, fmt("écart %.4f", e));

        const std::vector<Point> sujet = { {50, 50}, {150, 50}, {150, 150}, {50, 150} };
        const float aire = std::fabs(aireAlgebrique(sutherlandHodgman(sujet, carre)));
        ajouter("Sutherland-Hodgman : aire du carré découpé = 2500", std::fabs(aire - 2500.f) < 0.5f, fmt("aire %.1f", aire));

        const std::vector<Point> spans = remplissageLCA(carre);
        double longueur = 0;
        for (size_t k = 0; k + 1 < spans.size(); k += 2)
            longueur += spans[k + 1].x - spans[k].x;
        ajouter("Remplissage LCA : surface remplie = 10000", std::fabs(longueur - 10000.0) < 1.0, fmt("surface %.0f", longueur));
    }

    // 13. bonus : Jarvis et intersection de deux Bézier
    {
        const std::vector<Point> nuage = { {0, 0}, {10, 2}, {100, 0}, {50, 40}, {100, 100}, {30, 70}, {0, 100} };
        ajouter("Jarvis : enveloppe d'un nuage (4 sommets attendus)", jarvis(nuage).size() == 4,
                fmt("%.0f sommets", (double)jarvis(nuage).size()));

        const std::vector<Point> A = { {0, 0}, {200, 200} };
        const std::vector<Point> B = { {0, 200}, {200, 0} };
        const std::vector<Point> I = intersectionsBezier(A, B);
        const bool ok = I.size() == 1 && distance(I[0], Point{ 100, 100 }) < 1.f;
        ajouter("Intersection de deux Bézier (attendu (100, 100))", ok,
                I.empty() ? std::string("aucun point") : fmt("%.0f point(s)", (double)I.size()));
    }

    // 14. conique : w = 1 donne une parabole (point milieu = (A + 2S + B) / 4)
    {
        const Point A{ 0, 0 }, S{ 100, 200 }, B{ 200, 0 };
        const DefinitionNurbs d = nurbsArcConique(A, S, B, 1.f);
        const Point m = pointBSpline(d.points, d.poids, 2, d.noeuds, 0.5f);
        const float e = distance(m, Point{ 100, 100 });
        ajouter("Arc de conique w = 1 : parabole (milieu attendu)", e < 0.05f, fmt("écart %.4f px", e));
    }

    return R;
}
