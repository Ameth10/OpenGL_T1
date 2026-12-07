#include "Geometrie.h"
#include "Bezier.h"

#include <algorithm>
#include <cmath>

// =====================================================================
//  Outils
// =====================================================================

float produitVectoriel(Point a, Point b, Point c)
{
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

// formule du lacet : A = 1/2 . somme (x_i y_{i+1} - x_{i+1} y_i)
float aireAlgebrique(const std::vector<Point>& poly)
{
    float a = 0.f;
    const int n = (int)poly.size();
    for (int i = 0; i < n; ++i)
    {
        const Point& p = poly[i];
        const Point& q = poly[(i + 1) % n];
        a += p.x * q.y - q.x * p.y;
    }
    return 0.5f * a;
}

bool estConvexe(const std::vector<Point>& poly)
{
    const int n = (int)poly.size();
    if (n < 3)
        return false;
    int signe = 0;
    for (int i = 0; i < n; ++i)
    {
        const float c = produitVectoriel(poly[i], poly[(i + 1) % n], poly[(i + 2) % n]);
        if (std::fabs(c) < 1e-6f)
            continue;                       // trois points alignés : pas de changement de sens
        const int s = (c > 0) ? 1 : -1;
        if (signe == 0)
            signe = s;
        else if (s != signe)
            return false;                   // on tourne une fois à gauche, une fois à droite
    }
    return signe != 0;
}

std::vector<Point> sensPositif(std::vector<Point> poly)
{
    if (aireAlgebrique(poly) < 0)
        std::reverse(poly.begin(), poly.end());
    return poly;
}

// =====================================================================
//  Q9 : Cyrus-Beck (découpage d'un segment par une fenêtre convexe)
// =====================================================================
/*
    Segment paramétré : P(t) = A + t (B - A), t dans [0, 1].
    Pour chaque côté [F_i, F_i+1] de la fenêtre (parcourue dans le sens positif), la normale
    intérieure est n_i = rotation de +90° de (F_i+1 - F_i). Un point P est du bon côté si
        n_i . (P - F_i) >= 0
    En remplaçant P par P(t) :  n_i . (A - F_i) + t . n_i . (B - A) >= 0
        num = n_i . (A - F_i),  den = n_i . (B - A)
        - den = 0 : segment parallèle au côté ; si num < 0 il est entièrement dehors
        - den > 0 : le segment ENTRE par ce côté en t = -num/den  ->  tE = max(tE, t)
        - den < 0 : le segment SORT par ce côté en t = -num/den   ->  tS = min(tS, t)
    Si tE > tS, rien n'est visible ; sinon la partie visible est [P(tE), P(tS)].
*/
bool cyrusBeck(Point& a, Point& b, const std::vector<Point>& fenetreQuelconque)
{
    const std::vector<Point> F = sensPositif(fenetreQuelconque);
    const int n = (int)F.size();
    const Point d{ b.x - a.x, b.y - a.y };
    float tE = 0.f, tS = 1.f;

    for (int i = 0; i < n; ++i)
    {
        const Point& f0 = F[i];
        const Point& f1 = F[(i + 1) % n];
        const Point normale{ -(f1.y - f0.y), f1.x - f0.x };        // normale intérieure
        const float num = normale.x * (a.x - f0.x) + normale.y * (a.y - f0.y);
        const float den = normale.x * d.x + normale.y * d.y;

        if (std::fabs(den) < 1e-9f)
        {
            if (num < 0)
                return false;   // parallèle et à l'extérieur
            continue;
        }
        const float t = -num / den;
        if (den > 0)
            tE = (std::max)(tE, t);     // point d'entrée
        else
            tS = (std::min)(tS, t);     // point de sortie
        if (tE > tS)
            return false;
    }

    const Point a0 = a;
    a = Point{ a0.x + tE * d.x, a0.y + tE * d.y };
    b = Point{ a0.x + tS * d.x, a0.y + tS * d.y };
    return true;
}

// une courbe ouverte est tracée comme une suite de segments : on découpe chaque segment
// avec Cyrus-Beck et on recolle les morceaux visibles consécutifs
std::vector<std::vector<Point>> decouperPolyligne(const std::vector<Point>& ligne,
                                                  const std::vector<Point>& fenetre)
{
    std::vector<std::vector<Point>> morceaux;
    std::vector<Point> courant;
    for (size_t i = 0; i + 1 < ligne.size(); ++i)
    {
        Point a = ligne[i], b = ligne[i + 1];
        if (!cyrusBeck(a, b, fenetre))
        {
            if (courant.size() >= 2)
                morceaux.push_back(courant);
            courant.clear();
            continue;
        }
        const bool continu = !courant.empty()
            && std::fabs(courant.back().x - a.x) < 1e-3f && std::fabs(courant.back().y - a.y) < 1e-3f;
        if (!continu)
        {
            if (courant.size() >= 2)
                morceaux.push_back(courant);
            courant.clear();
            courant.push_back(a);
        }
        courant.push_back(b);
    }
    if (courant.size() >= 2)
        morceaux.push_back(courant);
    return morceaux;
}

// =====================================================================
//  Q9 : Sutherland-Hodgman (découpage d'un polygone par une fenêtre convexe)
// =====================================================================
/*
    On découpe successivement le polygone par chacun des côtés de la fenêtre.
    Pour un côté donné, on parcourt les arêtes [S, P] du polygone courant :
        S dedans, P dedans   -> on garde P
        S dedans, P dehors   -> on garde l'intersection I
        S dehors, P dedans   -> on garde I puis P
        S dehors, P dehors   -> on ne garde rien
    "dedans" = du côté gauche du côté de la fenêtre (produit vectoriel >= 0, fenêtre en sens positif).
*/
static Point intersectionDroites(Point s, Point p, Point f0, Point f1)
{
    // point de [S, P] sur la droite (F0 F1) : S + u (P - S), u = c(S) / (c(S) - c(P))
    const float cs = produitVectoriel(f0, f1, s);
    const float cp = produitVectoriel(f0, f1, p);
    const float u = cs / (cs - cp);
    return Point{ s.x + u * (p.x - s.x), s.y + u * (p.y - s.y) };
}

std::vector<Point> sutherlandHodgman(const std::vector<Point>& sujet, const std::vector<Point>& fenetreQuelconque)
{
    const std::vector<Point> F = sensPositif(fenetreQuelconque);
    std::vector<Point> sortie = sujet;

    for (size_t i = 0; i < F.size() && !sortie.empty(); ++i)
    {
        const Point f0 = F[i];
        const Point f1 = F[(i + 1) % F.size()];
        const std::vector<Point> entree = sortie;
        sortie.clear();

        Point S = entree.back();
        for (const Point& P : entree)
        {
            const bool pDedans = produitVectoriel(f0, f1, P) >= 0;
            const bool sDedans = produitVectoriel(f0, f1, S) >= 0;
            if (pDedans)
            {
                if (!sDedans)
                    sortie.push_back(intersectionDroites(S, P, f0, f1));
                sortie.push_back(P);
            }
            else if (sDedans)
                sortie.push_back(intersectionDroites(S, P, f0, f1));
            S = P;
        }
    }
    return sortie;
}

// =====================================================================
//  Q9 : remplissage par balayage, liste des côtés actifs (LCA)
// =====================================================================
/*
    1. Structure des côtés (SI) : pour chaque côté non horizontal, on garde
         ymin, ymax, x au niveau de ymin, et 1/m = dx/dy (de combien x avance quand y augmente de 1)
       triée par ymin.
    2. On balaie l'écran ligne par ligne (y au centre du pixel). À chaque ligne :
         - on ajoute à la LCA les côtés qui commencent (ymin <= y)
         - on retire ceux qui sont finis (ymax <= y)
         - on trie les x d'intersection et on remplit entre les x pris 2 par 2 (règle pair-impair)
         - pour la ligne suivante : x <- x + 1/m (cohérence entre lignes, pas de recalcul)
*/
std::vector<Point> remplissageLCA(const std::vector<Point>& poly)
{
    struct Cote { float ymin, ymax, x, invPente; };
    std::vector<Cote> SI;
    const int n = (int)poly.size();
    for (int i = 0; i < n; ++i)
    {
        Point a = poly[i], b = poly[(i + 1) % n];
        if (std::fabs(a.y - b.y) < 1e-6f)
            continue;                   // côté horizontal : ignoré
        if (a.y > b.y)
            std::swap(a, b);
        SI.push_back(Cote{ a.y, b.y, a.x, (b.x - a.x) / (b.y - a.y) });
    }
    std::sort(SI.begin(), SI.end(), [](const Cote& c1, const Cote& c2) { return c1.ymin < c2.ymin; });

    std::vector<Point> segments;
    if (SI.empty())
        return segments;

    float yMax = SI[0].ymax;
    for (const Cote& c : SI)
        yMax = (std::max)(yMax, c.ymax);

    std::vector<Cote> LCA;
    size_t prochain = 0;
    for (float y = std::floor(SI[0].ymin) + 0.5f; y < yMax; y += 1.f)
    {
        // entrée des nouveaux côtés (x placé au niveau de la ligne y)
        while (prochain < SI.size() && SI[prochain].ymin <= y)
        {
            Cote c = SI[prochain++];
            c.x += (y - c.ymin) * c.invPente;
            LCA.push_back(c);
        }
        // sortie des côtés terminés
        LCA.erase(std::remove_if(LCA.begin(), LCA.end(), [y](const Cote& c) { return c.ymax <= y; }), LCA.end());

        std::vector<float> xs;
        for (const Cote& c : LCA)
            xs.push_back(c.x);
        std::sort(xs.begin(), xs.end());
        for (size_t k = 0; k + 1 < xs.size(); k += 2)
        {
            segments.push_back(Point{ xs[k], y });
            segments.push_back(Point{ xs[k + 1], y });
        }

        for (Cote& c : LCA)
            c.x += c.invPente;          // ligne suivante
    }
    return segments;
}

// =====================================================================
//  Bonus : enveloppe convexe par la marche de Jarvis
// =====================================================================
/*
    On part du point le plus à gauche (sûrement sur l'enveloppe). À chaque étape, depuis le point
    courant p, on choisit le point q tel que TOUS les autres points soient du même côté de (p q) :
    on teste chaque candidat r avec le produit vectoriel. On s'arrête en revenant au départ.
    Coût : O(n . h) avec h le nombre de sommets de l'enveloppe ("emballage de cadeau").
*/
std::vector<Point> jarvis(const std::vector<Point>& pts)
{
    std::vector<Point> env;
    const int n = (int)pts.size();
    if (n == 0)
        return env;

    int depart = 0;
    for (int i = 1; i < n; ++i)
        if (pts[i].x < pts[depart].x || (pts[i].x == pts[depart].x && pts[i].y < pts[depart].y))
            depart = i;

    auto dist2 = [](Point a, Point b) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y); };
    int p = depart;
    do
    {
        env.push_back(pts[p]);
        int q = (p + 1) % n;
        for (int r = 0; r < n; ++r)
        {
            const float c = produitVectoriel(pts[p], pts[q], pts[r]);
            // r est plus "extérieur" que q, ou aligné mais plus loin
            if (c < 0 || (c == 0 && dist2(pts[p], pts[r]) > dist2(pts[p], pts[q])))
                q = r;
        }
        p = q;
        if ((int)env.size() > n)
            break;                      // sécurité (points confondus)
    } while (p != depart);

    // points confondus : on enlève les doublons consécutifs
    std::vector<Point> propre;
    for (const Point& e : env)
        if (propre.empty() || dist2(propre.back(), e) > 1e-6f)
            propre.push_back(e);
    if (propre.size() > 1 && dist2(propre.front(), propre.back()) < 1e-6f)
        propre.pop_back();
    return propre;
}

// =====================================================================
//  Bonus : intersection de deux polygones convexes (axe séparateur)
// =====================================================================
/*
    Deux convexes sont disjoints si et seulement s'il existe une droite qui les sépare ;
    il suffit de tester les directions perpendiculaires aux côtés des deux polygones :
    on projette les deux polygones sur chaque direction, et si les intervalles obtenus
    ne se recouvrent pas, les polygones ne se coupent pas.
*/
static bool separesSelon(const std::vector<Point>& A, const std::vector<Point>& B, Point axe)
{
    float minA = 1e30f, maxA = -1e30f, minB = 1e30f, maxB = -1e30f;
    for (const Point& p : A) { const float v = p.x * axe.x + p.y * axe.y; minA = (std::min)(minA, v); maxA = (std::max)(maxA, v); }
    for (const Point& p : B) { const float v = p.x * axe.x + p.y * axe.y; minB = (std::min)(minB, v); maxB = (std::max)(maxB, v); }
    return maxA < minB || maxB < minA;
}

bool convexesSeCoupent(const std::vector<Point>& A, const std::vector<Point>& B)
{
    if (A.empty() || B.empty())
        return false;
    for (const std::vector<Point>* poly : { &A, &B })
    {
        const std::vector<Point>& P = *poly;
        const int n = (int)P.size();
        for (int i = 0; i < n; ++i)
        {
            const Point a = P[i], b = P[(i + 1) % n];
            Point axe{ -(b.y - a.y), b.x - a.x };
            if (axe.x == 0 && axe.y == 0)
                continue;
            if (separesSelon(A, B, axe))
                return false;
            // pour un segment (enveloppe de 2 points), on teste aussi sa direction
            if (n == 2 && separesSelon(A, B, Point{ b.x - a.x, b.y - a.y }))
                return false;
        }
    }
    return true;
}

// =====================================================================
//  Bonus : intersection de deux courbes de Bézier par subdivision
// =====================================================================
/*
    Propriété de l'enveloppe convexe : une courbe de Bézier est contenue dans l'enveloppe
    convexe de ses points de contrôle. Donc :
        - si les deux enveloppes sont disjointes, les courbes ne se coupent pas ;
        - sinon on coupe chaque courbe en deux avec De Casteljau (t = 1/2) et on recommence
          sur les 4 couples de moitiés ;
        - quand les deux morceaux sont plus petits qu'un demi-pixel, on a un point d'intersection.
*/
static float taille(const std::vector<Point>& P)
{
    float xmin = 1e30f, xmax = -1e30f, ymin = 1e30f, ymax = -1e30f;
    for (const Point& p : P) { xmin = (std::min)(xmin, p.x); xmax = (std::max)(xmax, p.x); ymin = (std::min)(ymin, p.y); ymax = (std::max)(ymax, p.y); }
    return (std::max)(xmax - xmin, ymax - ymin);
}

static void intersectionsRec(const std::vector<Point>& A, const std::vector<Point>& B, int profondeur,
                             std::vector<Point>& resultats)
{
    if (!convexesSeCoupent(jarvis(A), jarvis(B)))
        return;
    if ((taille(A) < 0.5f && taille(B) < 0.5f) || profondeur > 24)
    {
        const Point p = barycentre(A);
        for (const Point& r : resultats)
            if (std::fabs(r.x - p.x) < 2.f && std::fabs(r.y - p.y) < 2.f)
                return;                 // déjà trouvé
        resultats.push_back(p);
        return;
    }
    std::vector<Point> A1, A2, B1, B2;
    subdiviser(A, 0.5f, A1, A2);
    subdiviser(B, 0.5f, B1, B2);
    intersectionsRec(A1, B1, profondeur + 1, resultats);
    intersectionsRec(A1, B2, profondeur + 1, resultats);
    intersectionsRec(A2, B1, profondeur + 1, resultats);
    intersectionsRec(A2, B2, profondeur + 1, resultats);
}

std::vector<Point> intersectionsBezier(const std::vector<Point>& A, const std::vector<Point>& B)
{
    std::vector<Point> resultats;
    if (A.size() >= 2 && B.size() >= 2)
        intersectionsRec(A, B, 0, resultats);
    return resultats;
}
