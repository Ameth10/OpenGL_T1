#include "ApplicationCommun.h"

// =====================================================================
//  Application : calcul de tout ce qu'il faut dessiner (courbes, polygones,
//  points, découpage, remplissage, enveloppes). Chaque tracé est rangé
//  avec ajouter() ; l'envoi à OpenGL se fait dans Application::update().
// =====================================================================

void Application::construireTraces()
{
    for (Curve& c : m_curves)
        if (c.type != TypeCourbe::Bezier)
            preparerSpline(c);          // poids et vecteur nodal à la bonne taille
    appliquerRaccords();                // Q9 / Q10 : points imposés par les raccords et fermetures

    const bool decouper = m_decoupage && fenetreValide();

    // ----- 1. calcul des tracés de toutes les courbes -----
    struct Trace
    {
        std::list<Curve>::iterator it;
        std::vector<Point> P;        // points affichés (transformés pendant l'aperçu de M)
        std::vector<Point> courbe;   // tracé principal
        std::vector<Point> courbe2;  // 2e tracé (Pascal en mode "les deux")
        std::vector<Point> avant;    // tracé avant transformation (aperçu)
        bool ferme = false;
    };
    std::vector<Trace> traces;
    double tC = 0.0, tP = 0.0, tS = 0.0;

    for (auto it = m_curves.begin(); it != m_curves.end(); ++it)
    {
        Trace tr;
        tr.it = it;
        tr.P = it->points;
        const bool active = (it == m_active);
        const bool apercu = active && m_mode == Mode::Transformation;
        if (apercu)
            for (Point& p : tr.P)
                p = m_matrix * p;    // Q7 : P' = M . P

        if (it->type == TypeCourbe::Bezier)
        {
            if (tr.P.size() >= 2)
            {
                if (apercu)
                    tr.avant = courbeCasteljau(it->points, m_nbPas);
                if (m_methode != Methode::Pascal)
                {
                    auto debut = std::chrono::steady_clock::now();
                    tr.courbe = courbeCasteljau(tr.P, m_nbPas);
                    tC += millisecondes(debut);
                }
                if (m_methode != Methode::Casteljau)
                {
                    auto debut = std::chrono::steady_clock::now();
                    std::vector<Point> c = courbePascal(tr.P, m_nbPas);
                    tP += millisecondes(debut);
                    if (tr.courbe.empty())
                        tr.courbe = c;
                    else
                        tr.courbe2 = c;
                }
            }
        }
        else
        {
            const int p = degreEffectif(*it);
            static const std::vector<float> sansPoids;
            const std::vector<float>& w = (it->type == TypeCourbe::NURBS) ? it->poids : sansPoids;
            if (p >= 1 && tr.P.size() >= 2)
            {
                auto debut = std::chrono::steady_clock::now();
                if (apercu)
                {
                    tr.avant = courbeBSpline(it->points, w, p, it->noeuds, m_nbPas);
                    tr.courbe = courbeBSpline(tr.P, w, p, it->noeuds, m_nbPas);
                }
                else
                {
                    // Partie 2, bonus : seuls les morceaux touchés par une modification sont recalculés
                    tr.courbe = courbeBSplineCache(tr.P, w, p, it->noeuds, m_nbPas, it->cache);
                    const int nbRecalcules = (int)it->cache.recalcules.size();
                    if (active && nbRecalcules > 0)
                    {
                        m_morceauxRecalcules = nbRecalcules;
                        m_morceauxTotal = it->cache.nbMorceaux;
                        // on garde en mémoire les morceaux recalculés lors d'une modification locale
                        if (nbRecalcules < it->cache.nbMorceaux)
                        {
                            m_idSurligne = it->id;
                            m_morceauxSurlignes = it->cache.recalcules;
                        }
                        else if (m_idSurligne == it->id)
                            m_morceauxSurlignes.clear();
                    }
                }
                tS += millisecondes(debut);
            }
        }
        tr.ferme = estFermee(*it);
        traces.push_back(tr);
    }
    m_tempsCasteljau = tC;
    m_tempsPascal = tP;
    m_tempsSpline = tS;

    // ----- 2. remplissages (Q9), dessinés en premier, sous les courbes -----
    for (const Trace& tr : traces)
    {
        if (!tr.it->remplie || !tr.ferme || tr.courbe.size() < 3)
            continue;
        std::vector<Point> poly = tr.courbe;
        if (decouper)
            poly = sutherlandHodgman(poly, m_fenetre);
        ajouter(remplissageLCA(poly), tr.it == m_active ? REMPLI_ACTIF : REMPLI, GL_LINES, 1.f);
    }

    // ----- 3. fenêtre de découpage (Q9) -----
    if (!m_fenetre.empty())
    {
        std::vector<Point> contour = m_fenetre;
        if (m_fenetreFermee)
            contour.push_back(m_fenetre.front());
        ajouter(contour, FENETRE, GL_LINE_STRIP, 2.f);
        ajouter(m_fenetre, FENETRE, GL_POINTS, 7.f);
    }

    // ----- 4. polygones, courbes et points -----
    for (const Trace& tr : traces)
    {
        const bool active = (tr.it == m_active);
        const Curve& c = *tr.it;

        // aperçu de la matrice : position avant transformation en gris clair
        if (!tr.avant.empty())
        {
            if (m_afficherPolygone)
                ajouter(c.points, GRIS_CLAIR, GL_LINE_STRIP, 1.f);
            ajouter(tr.avant, GRIS_CLAIR, GL_LINE_STRIP, 2.f);
        }

        // Q1 : polygone de contrôle
        if (m_afficherPolygone)
            ajouter(tr.P, active ? GRIS_POLYGONE : GRIS_CLAIR, GL_LINE_STRIP, 1.f);

        // Q2 : la courbe, reliée 2 à 2 par des segments
        vec3 couleur = GRIS_INACTIF;
        if (active)
            couleur = (c.type == TypeCourbe::BSpline) ? TURQUOISE : (c.type == TypeCourbe::NURBS) ? MAGENTA : ORANGE_CAST;
        if (active && c.type == TypeCourbe::Bezier && m_methode == Methode::Pascal)
            couleur = BLEU_PASCAL;
        const bool lesDeux = !tr.courbe2.empty();

        if (decouper && tr.courbe.size() >= 2)
        {
            // Q9 : partie hors de la fenêtre en gris clair, partie visible en couleur
            ajouter(tr.courbe, GRIS_CLAIR, GL_LINE_STRIP, 1.f);
            if (tr.ferme)
            {
                const std::vector<Point> visible = sutherlandHodgman(tr.courbe, m_fenetre);   // polygone
                if (visible.size() >= 2)
                    ajouter(visible, couleur, GL_LINE_LOOP, 2.5f);
            }
            else
                for (const std::vector<Point>& morceau : decouperPolyligne(tr.courbe, m_fenetre))   // Cyrus-Beck
                    ajouter(morceau, couleur, GL_LINE_STRIP, 2.5f);
        }
        else
        {
            ajouter(tr.courbe, couleur, GL_LINE_STRIP, lesDeux ? 4.f : 2.f);
            if (lesDeux)   // trait épais orange (Casteljau) dessous, trait fin bleu (Pascal) dessus
                ajouter(tr.courbe2, active ? BLEU_PASCAL : GRIS_INACTIF, GL_LINE_STRIP, 1.5f);
        }

        // Partie 2, Q4 : morceaux recalculés lors du dernier déplacement (contrôle local)
        if (active && m_afficherControleLocal && c.type != TypeCourbe::Bezier && m_idSurligne == c.id
            && !tr.avant.size())
        {
            const int p = degreEffectif(c);
            static const std::vector<float> sansPoids;
            const std::vector<float>& w = (c.type == TypeCourbe::NURBS) ? c.poids : sansPoids;
            for (int j : m_morceauxSurlignes)
                if (j + 1 < (int)c.noeuds.size() && c.noeuds[j] < c.noeuds[j + 1])
                    ajouter(morceauBSpline(tr.P, w, p, c.noeuds, j, 40), VERT_LOCAL, GL_LINE_STRIP, 5.f);
        }

        // points de contrôle (imposés par un raccord ou une fermeture : en violet)
        if (m_afficherPoints)
        {
            const int imposes = (std::min)(nbPointsImposes(tr.it), (int)tr.P.size());
            std::vector<Point> libres(tr.P.begin() + imposes, tr.P.end());
            std::vector<Point> fixes(tr.P.begin(), tr.P.begin() + imposes);
            ajouter(libres, active ? ROUGE_POINTS : GRIS_INACTIF, GL_POINTS, active ? 8.f : 6.f);
            ajouter(fixes, active ? VIOLET_IMPOSE : GRIS_INACTIF, GL_POINTS, active ? 8.f : 6.f);
        }

        // Q6 : points sélectionnés
        if (active)
        {
            std::vector<Point> sel;
            for (int i : m_selection)
                if (i >= 0 && i < (int)tr.P.size())
                    sel.push_back(tr.P[i]);
            ajouter(sel, VERT_SELECT, GL_POINTS, 12.f);
        }
    }

    // ----- 5. bonus : enveloppes convexes des deux courbes et intersections -----
    m_intersections.clear();
    m_enveloppesSeCoupent = false;
    Curve* A = activeCurve();
    Curve* B = (m_bonusAutre >= 0) ? findCurve(m_bonusAutre) : nullptr;
    if (m_afficherEnveloppes && A && B && A != B && !A->points.empty() && !B->points.empty())
    {
        const std::vector<Point> eA = jarvis(A->points);
        const std::vector<Point> eB = jarvis(B->points);
        std::vector<Point> boucleA = eA, boucleB = eB;
        boucleA.push_back(eA.front());
        boucleB.push_back(eB.front());
        ajouter(boucleA, ENVELOPPE_A, GL_LINE_STRIP, 2.f);
        ajouter(boucleB, ENVELOPPE_B, GL_LINE_STRIP, 2.f);
        m_enveloppesSeCoupent = convexesSeCoupent(eA, eB);
        if (m_enveloppesSeCoupent && A->type == TypeCourbe::Bezier && B->type == TypeCourbe::Bezier)
            m_intersections = intersectionsBezier(A->points, B->points);
        ajouter(m_intersections, NOIR, GL_POINTS, 11.f);
    }
}
