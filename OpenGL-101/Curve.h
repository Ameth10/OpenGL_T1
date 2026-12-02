#pragma once

#include <vector>
#include "Point.h"

// Une courbe de Bézier = sa liste de points de contrôle P0..Pn.
// Les courbes sont rangées dans une liste chaînée (std::list<Curve>) dans Application (Q4).
struct Curve
{
    std::vector<Point> points;

    int id = 0;          // identifiant unique (sert à désigner la courbe à laquelle on se raccorde)

    // Q10 : le début de cette courbe est raccordé à la fin de la courbe "parent"
    // avec la continuité "raccord" (0 = C0, 1 = C1, 2 = C2).
    // Les raccord+1 premiers points sont alors imposés (calculés à partir du parent).
    int parent = -1;     // id de la courbe parent, -1 = aucun raccord
    int raccord = -1;

    // réservé pour la suite (Q9 : courbes fermées, remplissage)
    bool closed = false;
    bool filled = false;
};
