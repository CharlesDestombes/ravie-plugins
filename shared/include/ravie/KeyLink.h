#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/*
    KEY LINK : tonalité partagée entre tous les plugins RΛVIE ouverts dans Ableton.

    Chaque plugin est une DLL à part : une variable statique ne serait pas vue par les
    autres. On passe donc par une petite mémoire partagée nommée (le même mot de 32 bits
    pour tout le monde). Anthem publie sa tonalité, les autres plugins la suivent si leur
    option LINK est activée.
*/
namespace ravie::keylink
{
/** Gammes communes : identifiant + masque des 12 demi-tons (bit 0 = fondamentale). */
enum Scale : int
{
    minor = 0,
    major,
    harmonicMinor,
    phrygian,
    dorian,
    pentaMinor,
    pentaMajor,
    blues,
    numScales
};

inline constexpr std::array<int, numScales> scaleMasks {
    0b010110101101, // mineur naturel     0 2 3 5 7 8 10
    0b101010110101, // majeur             0 2 4 5 7 9 11
    0b100110101101, // mineur harmonique  0 2 3 5 7 8 11
    0b010110101011, // phrygien           0 1 3 5 7 8 10
    0b011010101101, // dorien             0 2 3 5 7 9 10
    0b010010101001, // penta mineure      0 3 5 7 10
    0b001010010101, // penta majeure      0 2 4 7 9
    0b010011101001, // blues              0 3 5 6 7 10
};

inline const char* scaleName (int s) noexcept
{
    static const char* names[] = { "MINOR", "MAJOR", "HARM MIN", "PHRYGIAN", "DORIAN", "PENTA MIN", "PENTA MAJ", "BLUES" };
    return s >= 0 && s < numScales ? names[s] : "?";
}

inline const char* keyName (int k) noexcept
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[((k % 12) + 12) % 12];
}

struct Key
{
    bool valid = false;
    int root = 0;  // 0 = do .. 11 = si
    int scale = 0; // voir Scale
};

/** Publie la tonalité (appelable depuis le thread audio : une seule écriture atomique). */
void publish (int root, int scale) noexcept;

/** Efface la tonalité publiée (Anthem retiré). */
void clear() noexcept;

/** Dernière tonalité publiée par un plugin (valid = false si personne n'a rien publié depuis 3 s). */
Key current() noexcept;

/** Ramène une note MIDI sur la note de la gamme la plus proche (égalité : vers le bas). */
inline int snapToScale (int note, Key k) noexcept
{
    if (! k.valid)
        return note;
    const int mask = scaleMasks[(std::size_t) k.scale];
    for (int d = 0; d <= 6; ++d)
        for (int sgn : { -1, 1 })
        {
            const int n = note + sgn * d;
            if ((mask >> (((n - k.root) % 12 + 12) % 12)) & 1)
                return n;
        }
    return note;
}
} // namespace ravie::keylink
