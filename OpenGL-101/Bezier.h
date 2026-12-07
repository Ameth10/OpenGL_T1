#pragma once

// =====================================================================
//  Algorithmes mathématiques du projet (sans OpenGL, sans interface)
//  -> c'est ce fichier qu'on présente pour expliquer les algorithmes
// =====================================================================

#include <vector>
#include "Point.h"
#include "Mat3.cpp"

// ----- Q2 a) Formule directe (Bernstein) avec le triangle de Pascal -----

// Coefficient binomial C(i, j) par la relation de Pascal (version récursive, gardée pour référence)
int PascalTiangle(int i, int j);

// Ligne n du triangle de Pascal : { C(n,0), C(n,1), ..., C(n,n) }
std::vector<double> lignePascal(int n);

// Point Q(t) de la courbe de Bézier par la formule directe :
//   Q(t) = somme_{i=0..n} C(n,i) * t^i * (1-t)^(n-i) * P_i
Point Bernstein(const std::vector<Point>& P, const std::vector<double>& coefPascal, float t);

// ----- Q2 b) Algorithme de De Casteljau (version itérative du cours) -----

// Point Q(t) par interpolations linéaires successives :
//   P_i^(0) = P_i
//   P_i^(j) = (1-t) P_i^(j-1) + t P_{i+1}^(j-1)
//   Q(t)    = P_0^(n)
Point deCasteljau(const std::vector<Point>& P, float t);

// Tracé complet : les nbPas+1 points Q(k / nbPas), k = 0..nbPas
std::vector<Point> courbeCasteljau(const std::vector<Point>& P, int nbPas);
std::vector<Point> courbePascal(const std::vector<Point>& P, int nbPas);

// ----- Q7 : transformation géométrique autour d'un pivot C -----

// En coordonnées homogènes, P = (x, y, 1) et P' = M . P (M matrice 3x3, voir Mat3.cpp).
// R, S et Sh agissent autour de l'origine ; pour les faire agir autour d'un point C :
//   T(C) . E . T(-C)   (on amène C à l'origine, on applique E, on ramène en C)
Mat3 autourDe(const Mat3& E, Point C);

// ----- Q8 : multiplicité d'un point de contrôle -----

// Nombre de points de contrôle confondus avec P[i] (lui compris), à moins de "tolerance" pixels.
// Un point répété k fois apparaît k fois dans la somme de Bernstein : son poids total
// est la somme de k polynômes B_{j,n}(t), il attire donc davantage la courbe.
int multiplicite(const std::vector<Point>& P, int i, float tolerance = 0.5f);

// Centre de gravité des points de contrôle (pivot naturel des transformations)
Point barycentre(const std::vector<Point>& P);

// ----- Q10 : raccords C0, C1, C2 entre deux courbes de Bézier -----

// Dérivées aux extrémités (ordre 1 ou 2), à partir des seuls points de contrôle :
//   Q'(0)  = m (Q1 - Q0)                  P'(1)  = n (Pn - Pn-1)
//   Q''(0) = m(m-1) (Q2 - 2Q1 + Q0)       P''(1) = n(n-1) (Pn - 2Pn-1 + Pn-2)
Point deriveeDebut(const std::vector<Point>& Q, int ordre);
Point deriveeFin(const std::vector<Point>& P, int ordre);

// Raccorde la courbe Q (degré m) à la fin de la courbe P (degré n) avec la continuité
// C0, C1 ou C2 en recalculant les premiers points de Q (Q0 ; Q0,Q1 ; Q0,Q1,Q2).
// Renvoie false si une des courbes n'a pas assez de points.
bool raccorder(const std::vector<Point>& P, std::vector<Point>& Q, int continuite);

// ----- Subdivision (sert au découpage Q9 et à l'intersection de deux courbes, bonus) -----

// Coupe la courbe en t avec De Casteljau : les points P_0^(j) (premier de chaque étape) sont les
// points de contrôle de la partie [0, t], les points P_{n-j}^(j) (dernier de chaque étape) ceux de [t, 1].
void subdiviser(const std::vector<Point>& P, float t, std::vector<Point>& gauche, std::vector<Point>& droite);
