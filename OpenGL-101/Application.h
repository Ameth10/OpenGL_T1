#pragma once

#include <cstdint>
#include <list>
#include <string>
#include <vector>
#include "Point.h"
#include "Curve.h"
#include "Bezier.h"      // Partie 1 : De Casteljau, Pascal, matrices, raccords
#include "Geometrie.h"   // Partie 1 : fenêtrage, remplissage, enveloppes (Q9, bonus)
#include "BSpline.h"     // Partie 2 : Cox-de Boor, NURBS, coniques, tests

#include "../common/GLShader.h"


struct Vertex
{
    vec3 position;
    vec3 color;
};

// Ce que fait le clic de souris dans la zone de dessin
enum class Mode { Ajout, Edition, Transformation, Fenetre };

// Méthode utilisée pour tracer les courbes de Bézier (Q2)
enum class Methode { Casteljau, Pascal, LesDeux };

struct Application
{
    int32_t m_width = 0;
    int32_t m_height = 0;

    GLShader m_basicShader;
    uint32_t m_VBO = 0;
    uint32_t m_VAO = 0;

    // ----- Q4 : nombre illimité de courbes dans une liste chaînée -----
    std::list<Curve> m_curves;
    std::list<Curve>::iterator m_active;   // courbe active (m_curves.end() si aucune)
    int m_nextId = 1;

    Mode m_mode = Mode::Ajout;
    Methode m_methode = Methode::Casteljau;

    // ----- Q3 : nombre de pas (pas = 1 / m_nbPas), modifiable avec + et - -----
    int m_nbPas = 500;

    // ----- Q6 : sélection d'un ou plusieurs points de la courbe active -----
    std::vector<int> m_selection;  // indices sélectionnés
    int m_selectedPoint = -1;      // dernier point cliqué (point "principal")
    bool m_dragging = false;       // bouton gauche maintenu (déplacement / translation)
    bool m_rotating = false;       // bouton droit maintenu en mode transformation
    bool m_shearing = false;       // Ctrl + bouton gauche en mode transformation
    bool m_rectSelect = false;     // sélection par rectangle en cours
    Point m_rectA{ 0.f, 0.f }, m_rectB{ 0.f, 0.f };
    double m_lastX = 0.0, m_lastY = 0.0;

    // ----- Q7 : matrice homogène globale M -----
    Mat3 m_matrix = Mat3::identity();

    // ----- Q9 : fenêtre de découpage (polygone convexe cliqué en mode Fenêtre) -----
    std::vector<Point> m_fenetre;
    bool m_fenetreFermee = false;
    bool m_decoupage = false;
    std::string m_messageFermeture;

    // ----- Bonus partie 1 : enveloppes convexes et intersection -----
    bool m_afficherEnveloppes = false;
    int m_bonusAutre = -1;                 // id de la 2e courbe
    bool m_enveloppesSeCoupent = false;
    std::vector<Point> m_intersections;

    // ----- Partie 2 -----
    bool m_afficherControleLocal = true;
    int m_morceauxRecalcules = 0, m_morceauxTotal = 0;   // dernier recalcul de la courbe active
    int m_idSurligne = -1;                               // courbe dont on surligne les morceaux recalculés
    std::vector<int> m_morceauxSurlignes;
    std::string m_erreurNoeuds;
    std::vector<ResultatTest> m_tests;

    // ----- Q2 : temps de calcul -----
    double m_tempsCasteljau = 0.0, m_tempsPascal = 0.0, m_tempsSpline = 0.0;
    double m_benchCasteljau = -1.0, m_benchPascal = -1.0;
    int m_benchNbPoints = 0;

    // ----- affichage -----
    bool m_afficherNumeros = true;
    bool m_afficherPolygone = true;
    bool m_afficherPoints = true;

    // ce qu'il faut dessiner, construit dans update()
    struct DrawCmd { uint32_t mode; int first; int count; float size; };  // size = épaisseur ou taille de point
    std::vector<DrawCmd> m_drawCmds;
    std::vector<Vertex> m_vertices;   // tous les sommets de l'image, envoyés dans le VBO

    inline void setSize(int w, int h) { m_width = w; m_height = h; }

    bool initialize();
    void deinitialize();
    void update();
    void render();
    void construireTraces();   // ApplicationTraces.cpp : calcule ce qu'il faut dessiner
    vec3 toNDC(const Point& p) const;
    void ajouter(const std::vector<Point>& pts, vec3 couleur, uint32_t primitive, float taille);
    void drawUI();
    void drawLabels();
    std::string windowTitle() const;

    // ----- courbes (Q4, Q5) -----
    Curve* activeCurve();
    int activeIndex() const;
    Curve* findCurve(int id);
    int indexOf(int id) const;
    void setActive(std::list<Curve>::iterator it);
    void setMode(Mode m);
    void newCurve(TypeCourbe type = TypeCourbe::Bezier);
    void deleteActiveCurve();
    void nextCurve();
    void previousCurve();
    void setType(Curve& c, TypeCourbe type);
    void generateRandomCurve(int nbPoints);
    void benchmark();

    // ----- points (Q6, Q8) -----
    int pickInCurve(std::list<Curve>::iterator it, float x, float y, float radius = 10.f);
    bool isSelected(int i) const;
    void selectOnly(int i);
    void toggleSelection(int i);
    void clearSelection();
    void deleteSelectedPoint();
    void duplicateSelectedPoint();
    int nbPointsImposes(std::list<Curve>::iterator it) const;

    // ----- Q3 -----
    void setNbPas(int n);

    // ----- Q7 -----
    Point pivot();
    void composer(const Mat3& E, bool autourDuCentre);   // M <- E . M
    void applyMatrix();
    void resetMatrix();

    // ----- Q9 -----
    bool estFermee(const Curve& c) const;
    void fermerCourbe(int continuite);
    void ouvrirCourbe();
    bool fenetreValide() const;

    // ----- Q10 -----
    bool creeraitUneBoucle(int enfant, int parent);
    void appliquerRaccords();
    void newRaccordCurve(int continuite);

    // ----- Partie 2 -----
    int degreEffectif(const Curve& c) const;
    void preparerSpline(Curve& c);
    void interpolerParNoeuds();
    void interpolerParRepetition();
    void ajouterConique(int genre);   // 0 cercle, 1 ellipse, 2 parabole, 3 hyperbole

    // ----- panneau -----
    void uiCourbes();
    void uiPoints();
    void uiTrace();
    void uiMatrice();
    void uiFermetureDecoupage();
    void uiRaccords();
    void uiBonus();
    void uiSpline();
    void uiTests();

    // ----- entrées (appelées par les callbacks GLFW de OpenGL-101.cpp) -----
    void onMouseButton(int button, int action, int mods, double x, double y);
    void onCursorPos(double x, double y);
    void onScroll(double yoffset);
    void onKey(int key, int action, int mods);
    void onChar(unsigned int codepoint);
};
