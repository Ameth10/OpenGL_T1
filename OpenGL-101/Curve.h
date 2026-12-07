#pragma once

#include <vector>
#include "Point.h"
#include "BSpline.h"

enum class TypeCourbe { Bezier, BSpline, NURBS };
enum class TypeNoeuds { Uniforme, Ouvert, Personnalise };

// Une courbe = sa liste de points de contrôle P0..Pn et la façon de la tracer.
// Les courbes sont rangées dans une liste chaînée (std::list<Curve>) dans Application (Q4).
struct Curve
{
    std::vector<Point> points;
    int id = 0;                       // identifiant unique
    TypeCourbe type = TypeCourbe::Bezier;

    // ----- Partie 1, Q10 : raccord du début de cette courbe à la fin de la courbe "parent" -----
    int parent = -1;                  // id de la courbe parent, -1 = aucun raccord
    int raccord = -1;                 // 0 = C0, 1 = C1, 2 = C2

    // ----- Partie 1, Q9 : courbe fermée (Pn = P0), éventuellement sans point anguleux -----
    int fermeture = -1;               // -1 = ouverte, 0 / 1 / 2 = fermée en C0 / C1 / C2
    bool remplie = false;             // remplissage (LCA) si la courbe est fermée

    // ----- Partie 2 : B-spline / NURBS -----
    int degre = 3;                    // degré p demandé
    TypeNoeuds typeNoeuds = TypeNoeuds::Ouvert;
    std::vector<float> noeuds;        // vecteur nodal t0..tm
    std::vector<float> poids;         // poids w_i (NURBS)
    CacheSpline cache;                // morceaux déjà calculés (contrôle local, bonus)
};
