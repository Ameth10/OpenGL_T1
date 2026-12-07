#include "Bezier.h"

#include <cmath>

// =====================================================================
//  Q2 a) Formule directe avec le triangle de Pascal
// =====================================================================

/*  Triangle de Pascal : C(i, j) = C(i-1, j-1) + C(i-1, j)
        j: 0   1   2   3   4
    i=0:   1
    i=1:   1   1
    i=2:   1   2   1
    i=3:   1   3   3   1
    i=4:   1   4   6   4   1
*/

// Version récursive directe de la relation de Pascal.
// Attention : chaque appel en relance deux, le coût explose quand i grandit
// (c'est ce qui figeait le programme au-delà d'une quinzaine de points).
int PascalTiangle(int i, int j)
{
    if ((j == 0) || (j == i))
        return 1;
    else if (j > i)
        return 0;
    if (j == 1)
        return i;

    if (j > (i + 1) / 2)              // symétrie : C(i, j) = C(i, i-j)
        return PascalTiangle(i, i - j);
    return PascalTiangle(i - 1, j - 1) + PascalTiangle(i - 1, j);
}

// Construit le triangle ligne par ligne avec la même relation, mais une seule fois :
//   ligne[0] = 1, puis pour passer de la ligne i-1 à la ligne i :
//   C(i, j) = C(i-1, j-1) + C(i-1, j)
// On parcourt j de droite à gauche pour réutiliser le même tableau.
// Coût : n*(n+1)/2 additions, au lieu d'un nombre exponentiel d'appels.
// (double plutôt que int : C(n, n/2) dépasse la capacité d'un int à partir de n = 34)
std::vector<double> lignePascal(int n)
{
    std::vector<double> ligne(n + 1, 0.0);
    ligne[0] = 1.0;
    for (int i = 1; i <= n; ++i)
        for (int j = i; j >= 1; --j)
            ligne[j] = ligne[j] + ligne[j - 1];
    return ligne;
}

// Q(t) = somme_{i=0..n} B_{i,n}(t) * P_i
// avec le polynôme de Bernstein B_{i,n}(t) = C(n,i) * t^i * (1-t)^(n-i)
Point Bernstein(const std::vector<Point>& P, const std::vector<double>& coefPascal, float t)
{
    Point Q{ 0.f, 0.f };
    const int n = (int)P.size() - 1;

    for (int i = 0; i <= n; ++i)
    {
        const double B = coefPascal[i] * std::pow(t, i) * std::pow(1.0 - t, n - i);
        Q.x += (float)(B * P[i].x);
        Q.y += (float)(B * P[i].y);
    }
    return Q;
}

// =====================================================================
//  Q2 b) Algorithme de De Casteljau, version itérative
// =====================================================================

// Entrée : les points de contrôle P0..Pn et une valeur de t entre 0 et 1
// Sortie : le point Q(t) de la courbe de Bézier
Point deCasteljau(const std::vector<Point>& P, float t)
{
    const int n = (int)P.size() - 1;

    // Étape 0 : P_i^(0) = P_i (on copie les points de contrôle)
    std::vector<Point> Q = P;

    // Pour j : 1 -> n  (à chaque étape il reste un point de moins)
    for (int j = 1; j <= n; j++)
    {
        // Pour i : 0 -> n-j
        for (int i = 0; i <= n - j; i++)
        {
            // P_i^(j) = (1-t) P_i^(j-1) + t P_{i+1}^(j-1)
            // = le point situé à la fraction t du segment [P_i^(j-1), P_{i+1}^(j-1)]
            Q[i].x = (1 - t) * Q[i].x + t * Q[i + 1].x;
            Q[i].y = (1 - t) * Q[i].y + t * Q[i + 1].y;
        }
    }

    // Sortie : Q(t) = P_0^(n)
    return Q[0];
}

// Tracé : on échantillonne t avec un pas fixe 1/nbPas.
// Les points obtenus sont ensuite reliés 2 à 2 par des segments (GL_LINE_STRIP).
std::vector<Point> courbeCasteljau(const std::vector<Point>& P, int nbPas)
{
    std::vector<Point> courbe;
    courbe.reserve(nbPas + 1);
    for (int k = 0; k <= nbPas; ++k)
        courbe.push_back(deCasteljau(P, (float)k / nbPas));
    return courbe;
}

std::vector<Point> courbePascal(const std::vector<Point>& P, int nbPas)
{
    // les coefficients C(n,i) ne dépendent pas de t : on les calcule une seule fois par courbe
    const std::vector<double> coefPascal = lignePascal((int)P.size() - 1);

    std::vector<Point> courbe;
    courbe.reserve(nbPas + 1);
    for (int k = 0; k <= nbPas; ++k)
        courbe.push_back(Bernstein(P, coefPascal, (float)k / nbPas));
    return courbe;
}

// =====================================================================
//  Q7 : transformations géométriques par matrices 3x3 (coordonnées homogènes)
// =====================================================================
/*
    Un point (x, y) s'écrit en coordonnées homogènes P = (x, y, 1).
    Chaque transformation élémentaire est une matrice 3x3 (détail dans Mat3.cpp) :

    Translation T(tx,ty)   Échelle S(sx,sy)    Rotation R(a)             Cisaillement Sh(shx,shy)
    | 1  0  tx |           | sx 0  0 |         | cos a  -sin a  0 |      | 1    shx  0 |
    | 0  1  ty |           | 0  sy 0 |         | sin a   cos a  0 |      | shy  1    0 |
    | 0  0  1  |           | 0  0  1 |         | 0       0      1 |      | 0    0    1 |

    Toutes les transformations sont accumulées dans UNE matrice globale M :
    chaque nouvelle transformation E est composée à gauche,  M <- E . M
    (P' = E . (M . P) : E s'applique après celles déjà présentes dans M).

    S, R et Sh agissent par rapport à l'ORIGINE. Pour tourner / agrandir / cisailler
    la courbe sur place, on les fait agir autour de son centre C :
        T(C) . E . T(-C)
    lu de droite à gauche : C est amené à l'origine, on applique E, on ramène en C.

    On applique ensuite M aux seuls points de contrôle : une transformation affine
    conserve les barycentres, et chaque point Q(t) de la courbe est un barycentre des P_i,
    donc la courbe recalculée est exactement l'image de l'ancienne par M.

    Remarque : l'axe y de l'écran est dirigé vers le bas, donc un angle positif tourne
    dans le sens des aiguilles d'une montre à l'écran.
*/
Mat3 autourDe(const Mat3& E, Point C)
{
    return Mat3::translation(C.x, C.y) * E * Mat3::translation(-C.x, -C.y);
}

Point barycentre(const std::vector<Point>& P)
{
    Point G{ 0.f, 0.f };
    if (P.empty())
        return G;
    for (const Point& p : P)
    {
        G.x += p.x;
        G.y += p.y;
    }
    G.x /= P.size();
    G.y /= P.size();
    return G;
}

// =====================================================================
//  Q8 : multiplicité d'un point de contrôle
// =====================================================================

int multiplicite(const std::vector<Point>& P, int i, float tolerance)
{
    int k = 0;
    for (const Point& q : P)
    {
        const float dx = q.x - P[i].x;
        const float dy = q.y - P[i].y;
        if (dx * dx + dy * dy <= tolerance * tolerance)
            ++k;
    }
    return k;
}

// =====================================================================
//  Q10 : raccords C0, C1, C2
// =====================================================================
/*
    On raccorde Q (points Q0..Qm, degré m) à la suite de P (points P0..Pn, degré n).
    Les dérivées d'une Bézier aux extrémités ne dépendent que des points voisins :

        P'(1)  = n (Pn - Pn-1)                    Q'(0)  = m (Q1 - Q0)
        P''(1) = n(n-1) (Pn - 2Pn-1 + Pn-2)       Q''(0) = m(m-1) (Q2 - 2Q1 + Q0)

    C0 : même point            Q(0)   = P(1)    =>  Q0 = Pn
    C1 : + même tangente       Q'(0)  = P'(1)   =>  Q1 = Q0 + (n/m) (Pn - Pn-1)
    C2 : + même dérivée 2nde   Q''(0) = P''(1)  =>  Q2 = 2 Q1 - Q0 + n(n-1)/(m(m-1)) (Pn - 2Pn-1 + Pn-2)

    Pour deux cubiques (n = m = 3) :  Q0 = P3,  Q1 = 2 P3 - P2,  Q2 = P1 + 4 (P3 - P2)
    Géométriquement, en C1 : Pn-1, Pn = Q0 et Q1 sont alignés et Pn est le milieu de [Pn-1, Q1].

    Contrôle local : en C2, les 3 premiers points de chaque cubique sont imposés par la précédente,
    il ne reste qu'un point libre (Q3). Modifier un point d'une courbe modifie donc toutes
    les courbes qui la suivent : la modification se propage jusqu'au bout de la chaîne.
*/

Point deriveeDebut(const std::vector<Point>& Q, int ordre)
{
    const int m = (int)Q.size() - 1;
    if (ordre == 1 && m >= 1)
        return Point{ m * (Q[1].x - Q[0].x), m * (Q[1].y - Q[0].y) };
    if (ordre == 2 && m >= 2)
        return Point{ m * (m - 1) * (Q[2].x - 2 * Q[1].x + Q[0].x),
                      m * (m - 1) * (Q[2].y - 2 * Q[1].y + Q[0].y) };
    return Point{ 0.f, 0.f };
}

Point deriveeFin(const std::vector<Point>& P, int ordre)
{
    const int n = (int)P.size() - 1;
    if (ordre == 1 && n >= 1)
        return Point{ n * (P[n].x - P[n - 1].x), n * (P[n].y - P[n - 1].y) };
    if (ordre == 2 && n >= 2)
        return Point{ n * (n - 1) * (P[n].x - 2 * P[n - 1].x + P[n - 2].x),
                      n * (n - 1) * (P[n].y - 2 * P[n - 1].y + P[n - 2].y) };
    return Point{ 0.f, 0.f };
}

bool raccorder(const std::vector<Point>& P, std::vector<Point>& Q, int continuite)
{
    const int n = (int)P.size() - 1;
    const int m = (int)Q.size() - 1;
    if (continuite < 0 || n < continuite || m < continuite || n < 1 || m < 1)
        return false;

    // C0 : Q0 = Pn
    Q[0] = P[n];

    // C1 : Q1 = Q0 + (n/m) (Pn - Pn-1)
    if (continuite >= 1)
    {
        const float r = (float)n / m;
        Q[1] = Point{ Q[0].x + r * (P[n].x - P[n - 1].x),
                      Q[0].y + r * (P[n].y - P[n - 1].y) };
    }

    // C2 : Q2 = 2 Q1 - Q0 + n(n-1)/(m(m-1)) (Pn - 2 Pn-1 + Pn-2)
    if (continuite >= 2)
    {
        const float r = (float)(n * (n - 1)) / (m * (m - 1));
        Q[2] = Point{ 2 * Q[1].x - Q[0].x + r * (P[n].x - 2 * P[n - 1].x + P[n - 2].x),
                      2 * Q[1].y - Q[0].y + r * (P[n].y - 2 * P[n - 1].y + P[n - 2].y) };
    }
    return true;
}

// =====================================================================
//  Subdivision de De Casteljau
// =====================================================================
/*
    Dans le triangle de De Casteljau calculé pour une valeur t :
        étape 0 :  P0      P1      P2      P3
        étape 1 :  P0(1)   P1(1)   P2(1)
        étape 2 :  P0(2)   P1(2)
        étape 3 :  P0(3) = Q(t)
    - le bord gauche  P0, P0(1), P0(2), P0(3)  donne les points de contrôle de la courbe sur [0, t]
    - le bord droit   P0(3), P1(2), P2(1), P3  donne ceux de la courbe sur [t, 1]
    Les deux moitiés sont des courbes de Bézier de même degré qui, mises bout à bout,
    redonnent exactement la courbe de départ.
*/
void subdiviser(const std::vector<Point>& P, float t, std::vector<Point>& gauche, std::vector<Point>& droite)
{
    const int n = (int)P.size() - 1;
    std::vector<Point> Q = P;
    gauche.assign(n + 1, Point{ 0.f, 0.f });
    droite.assign(n + 1, Point{ 0.f, 0.f });
    gauche[0] = Q[0];
    droite[n] = Q[n];
    for (int j = 1; j <= n; ++j)
    {
        for (int i = 0; i <= n - j; ++i)
        {
            Q[i].x = (1 - t) * Q[i].x + t * Q[i + 1].x;
            Q[i].y = (1 - t) * Q[i].y + t * Q[i + 1].y;
        }
        gauche[j] = Q[0];          // bord gauche du triangle
        droite[n - j] = Q[n - j];  // bord droit du triangle
    }
}
