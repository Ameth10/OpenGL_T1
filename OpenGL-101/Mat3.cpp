#pragma once
#include <array>
#include <cmath>
#include <iostream>
#include "Point.h"

// =====================================================================
//  Coordonnées homogènes en 2D
// =====================================================================
//
//  Un point du plan (x, y) est représenté par le vecteur colonne (x, y, w) avec w != 0.
//  Les vecteurs (x, y, w) et (k.x, k.y, k.w) représentent le même point (x/w, y/w).
//  On choisit w = 1 :   (x, y)  <->  (x, y, 1)
//
//  Intérêt : TOUTES les transformations affines, y compris la translation,
//  deviennent des produits matrice x vecteur :
//
//      | x' |   | a  b  tx |   | x |
//      | y' | = | c  d  ty | . | y |        P' = M . P
//      | 1  |   | 0  0  1  |   | 1 |
//
//  et enchaîner des transformations revient à multiplier leurs matrices.
//  (sans la 3e coordonnée, la translation P + t ne s'écrit pas comme un produit)

struct PointH
{
    float x, y, w;
};

inline PointH versHomogene(Point p) { return PointH{ p.x, p.y, 1.f }; }
inline Point versCartesien(PointH q) { return Point{ q.x / q.w, q.y / q.w }; }

// Matrice 3x3 de transformation homogène
struct Mat3 {
    std::array<float, 9> m{};   // rangement par colonnes : m[col * 3 + row]

    static Mat3 identity() {
        Mat3 r;
        r.m[0] = r.m[4] = r.m[8] = 1.0f;
        return r;
    }

    // accès M(ligne, colonne)
    float& operator()(int row, int col) { return m[col * 3 + row]; }
    float  operator()(int row, int col) const { return m[col * 3 + row]; }

    // P' = M . P   avec P = (x, y, w) vecteur colonne
    //   x' = M00 x + M01 y + M02 w
    //   y' = M10 x + M11 y + M12 w
    //   w' = M20 x + M21 y + M22 w
    PointH operator*(const PointH& p) const {
        const Mat3& M = *this;
        return PointH{
            M(0, 0) * p.x + M(0, 1) * p.y + M(0, 2) * p.w,
            M(1, 0) * p.x + M(1, 1) * p.y + M(1, 2) * p.w,
            M(2, 0) * p.x + M(2, 1) * p.y + M(2, 2) * p.w
        };
    }

    // raccourci pour un point cartésien : (x, y) -> (x, y, 1) -> M . P -> (x'/w', y'/w')
    Point operator*(const Point& p) const {
        return versCartesien((*this) * versHomogene(p));
    }

    // produit matriciel : (A . B)(i, j) = somme_k A(i, k) . B(k, j)
    // (A . B) . P = A . (B . P) : on applique B d'abord, puis A
    Mat3 operator*(const Mat3& o) const {
        Mat3 r;
        for (int row = 0; row < 3; ++row)
            for (int c = 0; c < 3; ++c) {
                float sum = 0.0f;
                for (int k = 0; k < 3; ++k)
                    sum += (*this)(row, k) * o(k, c);
                r(row, c) = sum;
            }
        return r;
    }

    void operator*=(const Mat3& o) {
        (*this) = (*this) * o;
    }

    //  Translation T(tx, ty)
    //  | 1  0  tx |
    //  | 0  1  ty |      x' = x + tx ,  y' = y + ty
    //  | 0  0  1  |
    static Mat3 translation(float tx, float ty) {
        Mat3 r = identity();
        r(0, 2) = tx;
        r(1, 2) = ty;
        return r;
    }

    //  Mise à l'échelle S(sx, sy) par rapport à l'origine
    //  | sx 0  0 |
    //  | 0  sy 0 |       x' = sx . x ,  y' = sy . y
    //  | 0  0  1 |
    static Mat3 scale(float sx, float sy) {
        Mat3 r = identity();
        r(0, 0) = sx;
        r(1, 1) = sy;
        return r;
    }

    //  Rotation R(a) autour de l'origine (a en radians)
    //  | cos a  -sin a  0 |
    //  | sin a   cos a  0 |   x' = x cos a - y sin a ,  y' = x sin a + y cos a
    //  | 0       0      1 |
    static Mat3 rotate(float a) {
        Mat3 r = identity();
        const float cA = std::cos(a);
        const float sA = std::sin(a);
        r(0, 0) = cA;
        r(0, 1) = -sA;
        r(1, 0) = sA;
        r(1, 1) = cA;
        return r;
    }

    //  Cisaillement Sh(shx, shy)
    //  | 1    shx  0 |
    //  | shy  1    0 |    x' = x + shx . y ,  y' = y + shy . x
    //  | 0    0    1 |
    static Mat3 shear(float shx, float shy) {
        Mat3 r = identity();
        r(0, 1) = shx;
        r(1, 0) = shy;
        return r;
    }

    void show() const {
        for (int row = 0; row < 3; ++row) {
            for (int c = 0; c < 3; ++c)
                std::cout << (*this)(row, c) << '\t';
            std::cout << '\n';
        }
    }
};
