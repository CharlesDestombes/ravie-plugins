#pragma once

/*
    Shaders GLSL de PRISM, écrits en GLSL 1.2 (attribute / varying / gl_FragColor) puis traduits
    pour OpenGL 3.2 par JUCE (OpenGLHelpers::translate...ToV3).

    Uniformes communs des scènes :
      uRes (pixels), uTime (s), uCol1/2/3 (palette), uGain (intensité)
      uMove   : impulsion de mouvement du kick (toujours active)
      uFlash  : impulsion de lumière du kick (limitée à 3 par seconde en mode FLASH SAFE)
      uSub, uBass, uMid, uHigh, uAir : énergie des bandes (0..1)
*/
namespace prism::shaders
{
inline const char* quadVertex = R"(
attribute vec2 position;
varying vec2 vUv;
void main()
{
    vUv = position * 0.5 + 0.5;
    gl_Position = vec4 (position, 0.0, 1.0);
}
)";

// --- Rémanence : l'image précédente, légèrement zoomée / tournée, assombrie -----------------
inline const char* feedbackFragment = R"(
varying vec2 vUv;
uniform sampler2D uPrev;
uniform float uFade;
uniform float uZoom;
uniform float uRot;
uniform vec2 uRes;
void main()
{
    vec2 aspect = vec2 (uRes.x / uRes.y, 1.0);
    vec2 p = (vUv - 0.5) * aspect;
    float c = cos (uRot), s = sin (uRot);
    p = vec2 (c * p.x - s * p.y, s * p.x + c * p.y) / uZoom;
    vec2 uv = p / aspect + 0.5;
    vec3 col = texture2D (uPrev, uv).rgb;
    float inside = step (0.0, uv.x) * step (uv.x, 1.0) * step (0.0, uv.y) * step (uv.y, 1.0);
    gl_FragColor = vec4 (col * uFade * inside, 1.0);
}
)";

// --- Post-traitement : aberration chromatique, flash limité, vignette, lignes, grain ---------
inline const char* postFragment = R"(
varying vec2 vUv;
uniform sampler2D uTex;
uniform vec2 uRes;
uniform float uAberr;
uniform float uFlash;
uniform float uTime;
void main()
{
    vec2 d = (vUv - 0.5) * uAberr;
    vec3 col = vec3 (texture2D (uTex, vUv + d).r, texture2D (uTex, vUv).g, texture2D (uTex, vUv - d).b);
    col += col * uFlash * 0.6 + vec3 (uFlash * 0.06);
    vec2 q = (vUv - 0.5) * vec2 (uRes.x / uRes.y, 1.0);
    col *= smoothstep (1.25, 0.35, length (q));
    col *= 0.94 + 0.06 * sin (vUv.y * uRes.y * 1.5708);
    float grain = fract (sin (dot (vUv * uRes + uTime * 61.0, vec2 (12.9898, 78.233))) * 43758.5453);
    col += (grain - 0.5) * 0.025;
    col = col / (1.0 + 0.35 * max (col - 1.0, 0.0)); // adoucit les blancs saturés
    gl_FragColor = vec4 (clamp (col, 0.0, 1.0), 1.0);
}
)";

// --- TUNNEL : couloir de panneaux industriels qui fonce vers toi -----------------------------
inline const char* tunnelFragment = R"(
varying vec2 vUv;
uniform vec2 uRes;
uniform float uTime, uTravel, uTwist, uMove, uFlash, uGain, uRing;
uniform float uSub, uBass, uMid, uHigh, uAir;
uniform vec3 uCol1, uCol2, uCol3;

float hash (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }

void main()
{
    vec2 p = (vUv - 0.5) * vec2 (uRes.x / uRes.y, 1.0);
    p *= 1.0 - 0.16 * uMove;                                  // le kick « tape » dans le tunnel
    float r = max (length (p), 0.0005);
    float a = atan (p.y, p.x);

    float depth = 0.42 / r + uTravel;
    float sides = 12.0;
    float ang = a / 6.2831853 + uTwist + 0.04 * sin (depth * 0.35 + uTime * 0.4) * (0.5 + uMid);

    // Panneaux : grille (angle x profondeur)
    vec2 g = vec2 (ang * sides, depth * 3.0);
    vec2 id = floor (g);
    vec2 f = fract (g) - 0.5;
    float edge = max (abs (f.x), abs (f.y));
    float lines = smoothstep (0.43, 0.495, edge);
    float rivets = smoothstep (0.07, 0.0, length (abs (f) - vec2 (0.36, 0.36)));

    // Panneaux qui s'allument avec les aigus
    float lit = step (0.93 - uHigh * 0.35 - uAir * 0.1, hash (id + floor (uTime * 6.0)));

    // Anneau de lumière qui part à chaque kick et file vers le fond
    float ringD = abs (depth - uTravel - uRing);
    float ring = exp (-ringD * ringD * 60.0);

    vec3 base = mix (uCol1, uCol2, 0.5 + 0.5 * sin (depth * 0.25 + uTime * 0.2));
    vec3 col = base * (lines * (0.55 + 0.9 * uBass) + rivets * 0.6)
             + base * lit * (0.25 + 0.5 * uHigh)
             + mix (uCol2, uCol3, 0.3) * ring * (0.5 + 1.1 * uFlash);

    // Brouillard vers le fond + lueur au centre
    float fog = smoothstep (0.0, 0.55, r);
    col *= fog;
    col += uCol1 * (0.018 / (r + 0.04)) * (0.35 + 0.9 * uSub + 0.6 * uFlash);
    gl_FragColor = vec4 (col * uGain, 1.0);
}
)";

// --- KALEIDO : fractale repliée en miroirs ----------------------------------------------------
inline const char* kaleidoFragment = R"(
varying vec2 vUv;
uniform vec2 uRes;
uniform float uTime, uRot, uZoom, uSegments, uMove, uFlash, uGain, uHue;
uniform float uSub, uBass, uMid, uHigh, uAir;
uniform vec3 uCol1, uCol2, uCol3;

vec3 pal (float t)
{
    t = fract (t);
    vec3 a = mix (uCol1, uCol2, smoothstep (0.0, 0.5, t));
    return mix (a, uCol3, smoothstep (0.5, 1.0, t) * 0.8);
}

void main()
{
    vec2 p = (vUv - 0.5) * vec2 (uRes.x / uRes.y, 1.0);
    p /= uZoom * (1.0 + 0.22 * uMove);
    float r = length (p);
    float a = atan (p.y, p.x) + uRot;
    float seg = 6.2831853 / uSegments;
    a = mod (a, seg);
    a = abs (a - seg * 0.5);
    p = vec2 (cos (a), sin (a)) * r;

    vec2 z = p * (1.4 + 0.5 * uBass);
    vec2 c = vec2 (0.58 + 0.1 * sin (uTime * 0.13) + 0.12 * uMid, 0.52 + 0.08 * cos (uTime * 0.09) + 0.1 * uHigh);
    vec3 col = vec3 (0.0);
    for (int i = 0; i < 9; i++)
    {
        z = abs (z) / dot (z, z) - c;
        float m = length (z);
        float line = exp (-abs (m - 1.0) * 14.0);           // filaments fins autour de |z| = 1
        float dotGlow = exp (-m * 7.0);                       // petits points brillants
        col += pal (float (i) * 0.09 + uHue + m * 0.05) * (line * 0.55 + dotGlow * 0.8);
    }
    col *= 1.15 * (0.75 + 0.4 * uAir + 0.6 * uFlash);
    col = pow (col, vec3 (1.35));
    col *= smoothstep (0.0, 0.05, r) * (1.0 - 0.3 * smoothstep (0.6, 1.3, r));
    gl_FragColor = vec4 (col * uGain, 1.0);
}
)";

// --- PARTICLES (fond) : ondes de choc des kicks + halo ----------------------------------------
inline const char* ringsFragment = R"(
varying vec2 vUv;
uniform vec2 uRes;
uniform float uRings[4];
uniform float uRingAmp[4];
uniform float uSub, uBass, uFlash, uGain;
uniform vec3 uCol1, uCol3;
void main()
{
    vec2 p = (vUv - 0.5) * vec2 (uRes.x / uRes.y, 1.0) * 2.0;
    float r = length (p);
    vec3 col = uCol1 * (0.05 / (r + 0.25)) * (0.2 + 0.8 * uSub);
    for (int i = 0; i < 4; i++)
    {
        float d = abs (r - uRings[i]);
        col += mix (uCol1, uCol3, 0.4) * uRingAmp[i] * (exp (-d * d * 900.0) * 0.9 + exp (-d * 22.0) * 0.08);
    }
    gl_FragColor = vec4 (col * uGain, 1.0);
}
)";

// --- PARTICLES : petits disques lumineux additifs --------------------------------------------
inline const char* particleVertex = R"(
attribute vec2 position;
attribute vec2 corner;
attribute vec4 colour;
attribute float size;
uniform float uAspect;
varying vec2 vCorner;
varying vec4 vColour;
void main()
{
    vCorner = corner;
    vColour = colour;
    vec2 p = position + corner * size;
    gl_Position = vec4 (p.x / uAspect, p.y, 0.0, 1.0);
}
)";

inline const char* particleFragment = R"(
varying vec2 vCorner;
varying vec4 vColour;
uniform float uGain;
void main()
{
    float d = dot (vCorner, vCorner);
    float a = exp (-d * 4.0) * vColour.a;
    gl_FragColor = vec4 (vColour.rgb * a * uGain, 1.0);
}
)";
} // namespace prism::shaders
