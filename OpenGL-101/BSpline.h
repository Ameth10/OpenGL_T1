#pragma once

// =====================================================================
//  Partie 2 : B-splines (Cox-de Boor) et NURBS (sans OpenGL, sans interface)
// =====================================================================
//
//  Notations : n+1 points de contrôle P0..Pn, degré p,
//  vecteur nodal T = (t0, ..., tm) avec m = n + p + 1 (donc n + p + 2 noeuds).
//  La courbe est définie pour t dans [t_p, t_{m-p}] = [t_p, t_{n+1}]
//  (c'est le "tp <= t <= tn-p" du sujet, où n désigne le dernier indice de noeud).
//
//      B-spline :  C(t) = somme_i N_{i,p}(t) . P_i
//      NURBS    :  C(t) = somme_i w_i N_{i,p}(t) P_i  /  somme_i w_i N_{i,p}(t)

#include <string>
#include <vector>
#include "Point.h"

// ----- Vecteurs nodaux -----

// uniforme : t_j = j  (la courbe ne passe pas par P0 et Pn)
std::vector<float> noeudsUniformes(int nbPoints, int p);

// ouvert (uniforme "clampé") : p+1 noeuds égaux à chaque bout, réguliers au milieu
// -> la courbe interpole les points extrémités P0 et Pn
std::vector<float> noeudsOuverts(int nbPoints, int p);

// vérifie qu'un vecteur saisi au clavier est utilisable (taille n+p+2, croissant, domaine non vide)
bool noeudsValides(const std::vector<float>& T, int nbPoints, int p, std::string& erreur);

// domaine de définition [t_p, t_{n+1}]
void domaine(const std::vector<float>& T, int p, int nbPoints, float& debut, float& fin);

// ----- Q1 : fonctions de base par la récurrence de Cox-de Boor -----

//  N_{i,0}(t) = 1 si t_i <= t < t_{i+1}, 0 sinon
//  N_{i,p}(t) = (t - t_i) / (t_{i+p} - t_i) . N_{i,p-1}(t)
//             + (t_{i+p+1} - t) / (t_{i+p+1} - t_{i+1}) . N_{i+1,p-1}(t)
//  avec la convention 0/0 = 0 (noeuds répétés)
float coxDeBoor(int i, int p, float t, const std::vector<float>& T);

// point de la B-spline (poids vides) ou de la NURBS (poids non vides) au paramètre t
Point pointBSpline(const std::vector<Point>& P, const std::vector<float>& poids, int p,
                   const std::vector<float>& T, float t);

// tracé complet : nbPas segments répartis sur les intervalles nodaux non vides
std::vector<Point> courbeBSpline(const std::vector<Point>& P, const std::vector<float>& poids, int p,
                                 const std::vector<float>& T, int nbPas);

// ----- Q4 bonus : contrôle local, on ne recalcule que les morceaux modifiés -----

// Le point P_i n'intervient que là où N_{i,p} est non nulle, c'est-à-dire sur [t_i, t_{i+p+1}] :
// les intervalles nodaux i, i+1, ..., i+p. Le cache garde chaque morceau de courbe (un par
// intervalle) et l'état qui a servi à le calculer ; seuls les morceaux touchés sont recalculés.
struct CacheSpline
{
    std::vector<Point> points;
    std::vector<float> poids;
    std::vector<float> noeuds;
    int p = -1;
    int nbPas = -1;
    std::vector<std::vector<Point>> morceaux;   // morceaux[j] = tracé sur [t_j, t_{j+1}]
    std::vector<int> recalcules;                // intervalles recalculés lors du dernier appel
    int nbMorceaux = 0;                         // nombre d'intervalles non vides
};

std::vector<Point> courbeBSplineCache(const std::vector<Point>& P, const std::vector<float>& poids, int p,
                                      const std::vector<float>& T, int nbPas, CacheSpline& cache);

// tracé d'un seul intervalle nodal [t_j, t_{j+1}] (sert à surligner les morceaux recalculés)
std::vector<Point> morceauBSpline(const std::vector<Point>& P, const std::vector<float>& poids, int p,
                                  const std::vector<float>& T, int j, int nbPas);

// ----- Q3 : interpolation d'un point de contrôle -----

// rend le noeud t_{i+1} de multiplicité p : alors N_{i,p}(t_{i+1}) = 1 et la courbe passe par P_i
std::vector<float> noeudsInterpolantPoint(const std::vector<float>& T, int p, int i);

// ----- Q7 : coniques exactes en NURBS de degré 2 -----

struct DefinitionNurbs
{
    std::vector<Point> points;
    std::vector<float> poids;
    std::vector<float> noeuds;
    int p = 2;
};

DefinitionNurbs nurbsCercle(Point centre, float rayon);
DefinitionNurbs nurbsEllipse(Point centre, float rx, float ry);
// arc de conique A -> B de sommet de contrôle S et de poids central w :
// w < 1 ellipse, w = 1 parabole, w > 1 hyperbole
DefinitionNurbs nurbsArcConique(Point A, Point S, Point B, float w);

// ----- Q6 : tests -----

struct ResultatTest
{
    std::string nom;
    bool ok;
    std::string detail;
};

std::vector<ResultatTest> lancerTests();
