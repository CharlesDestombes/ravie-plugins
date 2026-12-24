#pragma once

#include <cmath>

namespace ravie::dsp
{
/**
    Voix volée ou relancée : le son qu'elle faisait s'arrête net, et ce saut s'entend comme un clic.
    On retient sa dernière valeur et on la laisse s'éteindre en quelques millisecondes par-dessus la
    nouvelle note. Tant que rien n'est retenu, le signal passe sans aucun changement.
*/
class DeclickTail
{
public:
    void prepare (double sampleRate, float seconds = 0.004f) noexcept
    {
        step = 4.0f / (seconds * (float) sampleRate);
        coef = std::exp (-step);
        reset();
    }
    void reset() noexcept { slowL = slowR = tailL = tailR = 0.0f; }

    /** Ajoute la dernière sortie de la voix coupée. */
    void add (float l, float r) noexcept
    {
        tailL += l;
        tailR += r;
        // (1 + t)·exp(-t) : départ à plat, donc pas de cassure de pente non plus
        slowL += l;
        slowR += r;
    }

    void process (float& l, float& r) noexcept
    {
        if (tailL == 0.0f && tailR == 0.0f)
            return;
        l += tailL;
        r += tailR;
        tailL = (tailL + step * slowL) * coef;
        tailR = (tailR + step * slowR) * coef;
        slowL *= coef;
        slowR *= coef;
        if (std::abs (tailL) + std::abs (tailR) < 1.0e-6f)
            reset();
    }

private:
    float step = 0.01f, coef = 0.99f, slowL = 0.0f, slowR = 0.0f, tailL = 0.0f, tailR = 0.0f;
};

/** Gain qui peut sauter d'un échantillon à l'autre (courbe de pump...) : arrondi en ~2 ms, sans clic. */
class SoftGain
{
public:
    void prepare (double sampleRate, float seconds = 0.0008f) noexcept
    {
        coef = 1.0f - std::exp (-1.0f / (seconds * (float) sampleRate));
        reset();
    }
    void reset (float v = 1.0f) noexcept { a = b = v; }
    float process (float target) noexcept
    {
        a += (target - a) * coef;
        b += (a - b) * coef;
        return b;
    }

private:
    float coef = 1.0f, a = 1.0f, b = 1.0f;
};
} // namespace ravie::dsp
