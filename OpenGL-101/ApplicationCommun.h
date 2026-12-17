#pragma once

// Éléments partagés par les fichiers Application*.cpp :
// includes, couleurs des tracés et petites fonctions utilitaires.

#define GLEW_STATIC 1
#include "GL/glew.h"
// ici w dans wglew est pour Windows
#include "GL/wglew.h"
#include <GLFW/glfw3.h>
#include "imgui.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>   // offsetof
#include <cstdio>
#include <iterator>
#include <random>
#include <sstream>
#include "Application.h"

namespace
{
    // couleurs
    const vec3 GRIS_CLAIR   { 0.80f, 0.80f, 0.80f };  // polygone avant transformation, parties découpées
    const vec3 GRIS_INACTIF { 0.62f, 0.62f, 0.62f };  // courbes non actives
    const vec3 GRIS_POLYGONE{ 0.35f, 0.35f, 0.35f };  // polygone de contrôle actif
    const vec3 ROUGE_POINTS { 0.85f, 0.20f, 0.20f };  // points de contrôle actifs
    const vec3 VERT_SELECT  { 0.10f, 0.65f, 0.20f };  // points sélectionnés
    const vec3 ORANGE_CAST  { 0.95f, 0.45f, 0.05f };  // Bézier, De Casteljau
    const vec3 BLEU_PASCAL  { 0.15f, 0.35f, 0.95f };  // Bézier, Pascal / Bernstein
    const vec3 VIOLET_IMPOSE{ 0.55f, 0.25f, 0.85f };  // points imposés (raccord, fermeture)
    const vec3 TURQUOISE    { 0.00f, 0.55f, 0.55f };  // B-spline
    const vec3 MAGENTA      { 0.80f, 0.10f, 0.55f };  // NURBS
    const vec3 VERT_LOCAL   { 0.20f, 0.80f, 0.30f };  // morceaux recalculés (contrôle local)
    const vec3 FENETRE      { 0.10f, 0.50f, 0.45f };  // fenêtre de découpage
    const vec3 REMPLI_ACTIF { 1.00f, 0.85f, 0.65f };  // remplissage de la courbe active
    const vec3 REMPLI       { 0.88f, 0.88f, 0.88f };  // remplissage des autres courbes
    const vec3 ENVELOPPE_A  { 0.95f, 0.65f, 0.35f };
    const vec3 ENVELOPPE_B  { 0.45f, 0.60f, 0.95f };
    const vec3 NOIR         { 0.05f, 0.05f, 0.05f };

    double millisecondes(std::chrono::steady_clock::time_point debut)
    {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - debut).count();
    }

    const char* nomMode(Mode m)
    {
        switch (m)
        {
        case Mode::Ajout: return "Ajout";
        case Mode::Edition: return "Édition";
        case Mode::Transformation: return "Transformation";
        default: return "Fenêtre";
        }
    }

    const char* nomMethode(Methode m)
    {
        switch (m)
        {
        case Methode::Casteljau: return "De Casteljau";
        case Methode::Pascal: return "Pascal";
        default: return "Les deux";
        }
    }

    const char* nomType(TypeCourbe t)
    {
        switch (t)
        {
        case TypeCourbe::Bezier: return "Bézier";
        case TypeCourbe::BSpline: return "B-spline";
        default: return "NURBS";
        }
    }

    // pastille : bouton arrondi bleu (actif) ou gris (inactif)
    bool pastille(const char* label, bool& actif)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, actif ? ImVec4(0.26f, 0.59f, 0.98f, 1.f) : ImVec4(0.80f, 0.80f, 0.80f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, actif ? ImVec4(0.36f, 0.66f, 1.f, 1.f) : ImVec4(0.72f, 0.72f, 0.72f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_Text, actif ? ImVec4(1.f, 1.f, 1.f, 1.f) : ImVec4(0.30f, 0.30f, 0.30f, 1.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.f);
        const bool clic = ImGui::Button(label);
        if (clic)
            actif = !actif;
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        return clic;
    }

    float distance(Point a, Point b)
    {
        return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
    }

    const ImVec4 ROUGE_TEXTE(0.80f, 0.20f, 0.20f, 1.f);
    const ImVec4 VERT_TEXTE(0.10f, 0.55f, 0.20f, 1.f);
}
