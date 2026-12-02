#pragma once

#include <cstdint>
#include <list>
#include <string>
#include <vector>
#include "Point.h"
#include "Curve.h"
#include "Bezier.h"   // les algorithmes mathématiques (De Casteljau, Pascal, matrices)

#include "../common/GLShader.h"


struct Vertex
{
    vec3 position;
    vec3 color;
};

// Ce que fait le clic de souris dans la zone de dessin
enum class Mode { Ajout, Edition, Transformation };

// Méthode utilisée pour tracer les courbes (Q2)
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

    Mode m_mode = Mode::Ajout;
    Methode m_methode = Methode::Casteljau;

    // ----- Q3 : nombre de pas (pas = 1 / m_nbPas), modifiable avec + et - -----
    int m_nbPas = 500;

    // ----- Q6 : point sélectionné dans la courbe active -----
    int m_selectedPoint = -1;
    bool m_dragging = false;       // bouton gauche maintenu en mode édition / transformation
    bool m_rotating = false;       // bouton droit maintenu en mode transformation
    bool m_shearing = false;       // Ctrl + bouton gauche maintenu en mode transformation
    double m_lastX = 0.0, m_lastY = 0.0;

    // ----- Q7 : matrice homogène globale M (remplie à la souris ou en tapant ses cases) -----
    Mat3 m_matrix = Mat3::identity();

    // ----- Q2 : temps de calcul -----
    double m_tempsCasteljau = 0.0; // ms, mesurés à chaque image
    double m_tempsPascal = 0.0;
    double m_benchCasteljau = -1.0; // ms, résultat du bouton "Comparer"
    double m_benchPascal = -1.0;
    int m_benchNbPoints = 0;

    // ce qu'il faut dessiner, construit dans update()
    struct DrawCmd { uint32_t mode; int first; int count; float size; };  // size = épaisseur de trait ou taille de point
    std::vector<DrawCmd> m_drawCmds;

    inline void setSize(int w, int h) { m_width = w; m_height = h; }

    bool initialize();
    void deinitialize();
    void update();
    void render();
    void drawUI();                 // panneau ImGui
    std::string windowTitle() const;

    // gestion des courbes
    Curve* activeCurve();
    int activeIndex() const;
    void setActive(std::list<Curve>::iterator it);
    void setMode(Mode m);
    void newCurve();
    void deleteActiveCurve();
    void nextCurve();
    void previousCurve();
    void generateRandomCurve(int nbPoints);
    void benchmark();

    // gestion des points
    int pickPoint(float x, float y, float radius = 10.f);
    int pickInCurve(std::list<Curve>::iterator it, float x, float y, float radius);
    void pickAnyCurve(float x, float y);

    // Q10 : raccords
    int nbPointsImposes(std::list<Curve>::iterator it) const;
    void appliquerRaccords();
    void newRaccordCurve(int continuite);              // nouvelle courbe raccordée à la courbe active
    Curve* findCurve(int id);
    int indexOf(int id) const;                         // position dans la liste (0..), -1 si absente
    bool creeraitUneBoucle(int enfant, int parent);
    int m_nextId = 1;                                  // prochain identifiant de courbe
    void deleteSelectedPoint();
    void duplicateSelectedPoint();   // Q8
    bool m_afficherNumeros = true;   // numéros P0..Pn (et multiplicité) sur le dessin
    bool m_afficherPolygone = true;  // polygone de contrôle (segments P0P1, P1P2, ...)
    bool m_afficherPoints = true;    // carrés des points de contrôle
    void drawLabels();               // dessine ces numéros par-dessus la scène

    // Q3
    void setNbPas(int n);

    // Q7
    Point pivot();
    void composer(const Mat3& E, bool autourDuCentre);   // M <- E . M
    void applyMatrix();
    void resetMatrix();

    // entrées (appelées par les callbacks GLFW de OpenGL-101.cpp)
    void onMouseButton(int button, int action, int mods, double x, double y);
    void onScroll(double yoffset);
    void onCursorPos(double x, double y);
    void onKey(int key, int action, int mods);
    void onChar(unsigned int codepoint);
};
