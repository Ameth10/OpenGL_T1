#include "ApplicationCommun.h"

// =====================================================================
//  Application : entrées souris et clavier.
// =====================================================================

// ---------------------------------------------------------------------
//  Entrées souris / clavier
// ---------------------------------------------------------------------

void Application::onMouseButton(int button, int action, int mods, double x, double y)
{
    const Point souris{ (float)x, (float)y };

    if (action == GLFW_RELEASE)
    {
        // Q6 : fin de la sélection par rectangle
        if (m_rectSelect && activeCurve())
        {
            const float x0 = (std::min)(m_rectA.x, m_rectB.x), x1 = (std::max)(m_rectA.x, m_rectB.x);
            const float y0 = (std::min)(m_rectA.y, m_rectB.y), y1 = (std::max)(m_rectA.y, m_rectB.y);
            const std::vector<Point>& P = m_active->points;
            for (int i = nbPointsImposes(m_active); i < (int)P.size(); ++i)
                if (P[i].x >= x0 && P[i].x <= x1 && P[i].y >= y0 && P[i].y <= y1 && !isSelected(i))
                {
                    m_selection.push_back(i);
                    m_selectedPoint = i;
                }
        }
        m_rectSelect = false;
        m_dragging = m_rotating = m_shearing = false;
        return;
    }
    m_lastX = x;
    m_lastY = y;
    const bool shift = (mods & GLFW_MOD_SHIFT) != 0;

    // cherche un point sous la souris : d'abord dans la courbe active, puis dans les autres
    auto chercherPoint = [&](std::list<Curve>::iterator& trouve) {
        int i = pickInCurve(m_active, souris.x, souris.y);
        trouve = m_active;
        if (i == -1)
            for (auto it = m_curves.begin(); it != m_curves.end() && i == -1; ++it)
            {
                i = pickInCurve(it, souris.x, souris.y);
                trouve = it;
            }
        return i;
    };

    switch (m_mode)
    {
    case Mode::Ajout:
        if (button == GLFW_MOUSE_BUTTON_LEFT)
        {
            if (!activeCurve())
                newCurve();
            std::vector<Point>& P = m_active->points;
            // courbe fermée : le nouveau point s'insère avant le point de fermeture Pn = P0
            if (m_active->type == TypeCourbe::Bezier && m_active->fermeture >= 0 && !P.empty())
            {
                P.insert(P.end() - 1, souris);
                selectOnly((int)P.size() - 2);
            }
            else
            {
                P.push_back(souris);
                if (m_active->type == TypeCourbe::NURBS)
                    m_active->poids.push_back(1.f);
                selectOnly((int)P.size() - 1);
            }
        }
        else if (button == GLFW_MOUSE_BUTTON_RIGHT)   // raccourci : déplacer sans changer de mode
        {
            std::list<Curve>::iterator trouve;
            const int i = chercherPoint(trouve);
            if (i != -1)
            {
                if (trouve != m_active)
                    setActive(trouve);
                selectOnly(i);
                m_dragging = true;
            }
        }
        break;

    case Mode::Edition:
    {
        // Q6 : clic = sélectionner, Shift + clic = ajouter / retirer, glisser dans le vide = rectangle
        std::list<Curve>::iterator trouve;
        const int i = chercherPoint(trouve);
        if (i != -1)
        {
            if (trouve != m_active)
                setActive(trouve);
            if (shift)
                toggleSelection(i);
            else if (!isSelected(i))
                selectOnly(i);
            else
                m_selectedPoint = i;
            m_dragging = isSelected(i);     // on déplace tous les points sélectionnés ensemble
        }
        else
        {
            if (!shift)
                clearSelection();
            m_rectSelect = true;
            m_rectA = m_rectB = souris;
        }
        break;
    }

    case Mode::Transformation:
        if (button == GLFW_MOUSE_BUTTON_LEFT && (mods & GLFW_MOD_CONTROL))
            m_shearing = true;    // Ctrl + glisser = cisaillement
        else if (button == GLFW_MOUSE_BUTTON_LEFT)
            m_dragging = true;    // glisser = translation
        else if (button == GLFW_MOUSE_BUTTON_RIGHT)
            m_rotating = true;    // clic droit + glisser = rotation
        break;

    case Mode::Fenetre:
        // Q9 : clic gauche = sommet de la fenêtre, clic droit = fermer la fenêtre
        if (button == GLFW_MOUSE_BUTTON_LEFT)
        {
            if (m_fenetreFermee)
            {
                m_fenetre.clear();
                m_fenetreFermee = false;
            }
            m_fenetre.push_back(souris);
        }
        else if (button == GLFW_MOUSE_BUTTON_RIGHT && m_fenetre.size() >= 3)
            m_fenetreFermee = true;
        break;
    }
}

// molette en mode transformation : mise à l'échelle autour du centre (x1.1 par cran)
void Application::onScroll(double yoffset)
{
    if (m_mode != Mode::Transformation || !activeCurve() || yoffset == 0.0)
        return;
    const float k = std::pow(1.1f, (float)yoffset);
    composer(Mat3::scale(k, k), true);
}

void Application::onCursorPos(double x, double y)
{
    const float dx = (float)(x - m_lastX);
    const float dy = (float)(y - m_lastY);
    m_lastX = x;
    m_lastY = y;

    if (m_mode == Mode::Transformation)
    {
        if (!activeCurve())
            return;
        if (m_dragging)     // translation du déplacement de la souris
            composer(Mat3::translation(dx, dy), false);
        if (m_rotating)     // 0,5 degré par pixel parcouru horizontalement
            composer(Mat3::rotate(dx * 0.5f * 3.14159265f / 180.f), true);
        if (m_shearing)     // 0,005 de cisaillement par pixel
            composer(Mat3::shear(dx * 0.005f, dy * 0.005f), true);
        return;
    }

    if (m_rectSelect)
    {
        m_rectB = Point{ (float)x, (float)y };
        return;
    }

    // Q6 : tous les points sélectionnés suivent la souris
    Curve* c = activeCurve();
    if (m_dragging && c)
    {
        const int imposes = nbPointsImposes(m_active);
        for (int i : m_selection)
            if (i >= imposes && i < (int)c->points.size())
            {
                c->points[i].x += dx;
                c->points[i].y += dy;
            }
    }
}

// touches non imprimables (même position quel que soit le clavier)
void Application::onKey(int key, int action, int mods)
{
    if (action == GLFW_RELEASE)
        return;

    switch (key)
    {
    case GLFW_KEY_TAB:
        if (mods & GLFW_MOD_SHIFT) previousCurve(); else nextCurve();
        break;
    case GLFW_KEY_DELETE:
        if (mods & GLFW_MOD_CONTROL) deleteActiveCurve(); else deleteSelectedPoint();
        break;
    case GLFW_KEY_ESCAPE:
        setMode(Mode::Ajout);
        clearSelection();
        break;
    default:
        break;
    }
}

// caractères tapés : on passe par le caractère et non par la touche,
// sinon les lettres seraient celles d'un clavier QWERTY sur un clavier AZERTY
void Application::onChar(unsigned int c)
{
    switch (c)
    {
    case '+': setNbPas(m_nbPas * 2); break;   // Q3 : courbe plus lisse
    case '-': setNbPas(m_nbPas / 2); break;   // Q3 : courbe plus anguleuse
    case 'a': case 'A': setMode(Mode::Ajout); break;
    case 'e': case 'E': setMode(Mode::Edition); break;
    case 't': case 'T': setMode(Mode::Transformation); break;
    case 'w': case 'W': setMode(Mode::Fenetre); break;
    case 'n': case 'N': newCurve(TypeCourbe::Bezier); break;
    case 'b': case 'B': newCurve(TypeCourbe::BSpline); break;
    case 'g': case 'G': generateRandomCurve(60); break;
    case 'm': case 'M': duplicateSelectedPoint(); break;   // Q8
    case 'x': case 'X':
        m_methode = (m_methode == Methode::Casteljau) ? Methode::Pascal
                  : (m_methode == Methode::Pascal) ? Methode::LesDeux : Methode::Casteljau;
        break;
    default:
        break;
    }
}
