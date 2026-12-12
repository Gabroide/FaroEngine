// ColorVision.cpp — matrices de daltonismo (ver ColorVision.h).
#include "ColorVision.h"

#include <cmath>

namespace Faro::Renderer
{
    FColorMatrix FColorMatrix::operator*(const FColorMatrix& Other) const noexcept
    {
        FColorMatrix Out;
        for (int Row = 0; Row < 3; ++Row)
        {
            for (int Column = 0; Column < 3; ++Column)
            {
                Out.M[Row][Column] = M[Row][0] * Other.M[0][Column] + M[Row][1] * Other.M[1][Column] + M[Row][2] * Other.M[2][Column];
            }
        }
        return Out;
    }

    FColorMatrix FColorMatrix::operator+(const FColorMatrix& Other) const noexcept
    {
        FColorMatrix Out;
        for (int Row = 0; Row < 3; ++Row)
        {
            for (int Column = 0; Column < 3; ++Column)
            {
                Out.M[Row][Column] = M[Row][Column] + Other.M[Row][Column];
            }
        }
        return Out;
    }

    FColorMatrix FColorMatrix::operator-(const FColorMatrix& Other) const noexcept
    {
        FColorMatrix Out;
        for (int Row = 0; Row < 3; ++Row)
        {
            for (int Column = 0; Column < 3; ++Column)
            {
                Out.M[Row][Column] = M[Row][Column] - Other.M[Row][Column];
            }
        }
        return Out;
    }

    void FColorMatrix::Apply(const float In[3], float Out[3]) const noexcept
    {
        for (int Row = 0; Row < 3; ++Row)
        {
            Out[Row] = M[Row][0] * In[0] + M[Row][1] * In[1] + M[Row][2] * In[2];
        }
    }

    bool FColorMatrix::IsIdentity(float Tolerance) const noexcept
    {
        for (int Row = 0; Row < 3; ++Row)
        {
            for (int Column = 0; Column < 3; ++Column)
            {
                if (std::fabs(M[Row][Column] - (Row == Column ? 1.0f : 0.0f)) > Tolerance)
                {
                    return false;
                }
            }
        }
        return true;
    }

    FColorMatrix GetColorVisionSimulation(EColorVisionDeficiency Deficiency) noexcept
    {
        // Machado et al. 2009, severidad 1,0 (dicromacia completa).
        switch (Deficiency)
        {
        case EColorVisionDeficiency::Protanopia:
            return {{{0.152286f, 1.052583f, -0.204868f}, {0.114503f, 0.786281f, 0.099216f}, {-0.003882f, -0.048116f, 1.051998f}}};
        case EColorVisionDeficiency::Deuteranopia:
            return {{{0.367322f, 0.860646f, -0.227968f}, {0.280085f, 0.672501f, 0.047413f}, {-0.011820f, 0.042940f, 0.968881f}}};
        case EColorVisionDeficiency::Tritanopia:
            return {{{1.255528f, -0.076749f, -0.178779f}, {-0.078411f, 0.930809f, 0.147602f}, {0.004733f, 0.691367f, 0.303900f}}};
        case EColorVisionDeficiency::None:
        default:
            return FColorMatrix::Identity();
        }
    }

    FColorMatrix GetColorVisionCorrection(EColorVisionDeficiency Deficiency) noexcept
    {
        if (Deficiency == EColorVisionDeficiency::None)
        {
            return FColorMatrix::Identity();
        }
        // E: adónde va el error. Sin rojo o sin verde, el error se suma al verde y al azul (que
        // se distinguen); sin azul, se suma al rojo y al verde.
        const FColorMatrix Shift = Deficiency == EColorVisionDeficiency::Tritanopia
                                       ? FColorMatrix{{{1.0f, 0.0f, 0.7f}, {0.0f, 1.0f, 0.7f}, {0.0f, 0.0f, 0.0f}}}
                                       : FColorMatrix{{{0.0f, 0.0f, 0.0f}, {0.7f, 1.0f, 0.0f}, {0.7f, 0.0f, 1.0f}}};
        const FColorMatrix Identity = FColorMatrix::Identity();
        return Identity + Shift * (Identity - GetColorVisionSimulation(Deficiency));
    }

    FColorMatrix GetColorVisionMatrix(EColorVisionDeficiency Deficiency, EColorVisionFilter Filter) noexcept
    {
        return Filter == EColorVisionFilter::Correct ? GetColorVisionCorrection(Deficiency) : GetColorVisionSimulation(Deficiency);
    }
}
