#include "ApplicationCommun.h"

// =====================================================================
//  Application : titre de la fenêtre, étiquettes et panneau ImGui.
// =====================================================================

// ---------------------------------------------------------------------
//  Titre de la fenêtre, étiquettes et panneau ImGui
// ---------------------------------------------------------------------

std::string Application::windowTitle() const
{
    char buf[256];
    const char* type = (m_active != m_curves.end()) ? nomType(m_active->type) : "-";
    std::snprintf(buf, sizeof(buf), "Courbes de Bézier, B-splines et NURBS  |  Mode : %s  |  Courbe %d/%d (%s)  |  Pas : 1/%d  |  %s",
        nomMode(m_mode), activeIndex() + 1, (int)m_curves.size(), type, m_nbPas, nomMethode(m_methode));
    return buf;
}

// numéros des points de la courbe active, écrits à côté des points.
// Des points confondus n'ont qu'une étiquette, avec leur multiplicité : "P3 x5"
void Application::drawLabels()
{
    ImDrawList* dl = ImGui::GetBackgroundDrawList();

    // Q6 : rectangle de sélection
    if (m_rectSelect)
    {
        dl->AddRectFilled(ImVec2(m_rectA.x, m_rectA.y), ImVec2(m_rectB.x, m_rectB.y), IM_COL32(40, 160, 60, 40));
        dl->AddRect(ImVec2(m_rectA.x, m_rectA.y), ImVec2(m_rectB.x, m_rectB.y), IM_COL32(40, 160, 60, 200));
    }

    Curve* c = activeCurve();
    if (!m_afficherNumeros || !c || c->points.size() > 80)
        return;
    const std::vector<Point>& P = c->points;
    for (int i = 0; i < (int)P.size(); ++i)
    {
        // on n'étiquette que le premier point d'un groupe de points confondus
        bool dejaVu = false;
        for (int j = 0; j < i && !dejaVu; ++j)
            dejaVu = (std::fabs(P[j].x - P[i].x) <= 0.5f && std::fabs(P[j].y - P[i].y) <= 0.5f);
        if (dejaVu)
            continue;

        // même position que le point affiché (transformé pendant l'aperçu de la matrice)
        const Point affiche = (m_mode == Mode::Transformation) ? m_matrix * P[i] : P[i];
        const int k = multiplicite(P, i);
        char label[48];
        if (k > 1)
            std::snprintf(label, sizeof(label), "P%d x%d", i, k);
        else
            std::snprintf(label, sizeof(label), "P%d", i);
        // NURBS : on affiche le poids quand il n'est pas égal à 1
        if (c->type == TypeCourbe::NURBS && c->poids.size() == P.size() && c->poids[i] != 1.f)
        {
            const std::string base = label;
            std::snprintf(label, sizeof(label), "%s (w=%.2f)", base.c_str(), c->poids[i]);
        }
        dl->AddText(ImVec2(affiche.x + 7.f, affiche.y - 20.f),
                    k > 1 ? IM_COL32(200, 90, 0, 255) : IM_COL32(70, 70, 70, 255), label);
    }
}

void Application::drawUI()
{
    drawLabels();

    // panneau collé au bord droit, sur toute la hauteur, même quand on agrandit la fenêtre
    const float largeurPanneau = 360.f;
    ImGui::SetNextWindowPos(ImVec2((float)m_width - largeurPanneau, 0.f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(largeurPanneau, (float)m_height), ImGuiCond_Always);
    ImGui::Begin("Panneau", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize
                                   | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);

    // ----- Mode -----
    ImGui::SeparatorText("Mode");
    if (ImGui::RadioButton("Ajout (A)", m_mode == Mode::Ajout)) setMode(Mode::Ajout);
    ImGui::SameLine();
    if (ImGui::RadioButton("Édition (E)", m_mode == Mode::Edition)) setMode(Mode::Edition);
    if (ImGui::RadioButton("Transfo (T)", m_mode == Mode::Transformation)) setMode(Mode::Transformation);
    ImGui::SameLine();
    if (ImGui::RadioButton("Fenêtre (W)", m_mode == Mode::Fenetre)) setMode(Mode::Fenetre);
    switch (m_mode)
    {
    case Mode::Ajout: ImGui::TextDisabled("Clic gauche : ajouter un point. Clic droit : déplacer."); break;
    case Mode::Edition: ImGui::TextDisabled("Clic / Shift+clic / rectangle : sélectionner. Suppr."); break;
    case Mode::Transformation: ImGui::TextDisabled("Remplit la matrice M (section Q7)."); break;
    case Mode::Fenetre: ImGui::TextDisabled("Clic gauche : sommet. Clic droit : fermer la fenêtre."); break;
    }

    // ----- Affichage -----
    ImGui::SeparatorText("Affichage");
    pastille("P0, P1, ...", m_afficherNumeros);
    ImGui::SameLine();
    pastille("Polygone", m_afficherPolygone);
    ImGui::SameLine();
    pastille("Points", m_afficherPoints);

    uiCourbes();
    uiPoints();
    uiTrace();
    uiMatrice();
    uiFermetureDecoupage();
    uiRaccords();
    uiBonus();
    uiSpline();
    uiTests();

    ImGui::End();
}

// ----- Q4, Q5 : la liste des courbes -----
void Application::uiCourbes()
{
    if (!ImGui::CollapsingHeader("Courbes (Q4, Q5)", ImGuiTreeNodeFlags_DefaultOpen))
        return;
    if (ImGui::BeginListBox("##courbes", ImVec2(-FLT_MIN, 4.25f * ImGui::GetTextLineHeightWithSpacing())))
    {
        int i = 1;
        for (auto it = m_curves.begin(); it != m_curves.end(); ++it, ++i)
        {
            char label[96];
            std::snprintf(label, sizeof(label), "Courbe %d  -  %s, %d points%s##%d", i, nomType(it->type),
                          (int)it->points.size(), estFermee(*it) ? ", fermée" : "", i);
            if (ImGui::Selectable(label, it == m_active))
                setActive(it);
        }
        if (m_curves.empty())
            ImGui::TextDisabled("Cliquez dans la fenêtre pour créer une courbe.");
        ImGui::EndListBox();
    }
    if (ImGui::Button("Nouvelle (N)")) newCurve(TypeCourbe::Bezier);
    ImGui::SameLine();
    if (ImGui::Button("Supprimer (Ctrl+Suppr)")) deleteActiveCurve();
    if (ImGui::Button("< Précédente")) previousCurve();
    ImGui::SameLine();
    if (ImGui::Button("Suivante (Tab) >")) nextCurve();

    Curve* c = activeCurve();
    if (c)
    {
        int type = (int)c->type;
        ImGui::Text("Type :");
        ImGui::SameLine();
        ImGui::RadioButton("Bézier", &type, (int)TypeCourbe::Bezier); ImGui::SameLine();
        ImGui::RadioButton("B-spline", &type, (int)TypeCourbe::BSpline); ImGui::SameLine();
        ImGui::RadioButton("NURBS", &type, (int)TypeCourbe::NURBS);
        if (type != (int)c->type)
            setType(*c, (TypeCourbe)type);
    }
}

// ----- Q6, Q8 : les points de contrôle -----
void Application::uiPoints()
{
    if (!ImGui::CollapsingHeader("Points de contrôle (Q6, Q8)", ImGuiTreeNodeFlags_DefaultOpen))
        return;
    Curve* c = activeCurve();
    if (!c || c->points.empty())
    {
        ImGui::TextDisabled("La courbe active n'a pas encore de point.");
        return;
    }
    const bool nurbs = (c->type == TypeCourbe::NURBS) && c->poids.size() == c->points.size();
    std::vector<Point>& P = c->points;
    if (c->type == TypeCourbe::Bezier)
        ImGui::Text("%d points, courbe de degré n = %d", (int)P.size(), (int)P.size() - 1);
    else
        ImGui::Text("%d points, degré p = %d", (int)P.size(), degreEffectif(*c));

    // tableau des points : indice, coordonnées, multiplicité (et poids pour une NURBS)
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter
                                | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
    const int imposes = nbPointsImposes(m_active);
    if (ImGui::BeginTable("##points", nurbs ? 5 : 4, flags, ImVec2(-FLT_MIN, 6.5f * ImGui::GetTextLineHeightWithSpacing())))
    {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Point");
        ImGui::TableSetupColumn("x");
        ImGui::TableSetupColumn("y");
        ImGui::TableSetupColumn("Mult.");
        if (nurbs)
            ImGui::TableSetupColumn("Poids w");
        ImGui::TableHeadersRow();
        for (int i = 0; i < (int)P.size(); ++i)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            char label[32];
            std::snprintf(label, sizeof(label), i < imposes ? "P%d (imposé)" : "P%d", i);
            if (ImGui::Selectable(label, isSelected(i), ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap) && i >= imposes)
            {
                if (ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift)
                    toggleSelection(i);
                else
                    selectOnly(i);
            }
            ImGui::TableNextColumn(); ImGui::Text("%.0f", P[i].x);
            ImGui::TableNextColumn(); ImGui::Text("%.0f", P[i].y);
            ImGui::TableNextColumn();
            const int k = multiplicite(P, i);
            if (k > 1)
                ImGui::TextColored(ImVec4(0.8f, 0.35f, 0.f, 1.f), "x%d", k);
            else
                ImGui::TextDisabled("1");
            if (nurbs)
            {
                ImGui::TableNextColumn();
                char id[16];
                std::snprintf(id, sizeof(id), "##w%d", i);
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::DragFloat(id, &c->poids[i], 0.01f, 0.01f, 50.f, "%.2f");
            }
        }
        ImGui::EndTable();
    }

    if (m_selection.size() > 1)
        ImGui::Text("%d points sélectionnés (ils se déplacent ensemble)", (int)m_selection.size());
    if (m_selectedPoint >= 0 && m_selectedPoint < (int)P.size())
    {
        Point& p = P[m_selectedPoint];
        ImGui::Text("P%d", m_selectedPoint);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150.f);
        ImGui::DragFloat2("##coord", &p.x, 1.f, 0.f, 0.f, "%.0f");
        if (ImGui::Button(m_selection.size() > 1 ? "Supprimer la sélection (Suppr)" : "Supprimer (Suppr)"))
            deleteSelectedPoint();
        ImGui::SameLine();
        if (ImGui::Button("Répéter le point (M)")) duplicateSelectedPoint();
    }
    else
        ImGui::TextDisabled("Mode Édition : clic, Shift+clic ou rectangle pour sélectionner.");
}

// ----- Q2, Q3 : méthode, pas, temps -----
void Application::uiTrace()
{
    if (!ImGui::CollapsingHeader("Tracé de Bézier (Q2, Q3)"))
        return;
    int methode = (int)m_methode;
    ImGui::RadioButton("De Casteljau", &methode, (int)Methode::Casteljau); ImGui::SameLine();
    ImGui::RadioButton("Pascal", &methode, (int)Methode::Pascal); ImGui::SameLine();
    ImGui::RadioButton("Les deux (X)", &methode, (int)Methode::LesDeux);
    m_methode = (Methode)methode;

    int pas = m_nbPas;
    if (ImGui::InputInt("Nb de pas (+/-)", &pas, 50, 500))
        setNbPas(pas);
    ImGui::TextDisabled("pas = 1/%d = %.5f (%d segments)", m_nbPas, 1.0 / m_nbPas, m_nbPas);
    ImGui::Text("Par image : Casteljau %.2f ms, Pascal %.2f ms", m_tempsCasteljau, m_tempsPascal);

    if (ImGui::Button("Générer 60 points (G)")) generateRandomCurve(60);
    ImGui::SameLine();
    if (ImGui::Button("Comparer les méthodes")) benchmark();
    if (m_benchNbPoints > 0)
        ImGui::Text("%d points, %d pas : Casteljau %.2f ms, Pascal %.2f ms",
            m_benchNbPoints, m_nbPas, m_benchCasteljau, m_benchPascal);
}

// ----- Q7 : matrice homogène -----
void Application::uiMatrice()
{
    if (!ImGui::CollapsingHeader("Matrice homogène (Q7)"))
        return;
    ImGui::TextWrapped("Souris (mode T) : glisser = translation, clic droit + glisser = rotation, "
                       "molette = échelle, Ctrl + glisser = cisaillement.");
    ImGui::TextWrapped("Ou bien : cliquer une case de M et taper sa valeur.");
    ImGui::Text("P = (x, y, 1)       P' = M . P");

    // les deux premières lignes sont modifiables, la dernière (0 0 1) est imposée
    // par l'écriture homogène d'une transformation affine
    bool caseModifiee = false;
    if (ImGui::BeginTable("##M", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame))
    {
        for (int row = 0; row < 3; ++row)
        {
            ImGui::TableNextRow();
            for (int col = 0; col < 3; ++col)
            {
                ImGui::TableNextColumn();
                if (row < 2)
                {
                    char id[16];
                    std::snprintf(id, sizeof(id), "##m%d%d", row, col);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    caseModifiee |= ImGui::InputFloat(id, &m_matrix(row, col), 0.f, 0.f, "%.3f");
                }
                else
                    ImGui::TextDisabled("%d", col == 2 ? 1 : 0);
            }
        }
        ImGui::EndTable();
    }
    if (caseModifiee)
        setMode(Mode::Transformation);   // pour voir l'aperçu

    Curve* c = activeCurve();
    if (c && m_selectedPoint >= 0 && m_selectedPoint < (int)c->points.size())
    {
        const PointH p = versHomogene(c->points[m_selectedPoint]);
        const PointH q = m_matrix * p;
        ImGui::Text("M . P%d = M . (%.0f, %.0f, %.0f) = (%.0f, %.0f, %.0f)",
            m_selectedPoint, p.x, p.y, p.w, q.x, q.y, q.w);
    }
    if (ImGui::Button("Appliquer aux points")) applyMatrix();
    ImGui::SameLine();
    if (ImGui::Button("Réinitialiser")) resetMatrix();
    ImGui::TextDisabled("En gris clair : la courbe avant transformation.");
}

// ----- Q9 : fermeture, découpage, remplissage -----
void Application::uiFermetureDecoupage()
{
    if (!ImGui::CollapsingHeader("Fermeture, découpage, remplissage (Q9)"))
        return;
    Curve* c = activeCurve();

    ImGui::SeparatorText("Courbe fermée");
    if (c && c->type == TypeCourbe::Bezier)
    {
        ImGui::Text("Fermer la courbe active :");
        if (ImGui::Button("C0##f")) fermerCourbe(0);
        ImGui::SameLine();
        if (ImGui::Button("C1##f")) fermerCourbe(1);
        ImGui::SameLine();
        if (ImGui::Button("C2##f")) fermerCourbe(2);
        ImGui::SameLine();
        if (ImGui::Button("Ouvrir")) ouvrirCourbe();
        if (c->fermeture >= 0)
            ImGui::TextDisabled("Fermée en C%d : Pn = P0, %d point(s) imposé(s) en violet.", c->fermeture, c->fermeture + 1);
        if (!m_messageFermeture.empty())
            ImGui::TextColored(ROUGE_TEXTE, "%s", m_messageFermeture.c_str());
    }
    else if (c)
        ImGui::TextDisabled("Une B-spline / NURBS est fermée si P0 = Pn (ex. le cercle).");
    if (c)
    {
        if (pastille("Remplir (LCA)", c->remplie)) {}
        if (c->remplie && !estFermee(*c))
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(la courbe doit être fermée)");
        }
    }

    ImGui::SeparatorText("Fenêtre de découpage");
    ImGui::TextWrapped("Mode Fenêtre (W) : cliquer les sommets d'un polygone convexe, clic droit pour le fermer.");
    if (ImGui::Button("Mode Fenêtre (W)")) setMode(Mode::Fenetre);
    ImGui::SameLine();
    if (ImGui::Button("Effacer la fenêtre"))
    {
        m_fenetre.clear();
        m_fenetreFermee = false;
    }
    if (!m_fenetre.empty())
    {
        if (!m_fenetreFermee)
            ImGui::TextDisabled("%d sommet(s), fenêtre ouverte.", (int)m_fenetre.size());
        else if (estConvexe(m_fenetre))
            ImGui::TextColored(VERT_TEXTE, "Fenêtre convexe de %d sommets.", (int)m_fenetre.size());
        else
            ImGui::TextColored(ROUGE_TEXTE, "Fenêtre non convexe : Cyrus-Beck et Sutherland-Hodgman demandent un polygone convexe.");
    }
    pastille("Découper", m_decoupage);
    ImGui::SameLine();
    ImGui::TextDisabled("ouvertes : Cyrus-Beck, fermées : Sutherland-Hodgman");
}

// ----- Q10 : raccords -----
void Application::uiRaccords()
{
    if (!ImGui::CollapsingHeader("Raccords C0, C1, C2 (Q10)"))
        return;
    if (m_active == m_curves.end() || m_active->type != TypeCourbe::Bezier)
    {
        ImGui::TextDisabled("Sélectionnez une courbe de Bézier.");
        return;
    }
    Curve& Q = *m_active;

    // 1) prolonger la courbe active par une nouvelle courbe déjà raccordée
    ImGui::Text("Nouvelle courbe à la suite de la courbe %d :", activeIndex() + 1);
    if (ImGui::Button("C0")) newRaccordCurve(0);
    ImGui::SameLine();
    if (ImGui::Button("C1")) newRaccordCurve(1);
    ImGui::SameLine();
    if (ImGui::Button("C2")) newRaccordCurve(2);
    ImGui::SameLine();
    ImGui::TextDisabled("puis cliquer ses points");

    if (Q.fermeture >= 0)
    {
        ImGui::TextDisabled("Courbe fermée : elle n'est pas raccordée à une autre.");
        return;
    }

    // 2) raccorder le début de la courbe active à la fin d'une autre courbe existante
    ImGui::Text("Début de la courbe %d raccordé à la fin de :", activeIndex() + 1);
    char apercu[32] = "aucune";
    if (Q.parent >= 0 && indexOf(Q.parent) >= 0)
        std::snprintf(apercu, sizeof(apercu), "Courbe %d", indexOf(Q.parent) + 1);
    ImGui::SetNextItemWidth(120.f);
    if (ImGui::BeginCombo("##parent", apercu))
    {
        if (ImGui::Selectable("aucune", Q.parent < 0))
        {
            Q.parent = -1;
            Q.raccord = -1;
        }
        int i = 1;
        for (const Curve& autre : m_curves)
        {
            // ni elle-même, ni une courbe qui en dépend déjà (sinon boucle de raccords)
            if (autre.id != Q.id && autre.type == TypeCourbe::Bezier && !creeraitUneBoucle(Q.id, autre.id))
            {
                char label[32];
                std::snprintf(label, sizeof(label), "Courbe %d", i);
                if (ImGui::Selectable(label, Q.parent == autre.id))
                {
                    Q.parent = autre.id;
                    if (Q.raccord < 0)
                        Q.raccord = 0;
                    clearSelection();   // le point sélectionné est peut-être devenu imposé
                }
            }
            ++i;
        }
        ImGui::EndCombo();
    }

    Curve* parent = (Q.parent >= 0) ? findCurve(Q.parent) : nullptr;
    if (parent)
    {
        ImGui::SameLine();
        int r = Q.raccord;
        ImGui::RadioButton("C0##r", &r, 0); ImGui::SameLine();
        ImGui::RadioButton("C1##r", &r, 1); ImGui::SameLine();
        ImGui::RadioButton("C2##r", &r, 2);
        if (r != Q.raccord)
        {
            Q.raccord = r;
            clearSelection();
        }
    }

    if (parent && Q.raccord >= 0)
    {
        const Curve& P = *parent;
        const int besoin = Q.raccord + 1;
        if ((int)Q.points.size() < besoin || (int)P.points.size() < besoin)
            ImGui::TextColored(ROUGE_TEXTE, "Il faut au moins %d points dans chacune des deux courbes.", besoin);
        else
        {
            // vérification numérique à la jonction : P(1) = Q(0), P'(1) = Q'(0), P''(1) = Q''(0)
            ImGui::Text("|P(1) - Q(0)|     = %.3f", distance(P.points.back(), Q.points.front()));
            ImGui::Text("|P'(1) - Q'(0)|   = %.3f", distance(deriveeFin(P.points, 1), deriveeDebut(Q.points, 1)));
            ImGui::Text("|P''(1) - Q''(0)| = %.3f", distance(deriveeFin(P.points, 2), deriveeDebut(Q.points, 2)));
            ImGui::TextDisabled("En violet : les %d point(s) imposé(s) par le raccord.", besoin);
        }
    }
    ImGui::TextWrapped("Contrôle local : déplacer un point (mode E) et regarder quelles courbes changent.");
}

// ----- Bonus partie 1 : enveloppes convexes -----
void Application::uiBonus()
{
    if (!ImGui::CollapsingHeader("Bonus : enveloppes convexes"))
        return;
    Curve* A = activeCurve();
    if (!A)
    {
        ImGui::TextDisabled("Aucune courbe active.");
        return;
    }
    ImGui::Text("Courbe %d avec :", activeIndex() + 1);
    ImGui::SameLine();
    char apercu[32] = "choisir";
    if (m_bonusAutre >= 0 && indexOf(m_bonusAutre) >= 0)
        std::snprintf(apercu, sizeof(apercu), "Courbe %d", indexOf(m_bonusAutre) + 1);
    ImGui::SetNextItemWidth(120.f);
    if (ImGui::BeginCombo("##autre", apercu))
    {
        int i = 1;
        for (const Curve& autre : m_curves)
        {
            if (autre.id != A->id)
            {
                char label[32];
                std::snprintf(label, sizeof(label), "Courbe %d", i);
                if (ImGui::Selectable(label, m_bonusAutre == autre.id))
                    m_bonusAutre = autre.id;
            }
            ++i;
        }
        ImGui::EndCombo();
    }
    pastille("Enveloppes (Jarvis)", m_afficherEnveloppes);
    if (m_afficherEnveloppes && m_bonusAutre >= 0 && findCurve(m_bonusAutre) && m_bonusAutre != A->id)
    {
        if (m_enveloppesSeCoupent)
        {
            ImGui::TextColored(VERT_TEXTE, "Les enveloppes s'intersectent.");
            ImGui::Text("%d point(s) d'intersection des deux courbes (en noir)", (int)m_intersections.size());
            for (size_t k = 0; k < m_intersections.size() && k < 6; ++k)
                ImGui::BulletText("(%.1f, %.1f)", m_intersections[k].x, m_intersections[k].y);
        }
        else
            ImGui::TextDisabled("Enveloppes disjointes : les courbes ne peuvent pas se couper.");
    }
}

// ----- Partie 2 : B-splines et NURBS -----
void Application::uiSpline()
{
    if (!ImGui::CollapsingHeader("B-splines et NURBS (partie 2)"))
        return;

    if (ImGui::Button("Nouvelle B-spline (B)")) newCurve(TypeCourbe::BSpline);
    ImGui::SameLine();
    if (ImGui::Button("Nouvelle NURBS")) newCurve(TypeCourbe::NURBS);

    ImGui::Text("Coniques (Q7) :");
    ImGui::SameLine();
    if (ImGui::SmallButton("Cercle")) ajouterConique(0);
    ImGui::SameLine();
    if (ImGui::SmallButton("Ellipse")) ajouterConique(1);
    ImGui::SameLine();
    if (ImGui::SmallButton("Parabole")) ajouterConique(2);
    ImGui::SameLine();
    if (ImGui::SmallButton("Hyperbole")) ajouterConique(3);

    Curve* c = activeCurve();
    if (!c || c->type == TypeCourbe::Bezier)
    {
        ImGui::TextDisabled("La courbe active est une Bézier : changez son type (section Courbes).");
        return;
    }

    // degré p
    int degre = c->degre;
    ImGui::SetNextItemWidth(110.f);
    if (ImGui::InputInt("Degré p", &degre))
    {
        c->degre = (std::max)(1, (std::min)(degre, 12));
        if (c->typeNoeuds == TypeNoeuds::Personnalise)
            c->typeNoeuds = TypeNoeuds::Ouvert;
    }
    const int p = degreEffectif(*c);
    if (p < c->degre)
        ImGui::TextDisabled("Seulement %d points : degré utilisé p = %d (il faut p+1 points).", (int)c->points.size(), p);

    // vecteur nodal
    int tn = (int)c->typeNoeuds;
    ImGui::Text("Noeuds :");
    ImGui::SameLine();
    ImGui::RadioButton("uniformes", &tn, (int)TypeNoeuds::Uniforme); ImGui::SameLine();
    ImGui::RadioButton("ouverts", &tn, (int)TypeNoeuds::Ouvert); ImGui::SameLine();
    ImGui::RadioButton("saisis", &tn, (int)TypeNoeuds::Personnalise);
    if (tn != (int)c->typeNoeuds)
    {
        c->typeNoeuds = (TypeNoeuds)tn;
        preparerSpline(*c);
    }
    if (c->typeNoeuds == TypeNoeuds::Ouvert)
        ImGui::TextDisabled("p+1 noeuds égaux aux bouts : la courbe passe par P0 et Pn.");

    // saisie clavier du vecteur nodal (Entrée pour valider)
    static char texte[1024] = "";
    static int idTexte = -1;
    static bool enEdition = false;
    if (!enEdition || idTexte != c->id)
    {
        std::ostringstream os;
        for (size_t k = 0; k < c->noeuds.size(); ++k)
            os << (k ? ", " : "") << c->noeuds[k];
        std::snprintf(texte, sizeof(texte), "%s", os.str().c_str());
        idTexte = c->id;
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    const bool valide = ImGui::InputText("##noeuds", texte, sizeof(texte), ImGuiInputTextFlags_EnterReturnsTrue);
    enEdition = ImGui::IsItemActive();
    if (valide)
    {
        std::vector<float> T;
        std::string s = texte;
        std::replace(s.begin(), s.end(), ',', ' ');
        std::replace(s.begin(), s.end(), ';', ' ');
        std::istringstream is(s);
        float v;
        while (is >> v)
            T.push_back(v);
        std::string erreur;
        if (noeudsValides(T, (int)c->points.size(), p, erreur))
        {
            c->noeuds = T;
            c->typeNoeuds = TypeNoeuds::Personnalise;
            m_erreurNoeuds.clear();
        }
        else
            m_erreurNoeuds = erreur;
    }
    ImGui::TextDisabled("Saisir les %d noeuds puis Entrée (m = n + p + 1).", (int)c->points.size() + p + 1);
    if (!m_erreurNoeuds.empty())
        ImGui::TextColored(ROUGE_TEXTE, "%s", m_erreurNoeuds.c_str());
    if (p >= 1 && (int)c->noeuds.size() == (int)c->points.size() + p + 1)
    {
        float d0, d1;
        domaine(c->noeuds, p, (int)c->points.size(), d0, d1);
        ImGui::Text("Domaine : t dans [t_%d, t_%d] = [%g, %g]", p, (int)c->points.size(), d0, d1);
    }

    // Q3 : interpolation d'un point de contrôle quelconque
    ImGui::SeparatorText("Faire passer la courbe par le point sélectionné");
    if (m_selectedPoint < 0)
        ImGui::TextDisabled("Sélectionnez d'abord un point (mode Édition).");
    else
    {
        if (ImGui::Button("Noeud répété p fois")) interpolerParNoeuds();
        ImGui::SameLine();
        if (ImGui::Button("Point répété p fois")) interpolerParRepetition();
    }

    // Q4 : contrôle local
    ImGui::SeparatorText("Contrôle local (Q4)");
    pastille("Surligner les morceaux recalculés", m_afficherControleLocal);
    ImGui::Text("Dernier recalcul : %d morceau(x) sur %d", m_morceauxRecalcules, m_morceauxTotal);
    ImGui::TextDisabled("P_i n'agit que sur [t_i, t_i+p+1] : au plus p+1 morceaux.");

    if (c->type == TypeCourbe::NURBS)
        ImGui::TextDisabled("Poids w_i : colonne \"Poids w\" du tableau des points.");
}

// ----- Partie 2, Q6 : tests -----
void Application::uiTests()
{
    if (!ImGui::CollapsingHeader("Tests (partie 2, Q6)"))
        return;
    if (ImGui::Button("Lancer les tests"))
        m_tests = lancerTests();
    int ok = 0;
    for (const ResultatTest& r : m_tests)
        ok += r.ok ? 1 : 0;
    if (!m_tests.empty())
        ImGui::Text("%d / %d tests réussis", ok, (int)m_tests.size());
    for (const ResultatTest& r : m_tests)
    {
        ImGui::TextColored(r.ok ? VERT_TEXTE : ROUGE_TEXTE, r.ok ? "OK" : "KO");
        ImGui::SameLine();
        ImGui::TextWrapped("%s", r.nom.c_str());
        ImGui::TextDisabled("     %s", r.detail.c_str());
    }
}
