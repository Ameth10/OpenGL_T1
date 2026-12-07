#pragma once

// =====================================================================
//  Algorithmes géométriques (sans OpenGL, sans interface)
//  Q9 : fenêtrage (Cyrus-Beck, Sutherland-Hodgman) et remplissage (LCA)
//  Bonus : enveloppe convexe (Jarvis), intersection d'enveloppes,
//          intersection de deux courbes de Bézier par subdivision
// =====================================================================

#include <vector>
#include "Point.h"

// (b - a) ^ (c - a) : > 0 si c est à gauche de la droite orientée a -> b
float produitVectoriel(Point a, Point b, Point c);

// aire algébrique (formule du lacet) : > 0 pour un polygone orienté dans le sens positif
float aireAlgebrique(const std::vector<Point>& poly);

// le polygone est-il convexe ? (tous les produits vectoriels de même signe)
bool estConvexe(const std::vector<Point>& poly);

// renvoie le polygone parcouru dans le sens positif (aire > 0)
std::vector<Point> sensPositif(std::vector<Point> poly);

// ----- Q9 : découpage par une fenêtre convexe -----

// Cyrus-Beck : découpe le segment [a, b] par la fenêtre. Renvoie false si rien n'est visible.
bool cyrusBeck(Point& a, Point& b, const std::vector<Point>& fenetre);

// découpe une ligne polygonale ouverte (une courbe tracée) : renvoie les morceaux visibles
std::vector<std::vector<Point>> decouperPolyligne(const std::vector<Point>& ligne,
                                                  const std::vector<Point>& fenetre);

// Sutherland-Hodgman : découpe un polygone fermé (une courbe fermée tracée) par la fenêtre
std::vector<Point> sutherlandHodgman(const std::vector<Point>& sujet, const std::vector<Point>& fenetre);

// ----- Q9 : remplissage par balayage avec la liste des côtés actifs (LCA) -----

// renvoie les segments horizontaux à tracer pour remplir le polygone (règle pair-impair)
std::vector<Point> remplissageLCA(const std::vector<Point>& poly);   // points pris 2 par 2

// ----- Bonus -----

// marche de Jarvis : enveloppe convexe d'un nuage de points
std::vector<Point> jarvis(const std::vector<Point>& pts);

// deux polygones convexes s'intersectent-ils ? (théorème de l'axe séparateur)
bool convexesSeCoupent(const std::vector<Point>& A, const std::vector<Point>& B);

// points d'intersection de deux courbes de Bézier (subdivision de De Casteljau + enveloppes)
std::vector<Point> intersectionsBezier(const std::vector<Point>& A, const std::vector<Point>& B);
