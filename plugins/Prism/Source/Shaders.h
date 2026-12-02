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
uniform float uRainbow, uHueShift;
uniform float uHue;  // HUE SHIFT : rotation de toutes les couleurs
uniform float uFade; // FADE : 1 = normal, 0 = noir complet
// Mapping vidéo (plein écran) : 4 coins déplacés. uInvMap : écran -> image (homographie inverse)
uniform float uMap, uMapEdit;
uniform mat3 uInvMap;
uniform vec2 uC0, uC1, uC2, uC3; // coins à l'écran (haut gauche, haut droite, bas droite, bas gauche)
uniform float uMapActive;        // coin sélectionné (0..3)
// Réaction par bandes (BANDS) et transition de drop
uniform float uBandFx, uLow, uMidE, uHighE, uDropFx, uSafe;

// Rotation de teinte autour de l'axe des gris
vec3 hueRotate (vec3 c, float a)
{
    vec3 k = vec3 (0.57735);
    float ca = cos (a);
    return c * ca + cross (k, c) * sin (a) + k * dot (k, c) * (1.0 - ca);
}

void main()
{
    vec2 uv = vUv;
    float mask = 1.0;
    if (uMap > 0.5)
    {
        vec3 s = uInvMap * vec3 (vUv, 1.0);
        uv = s.xy / s.z;
        // Hors de la surface : noir (bord adouci sur environ un pixel)
        float edge = min (min (uv.x, 1.0 - uv.x), min (uv.y, 1.0 - uv.y));
        mask = s.z > 0.0 ? smoothstep (0.0, 1.5 / min (uRes.x, uRes.y), edge) : 0.0;
        uv = clamp (uv, 0.0, 1.0);
    }
    vec2 uvMap = uv;
    // Basses : l'image respire (zoom et léger bombé) ; drop : coup de zoom qui se relâche en une mesure
    {
        vec2 c = uv - 0.5;
        float r2 = dot (c, c);
        float punch = 0.07 * uBandFx * uLow + 0.22 * uDropFx * uDropFx;
        c *= (1.0 - punch) * (1.0 - 0.18 * uBandFx * uLow * r2);
        uv = clamp (c + 0.5, 0.0, 1.0);
    }
    float aberr = uAberr + 0.03 * uDropFx;
    vec2 d = (uv - 0.5) * aberr;
    vec3 col = vec3 (texture2D (uTex, uv + d).r, texture2D (uTex, uv).g, texture2D (uTex, uv - d).b);
    // MULTI : un arc-en-ciel qui traverse l'écran en diagonale et tourne lentement
    if (uRainbow > 0.5)
        col = max (hueRotate (col, 6.2831853 * (0.45 * uv.x + 0.3 * uv.y) + uHueShift * 0.5), 0.0);
    if (uHue > 0.001)
        col = max (hueRotate (col, uHue), 0.0);
    // Médiums : les couleurs tournent un peu avec l'énergie
    if (uBandFx > 0.001)
        col = max (hueRotate (col, 1.2 * uBandFx * uMidE), 0.0);
    col += col * uFlash * 0.6 + vec3 (uFlash * 0.06);
    // Aigus : étincelles fines (jamais un flash de tout l'écran)
    if (uBandFx * uHighE > 0.02)
    {
        vec2 cell = floor (uv * uRes / 3.0);
        float h = fract (sin (dot (cell + floor (uTime * 24.0), vec2 (91.7, 37.3))) * 43758.5453);
        col += vec3 (step (1.0 - 0.012 * uBandFx * uHighE, h)) * 0.9;
    }
    // Drop : onde de choc qui part du centre
    if (uDropFx > 0.01)
    {
        vec2 q0 = (uv - 0.5) * vec2 (uRes.x / uRes.y, 1.0);
        float radius = (1.0 - uDropFx) * 1.3;
        float ring = exp (-pow ((length (q0) - radius) * 18.0, 2.0)) * uDropFx;
        col += ring * (uSafe > 0.5 ? 0.35 : 0.8) * vec3 (1.0);
    }
    vec2 q = (uv - 0.5) * vec2 (uRes.x / uRes.y, 1.0);
    col *= smoothstep (1.25, 0.35, length (q));
    col *= 0.94 + 0.06 * sin (uv.y * uRes.y * 1.5708);
    float grain = fract (sin (dot (uv * uRes + uTime * 61.0, vec2 (12.9898, 78.233))) * 43758.5453);
    col += (grain - 0.5) * 0.025;
    col = col / (1.0 + 0.35 * max (col - 1.0, 0.0)); // adoucit les blancs saturés
    col = clamp (col * uFade, 0.0, 1.0) * mask;
    if (uMapEdit > 0.5)
    {
        // Réglage du mapping : grille 8 x 8 sur la surface, coins à attraper
        vec2 g = abs (fract (uvMap * 8.0 + 0.5) - 0.5) / fwidth (uvMap * 8.0);
        float line = (1.0 - clamp (min (g.x, g.y), 0.0, 1.0)) * mask;
        col = mix (col, vec3 (1.0), 0.45 * line);
        vec2 px = vUv * uRes;
        vec2 c[4];
        c[0] = uC0; c[1] = uC1; c[2] = uC2; c[3] = uC3;
        for (int i = 0; i < 4; ++i)
        {
            float dist = length (px - c[i] * uRes);
            float ring = smoothstep (16.0, 14.0, dist) * smoothstep (9.0, 11.0, dist);
            float centre = smoothstep (4.0, 2.5, dist);
            vec3 hc = abs (float (i) - uMapActive) < 0.5 ? vec3 (1.0, 0.2, 0.85) : vec3 (1.0);
            col = mix (col, hc, max (ring, centre));
        }
    }
    gl_FragColor = vec4 (col, 1.0);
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
    float r = max (length (p), 0.0005);
    float a = atan (p.y, p.x);

    float depth = 0.42 / r + uTravel;
    float sides = 12.0;
    float ang = a / 6.2831853 + uTwist + 0.03 * sin (depth * 0.35 + uTime * 0.4); // ondulation lente, sans à-coups

    // Panneaux : grille (angle x profondeur)
    vec2 g = vec2 (ang * sides, depth * 3.0);
    vec2 id = floor (g);
    vec2 f = fract (g) - 0.5;
    float edge = max (abs (f.x), abs (f.y));
    float lines = smoothstep (0.43, 0.495, edge);
    float rivets = smoothstep (0.07, 0.0, length (abs (f) - vec2 (0.36, 0.36)));

    // Panneaux qui s'allument avec les aigus
    float lit = step (0.93 - uHigh * 0.35 - uAir * 0.1, hash (id + floor (uTime * 3.0)));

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
uniform float uDetail; // 0 = épuré (peu de filaments), 1 = chargé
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

    vec2 z = p * (0.95 + 0.55 * uDetail + 0.5 * uBass);
    vec2 c = vec2 (0.58 + 0.1 * sin (uTime * 0.13) + 0.12 * uMid, 0.52 + 0.08 * cos (uTime * 0.09) + 0.1 * uHigh);
    vec3 col = vec3 (0.0);
    float visible = 2.5 + 5.5 * uDetail;                      // nombre d'itérations visibles (2,5 à 8)
    float sharp = 10.0 + 8.0 * (1.0 - uDetail);              // épuré : filaments plus fins
    for (int i = 0; i < 8; i++)
    {
        z = abs (z) / dot (z, z) - c;
        float w = clamp (visible - float (i), 0.0, 1.0);
        float m = length (z);
        float line = exp (-abs (m - 1.0) * sharp);            // filaments autour de |z| = 1
        float dotGlow = exp (-m * 7.0) * (0.3 + 0.7 * uDetail); // petits points brillants
        col += pal (float (i) * 0.09 + uHue + m * 0.05) * (line * 0.5 + dotGlow * 0.7) * w;
    }
    col *= (1.05 + 0.5 * (1.0 - uDetail)) * (0.75 + 0.4 * uAir + 0.6 * uFlash);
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
// --- Lignes épaisses (SCOPE, TERRAIN) : sommets déjà décalés côté processeur ------------------
inline const char* lineVertex = R"(
attribute vec2 position;
attribute float across;
attribute vec4 colour;
uniform float uAspect;
varying float vAcross;
varying vec4 vColour;
void main()
{
    vAcross = across;
    vColour = colour;
    gl_Position = vec4 (position.x / uAspect, position.y, 0.0, 1.0);
}
)";

inline const char* lineFragment = R"(
varying float vAcross;
varying vec4 vColour;
uniform float uGain;
void main()
{
    float a = exp (-vAcross * vAcross * 3.0) * vColour.a;
    gl_FragColor = vec4 (vColour.rgb * a * uGain, 1.0);
}
)";

// --- TERRAIN (fond) : ciel, soleil à bandes, lueur d'horizon ----------------------------------
inline const char* skyFragment = R"(
varying vec2 vUv;
uniform vec2 uRes;
uniform float uTime, uMove, uFlash, uGain, uSub, uBass, uHorizon;
uniform vec3 uCol1, uCol2, uCol3;
void main()
{
    vec2 p = (vUv - 0.5) * vec2 (uRes.x / uRes.y, 1.0) * 2.0;
    float above = p.y - uHorizon;
    vec3 col = mix (uCol1 * 0.35, vec3 (0.0), smoothstep (0.0, 0.9, above));
    // Soleil : disque coupé de bandes qui montent, gonfle avec le sub
    vec2 c = vec2 (0.0, uHorizon + 0.32);
    float rad = 0.42 + 0.05 * uSub + 0.03 * uMove;
    float d = length (p - c);
    float sunMask = smoothstep (rad, rad - 0.01, d) * step (uHorizon, p.y);
    float stripes = step (0.32, fract ((p.y - c.y) * 9.0 - uTime * 0.35)) + step (0.15, p.y - c.y);
    vec3 sun = mix (uCol2, uCol3, smoothstep (-0.4, 0.4, p.y - c.y));
    col += sun * sunMask * min (1.0, stripes) * (0.8 + 0.6 * uFlash);
    col += uCol2 * exp (-abs (d - rad) * 18.0) * 0.25 * step (uHorizon, p.y);
    col += uCol1 * exp (-abs (above) * 9.0) * (0.25 + 0.5 * uBass);
    gl_FragColor = vec4 (col * uGain, 1.0);
}
)";

// --- LASERS : faisceaux volumétriques dans la fumée, balayages calés sur le tempo -------------
inline const char* lasersFragment = R"(
varying vec2 vUv;
uniform vec2 uRes;
uniform float uTime, uBeat, uMove, uFlash, uGain, uMode, uCount, uSweep;
uniform float uSub, uBass, uMid, uHigh, uAir;
uniform vec3 uCol1, uCol2, uCol3;

float hash (float n) { return fract (sin (n) * 43758.5453); }
float hash2 (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }
float noise (vec2 p)
{
    vec2 i = floor (p), f = fract (p);
    f = f * f * (3.0 - 2.0 * f);
    return mix (mix (hash2 (i), hash2 (i + vec2 (1.0, 0.0)), f.x), mix (hash2 (i + vec2 (0.0, 1.0)), hash2 (i + vec2 (1.0, 1.0)), f.x), f.y);
}
float fbm (vec2 p)
{
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 5; i++) { v += a * noise (p); p = p * 2.03 + vec2 (1.7, 9.2); a *= 0.5; }
    return v;
}

// Balayage aller-retour adouci : une période = 'beats' temps
float sweep (float beats, float offset) { return sin ((uBeat / beats + offset) * 6.2831853); }

void main()
{
    float aspect = uRes.x / uRes.y;
    vec2 p = (vUv - 0.5) * vec2 (aspect, 1.0) * 2.0;

    // Fumée : bruit fractal qui monte et dérive, plus dense en bas (comme une machine à fumée au sol)
    vec2 sp = p * 1.3 + vec2 (uTime * 0.04, -uTime * 0.11);
    float smoke = fbm (sp + 0.6 * vec2 (fbm (sp * 0.7 + uTime * 0.05), fbm (sp * 0.7 - uTime * 0.04)));
    float density = (0.25 + 1.1 * smoke * smoke) * (0.75 + 0.6 * smoothstep (0.6, -1.0, p.y));

    vec3 col = vec3 (0.0);
    float n = floor (uCount);
    float punch = 1.0 + 0.6 * uMove;
    for (int i = 0; i < 16; i++)
    {
        float fi = float (i);
        if (fi >= n) break;
        float t = n > 1.0 ? fi / (n - 1.0) : 0.5;
        vec2 origin;
        float angle;
        if (uMode < 0.5)          // éventail depuis le bas, qui balaie sur une mesure
        {
            origin = vec2 (0.0, -1.08);
            angle = (t - 0.5) * (1.4 + 0.8 * (0.5 + 0.5 * sweep (8.0, 0.0))) + 0.45 * sweep (4.0, 0.0);
        }
        else if (uMode < 1.5)     // deux projecteurs dans les coins bas, faisceaux qui se croisent sur 2 temps
        {
            float side = mod (fi, 2.0) < 0.5 ? -1.0 : 1.0;
            origin = vec2 (side * aspect * 0.97, -1.08);
            angle = -side * (0.35 + t * 0.7 + 0.32 * sweep (2.0, side * 0.25));
        }
        else if (uMode < 2.5)     // étoile depuis le centre : un demi-tour toutes les 2 mesures
        {
            origin = vec2 (0.0, 0.05);
            angle = t * 6.2831853 + uBeat * 3.14159265 / 8.0;
        }
        else                      // nappe : faisceaux serrés depuis la gauche, qui montent et descendent sur une mesure
        {
            origin = vec2 (-aspect * 1.02, -0.2 + 0.55 * sweep (4.0, 0.0));
            angle = 1.5708 + (t - 0.5) * 0.35 + 0.18 * sweep (2.0, 0.25);
        }
        angle += 0.03 * sin (uSweep + fi);                    // petite vie en plus avec les graves
        vec2 dir = vec2 (sin (angle), cos (angle));
        vec2 rel = p - origin;
        float along = dot (rel, dir);
        float dist = abs (rel.x * dir.y - rel.y * dir.x);
        float front = step (0.0, along);
        float fall = exp (-along * 0.22);
        float w = (0.0045 + 0.003 * uHigh) * punch;
        float core = exp (-dist * dist / (w * w));
        float halo = exp (-dist / (0.035 + 0.02 * uBass));    // le faisceau éclaire la fumée autour de lui
        float glow = exp (-dist / 0.18) * 0.12;
        vec3 c = mod (fi, 2.0) < 0.5 ? uCol1 : uCol2;
        float flicker = 0.85 + 0.15 * step (0.3, hash (fi + floor (uTime * 20.0)));
        vec3 beamCol = c * (core * 1.5 + (halo * 0.8 + glow) * density) + uCol3 * core * (0.35 + 0.8 * uFlash);
        col += beamCol * front * fall * flicker;
        // Point d'émission : petit soleil à la sortie du projecteur
        col += mix (c, uCol3, 0.6) * exp (-length (rel) * 18.0) * 0.6 * punch;
    }
    // Ambiance : la fumée garde une lueur colorée même entre les faisceaux, plus forte sur le sub
    col += mix (uCol1, uCol2, smoke) * density * 0.07 * (0.5 + uSub + 0.5 * uMove);
    col *= 0.85 + 0.35 * uBass;
    gl_FragColor = vec4 (col * uGain, 1.0);
}
)";

// --- GLITCH : le logo RΛVIE découpé, décalé, séparé en RVB -----------------------------------
inline const char* glitchFragment = R"(
varying vec2 vUv;
uniform sampler2D uLogo;
uniform vec2 uRes;
uniform float uTime, uMove, uFlash, uGain, uGlitch, uSeed, uLogoAspect;
uniform float uBg; // 1 = scène complète (fond), 0 = lettres seules (par-dessus une autre scène)
uniform float uSub, uBass, uMid, uHigh, uAir;
uniform vec3 uCol1, uCol2, uCol3;

float hash (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }

float logoAt (vec2 uv) { return (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) ? 0.0 : texture2D (uLogo, uv).a; }

void main()
{
    float aspect = uRes.x / uRes.y;
    vec2 p = (vUv - 0.5) * vec2 (aspect, 1.0);
    float scale = 1.0 + 0.06 * uMove + 0.03 * uBass;
    float width = min (min (aspect * 0.8, 1.5), 0.5 * uLogoAspect); // un texte court ne dépasse pas la moitié de la hauteur
    vec2 uv = vec2 (p.x / (width * scale) + 0.5, p.y / (width * scale / uLogoAspect) + 0.5);

    // Tranches horizontales décalées (plus fort sur les kicks)
    float rows = 24.0;
    float row = floor (vUv.y * rows);
    float r = hash (vec2 (row, uSeed));
    float shift = (r - 0.5) * uGlitch * step (0.55, r) * 0.35;
    uv.x += shift;
    // Blocs « corrompus »
    vec2 block = floor (vUv * vec2 (16.0, 9.0));
    float corrupt = step (1.0 - uGlitch * 0.25, hash (block + uSeed));
    uv += corrupt * (vec2 (hash (block + 1.7), hash (block + 3.1)) - 0.5) * 0.2;

    float split = 0.006 + 0.03 * uGlitch;
    float lr = logoAt (uv + vec2 (split, 0.0));
    float lg = logoAt (uv);
    float lb = logoAt (uv - vec2 (split, 0.0));
    vec3 col = uCol1 * lr + uCol2 * lb * 0.8 + uCol3 * lg * 0.9;
    col += uCol3 * lg * uFlash * 0.6;

    if (uBg < 0.5)
    {
        gl_FragColor = vec4 (col * uGain, 1.0);
        return;
    }
    // Fond : lignes de balayage et bruit numérique
    float scan = step (0.5, fract (vUv.y * uRes.y * 0.25));
    float noise = hash (floor (vUv * uRes * 0.25) + floor (uTime * 30.0));
    col += uCol1 * 0.05 * scan * (0.3 + uMid);
    col += uCol2 * step (0.997 - 0.01 * uHigh, noise) * 0.6;
    col += uCol1 * corrupt * 0.12 * uGlitch;
    float bar = exp (-abs (vUv.y - fract (uTime * 0.3)) * 120.0);
    col += uCol3 * bar * 0.15;
    gl_FragColor = vec4 (col * uGain, 1.0);
}
)";
// --- IMAGE : les images importées, avec 6 effets et une transition glitch --------------------
inline const char* imageFragment = R"(
varying vec2 vUv;
uniform sampler2D uImgA;
uniform sampler2D uImgB;
uniform vec2 uRes;
uniform float uAspA, uAspB, uMix, uFx, uFxB, uFit, uTrans, uSeed, uSegments, uRot;
uniform float uTiles, uTileMove, uTileMirror, uTileScroll, uTileSpin, uTileWave, uTilePop;
uniform float uTint, uStrobe; // TINT : couleurs de la palette ; négatif du drop (clips)
uniform float uTime, uMove, uFlash, uGain, uSub, uBass, uMid, uHigh, uAir;
uniform vec3 uCol1, uCol2, uCol3;

float hash (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }

// Coordonnées écran centrées (hauteur 1) -> coordonnées image, en COVER (remplit) ou FIT (entière)
vec2 toImage (vec2 p, float asp, float fit, float screenAsp)
{
    float h = fit < 0.5 ? max (1.0, screenAsp / asp) : min (1.0, screenAsp / asp);
    return vec2 (p.x / (h * asp) + 0.5, p.y / h + 0.5);
}

vec3 tap (sampler2D tex, vec2 uv)
{
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) return vec3 (0.0);
    vec4 c = texture2D (tex, uv);
    return c.rgb; // prémultiplié : le transparent devient noir
}

vec3 pal (float t)
{
    t = clamp (t, 0.0, 1.0);
    return t < 0.5 ? mix (uCol1 * 0.15, uCol1, t * 2.0) : mix (uCol1, mix (uCol2, uCol3, t * 2.0 - 1.0), t * 2.0 - 1.0);
}

vec3 effect (sampler2D tex, float asp, float fx, vec2 p, float screenAsp)
{
    vec3 col;
    if (fx < 0.5)          // PULSE : zoom, tremblement et séparation des couleurs sur le kick
    {
        p /= 1.0 + 0.07 * uMove + 0.02 * uBass;
        p += (vec2 (hash (vec2 (uTime, 1.0)), hash (vec2 (uTime, 2.0))) - 0.5) * 0.012 * uMove;
        float split = 0.003 + 0.02 * uMove;
        col = vec3 (tap (tex, toImage (p + vec2 (split, 0.0), asp, uFit, screenAsp)).r,
                    tap (tex, toImage (p, asp, uFit, screenAsp)).g,
                    tap (tex, toImage (p - vec2 (split, 0.0), asp, uFit, screenAsp)).b);
        col *= 1.0 + 0.5 * uFlash;
    }
    else if (fx < 1.5)     // LIQUID : surface d'eau, de plus en plus forte avec les graves
    {
        float amp = 0.01 + 0.05 * uBass + 0.03 * uMove;
        vec2 q = p + amp * vec2 (sin (p.y * 9.0 + uTime * 2.1) + 0.5 * sin (p.y * 23.0 - uTime * 3.3),
                                 cos (p.x * 8.0 - uTime * 1.7) + 0.5 * cos (p.x * 19.0 + uTime * 2.9));
        float split = 0.002 + 0.01 * uBass;
        col = vec3 (tap (tex, toImage (q * (1.0 + split), asp, uFit, screenAsp)).r,
                    tap (tex, toImage (q, asp, uFit, screenAsp)).g,
                    tap (tex, toImage (q * (1.0 - split), asp, uFit, screenAsp)).b);
    }
    else if (fx < 2.5)     // KALEIDO : l'image repliée en miroirs
    {
        p /= 1.0 + 0.15 * uMove;
        float r = length (p);
        float a = atan (p.y, p.x) + uRot;
        float seg = 6.2831853 / uSegments;
        a = mod (a, seg);
        a = abs (a - seg * 0.5);
        vec2 q = vec2 (cos (a), sin (a)) * r * 1.3 + vec2 (0.2 * sin (uTime * 0.1), 0.15 * cos (uTime * 0.13));
        vec2 uv = toImage (q, asp, 0.0, screenAsp);
        uv = abs (fract (uv * 0.5 + 0.5) * 2.0 - 1.0); // répétition en miroir
        col = tap (tex, uv) * (1.0 + 0.4 * uFlash);
    }
    else if (fx < 3.5)     // GLITCH : tranches, blocs, RVB séparés
    {
        float g = 0.15 + 0.85 * uMove + 0.3 * uHigh + 0.45 * uBass; // plus fort sur les basses
        float row = floor (vUv.y * 28.0);
        float h = hash (vec2 (row, uSeed));
        p.x += (h - 0.5) * g * step (0.6, h) * 0.3;
        vec2 block = floor (vUv * vec2 (18.0, 10.0));
        float corrupt = step (1.0 - g * 0.2, hash (block + uSeed));
        p += corrupt * (vec2 (hash (block + 1.7), hash (block + 3.1)) - 0.5) * 0.15;
        float split = 0.004 + 0.03 * g;
        col = vec3 (tap (tex, toImage (p + vec2 (split, 0.0), asp, uFit, screenAsp)).r,
                    tap (tex, toImage (p, asp, uFit, screenAsp)).g,
                    tap (tex, toImage (p - vec2 (split, 0.0), asp, uFit, screenAsp)).b);
        col = mix (col, uCol1 * 0.6, corrupt * 0.4);
        col *= 0.92 + 0.08 * step (0.5, fract (vUv.y * uRes.y * 0.25));
    }
    else if (fx < 4.5)     // HALFTONE : trame de points aux couleurs de la palette
    {
        float cell = 0.016;
        vec2 id = floor (p / cell);
        vec2 centre = (id + 0.5) * cell;
        vec3 c = tap (tex, toImage (centre, asp, uFit, screenAsp));
        float lum = dot (c, vec3 (0.299, 0.587, 0.114));
        float rad = sqrt (lum) * cell * 0.62 * (0.8 + 0.35 * uBass + 0.3 * uMove);
        float d = length (p - centre);
        float dotMask = smoothstep (rad, rad - cell * 0.12, d);
        col = pal (lum) * dotMask * 1.3 + uCol1 * 0.04;
    }
    else                   // MOSAIC : l'image répétée en grille de petites vignettes
    {
        vec2 s = vec2 (screenAsp, 1.0);
        vec2 g = (p / s + 0.5) * uTiles;                 // coordonnées dans la grille (0..uTiles)
        if (uTileMove > 0.5 && uTileMove < 1.5)          // SCROLL : une ligne sur deux dans l'autre sens
            g.x += uTileScroll * (mod (floor (g.y), 2.0) < 0.5 ? 1.0 : -1.0);
        vec2 id = floor (g);
        vec2 f = fract (g) - 0.5;
        vec2 q = f * s;                                  // une vignette = un petit écran
        float parity = mod (id.x + id.y, 2.0);
        if (uTileMirror > 0.5)                           // miroirs : les vignettes voisines se reflètent
        {
            if (mod (id.x, 2.0) > 0.5) q.x = -q.x;
            if (mod (id.y, 2.0) > 0.5) q.y = -q.y;
        }
        if (uTileMove > 1.5 && uTileMove < 2.5)          // SPIN : un quart de tour par mesure, en damier
        {
            float a = uTileSpin * (parity < 0.5 ? 1.0 : -1.0);
            q = mat2 (cos (a), sin (a), -sin (a), cos (a)) * q;
        }
        float zoom = 1.0 + 0.08 * uMove + 0.05 * uBass;
        if (uTileMove > 2.5)                             // WAVE : une vague de zoom part du centre à chaque temps
        {
            float d = length ((id + 0.5) / uTiles - 0.5);
            zoom += 0.45 * max (0.0, sin (6.2831853 * (uTileWave - d * 1.2))) * (0.6 + 0.4 * uMove);
        }
        q /= zoom;
        vec2 uv = toImage (q, asp, uFit, screenAsp);
        if (uTileMove > 1.5 && uTileMove < 2.5 && uFit < 0.5)
            uv = 1.0 - abs (1.0 - mod (uv, 2.0));        // en tournant, les coins se remplissent en miroir
        col = tap (tex, uv);
        // Quelques vignettes s'allument sur le kick, d'autres prennent la couleur de la palette
        float h = hash (id + vec2 (uTilePop, 7.0));
        col *= 1.0 + 0.9 * uFlash * step (0.7, h);
        col = mix (col, pal (dot (col, vec3 (0.299, 0.587, 0.114))) * 1.2, 0.55 * uMid * step (0.82, hash (id + 3.3)));
        // Fines lignes noires entre les vignettes
        vec2 e = (0.5 - abs (f)) * s / uTiles;           // distance au bord, en hauteur d'écran
        col *= smoothstep (0.0, 0.0025, min (e.x, e.y));
    }
    return col;
}

void main()
{
    float screenAsp = uRes.x / uRes.y;
    vec2 p = (vUv - 0.5) * vec2 (screenAsp, 1.0);
    // Transition : courte rafale de glitch pendant le fondu
    if (uTrans > 0.001)
    {
        float row = floor (vUv.y * 20.0);
        float h = hash (vec2 (row, floor (uTime * 30.0)));
        p.x += (h - 0.5) * uTrans * 0.25 * step (0.4, h);
    }
    vec3 a = effect (uImgA, uAspA, uFx, p, screenAsp);
    vec3 col = a;
    if (uMix < 0.999)
        col = mix (effect (uImgB, uAspB, uFxB, p, screenAsp), a, uMix);
    // TINT : la lumière de l'image (ou du clip) repeinte avec la palette, comme les lumières DMX
    if (uTint > 0.001)
        col = mix (col, pal (dot (col, vec3 (0.299, 0.587, 0.114))) * 1.25, uTint);
    // Drop (clips) : négatif
    col = mix (col, vec3 (1.0) - clamp (col, 0.0, 1.0), uStrobe);
    gl_FragColor = vec4 (col * uGain * 1.15, 1.0);
}
)";

// --- FRACTAL : ensemble de Julia, zoom sans fin vers un point périodique ----------------------
// Le zoom se fait dans les coordonnées « linéarisées » du point périodique z0 (fonction de Poincaré) :
// l'image y est exactement identique à elle-même quand on zoome d'un facteur lambda (le multiplicateur
// du cycle). La boucle de zoom est donc parfaite, et comme on ne calcule jamais plus profond qu'une
// boucle, la précision des flottants ne se perd jamais. Le calcul suit l'écart d au cycle
// (z = cycle + d), précis même pour d minuscule.
inline const char* fractalFragment = R"(
varying vec2 vUv;
uniform vec2 uRes;
uniform float uTime, uMove, uFlash, uGain;
uniform float uSub, uBass, uMid, uHigh, uAir;
uniform vec3 uCol1, uCol2, uCol3;
uniform vec2 uO0, uO1, uO2, uO3; // le cycle (1 à 4 points)
uniform float uPeriod;
uniform float uLogLam, uArgLam;  // multiplicateur du cycle : exp (uLogLam + i uArgLam)
uniform vec2 uScale;             // écran -> coordonnées linéarisées (complexe : zoom et rotation)
uniform float uShift;            // période x phase de la boucle (couleurs immobiles pendant le zoom)
uniform float uCycle;            // défilement des couleurs
uniform float uFold;             // symétrie autour du centre (1 à 3)

vec2 cmul (vec2 a, vec2 b) { return vec2 (a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x); }

vec2 orbit (float k)
{
    if (k < 0.5) return uO0;
    if (k < 1.5) return uO1;
    if (k < 2.5) return uO2;
    return uO3;
}

vec3 pal (float t)
{
    t = fract (t) * 3.0;
    vec3 a = t < 1.0 ? uCol1 : (t < 2.0 ? uCol2 : uCol3);
    vec3 b = t < 1.0 ? uCol2 : (t < 2.0 ? uCol3 : uCol1);
    float f = fract (t);
    return mix (a, b, f * f * (3.0 - 2.0 * f));
}

void main()
{
    vec2 p = (vUv - 0.5) * vec2 (uRes.x / uRes.y, 1.0) * 2.0;
    // Symétrie : u = p^uFold (2 ou 3 copies tout autour du centre, le zoom reste exact)
    vec2 pk = p, pw = vec2 (1.0, 0.0);
    if (uFold > 1.5) { pw = p; pk = cmul (p, p); }
    if (uFold > 2.5) { pw = pk; pk = cmul (pk, p); }
    vec2 u = cmul (pk, uScale);
    // Pré-zoom : on part de u / lambda^m (assez près du cycle pour que tout y soit linéaire)
    float m = max (0.0, ceil (log (max (length (u), 1.0e-30) / 1.0e-4) / uLogLam));
    float a = -m * uArgLam;
    vec2 lm = exp (-m * uLogLam) * vec2 (cos (a), sin (a));
    vec2 d = cmul (u, lm);
    vec2 dz = uFold * cmul (cmul (uScale, pw), lm); // dérivée (distance au bord pour des filaments nets)
    float dzLog = 0.0;
    float k = 0.0, n = -1.0;
    vec2 z = orbit (0.0) + d;
    const float R = 1000.0;
    for (int i = 0; i < 170; ++i)
    {
        vec2 o = orbit (k);
        z = o + d;
        dz = 2.0 * cmul (z, dz);
        d = 2.0 * cmul (o, d) + cmul (d, d);
        k += 1.0;
        if (k > uPeriod - 0.5) k = 0.0;
        z = orbit (k) + d;
        if (dot (dz, dz) > 1.0e20) { dz *= 1.0e-10; dzLog += 23.02585; }
        if (dot (z, z) > R * R)
        {
            float lz = log (length (z));
            n = float (i + 1) - m * uPeriod - log2 (lz / log (R));
            break;
        }
    }
    vec3 col;
    if (n < 0.0)
    {
        // Intérieur (ensemble rempli) : sombre, il respire avec les basses
        col = uCol1 * (0.06 + 0.1 * uBass);
    }
    else
    {
        float lz = log (length (z));
        float dist = length (z) * lz / length (dz) * exp (-dzLog); // en unités d'écran
        float px = dist / (2.0 / uRes.y);
        float v = sqrt (max (n - uShift, 0.0)) * 1.1;
        vec3 base = pal (v / 3.0 + uCycle);
        float width = 1.1 + 2.2 * uBass + 1.5 * uMove;
        float glow = exp (-px / width) + (0.22 + 0.25 * uMid) * exp (-px / 14.0);
        col = base * min (glow, 1.4) + base * 0.04;
        // Aigus : le cœur des filaments scintille en blanc
        col += vec3 (0.9) * uHigh * exp (-px / 0.7) * (0.5 + 0.5 * sin (v * 9.0 - uTime * 7.0));
    }
    col *= 0.75 + 0.5 * uGain + 0.35 * uFlash;
    gl_FragColor = vec4 (col, 1.0);
}
)";

// --- Calque : une image (ou le logo) par-dessus les autres scènes ----------------------------
inline const char* overlayFragment = R"(
varying vec2 vUv;
uniform sampler2D uImg;
uniform vec2 uRes;
uniform float uAsp, uSize, uOpacity, uMove, uFlash, uTint;
uniform float uMode;    // 0 BOX : dans un carré ; 1 SCREEN : plein écran, ajouté ; 2 MASK : plein écran, la scène à travers les clairs
uniform float uPalTint; // TINT : couleurs de la palette
uniform vec3 uCol1, uCol2, uCol3;

vec3 pal (float t)
{
    t = clamp (t, 0.0, 1.0);
    return t < 0.5 ? mix (uCol1 * 0.15, uCol1, t * 2.0) : mix (uCol1, mix (uCol2, uCol3, t * 2.0 - 1.0), t * 2.0 - 1.0);
}

void main()
{
    float screenAsp = uRes.x / uRes.y;
    vec2 p = (vUv - 0.5) * vec2 (screenAsp, 1.0);
    p /= 1.0 + 0.07 * uMove;
    vec2 uv;
    if (uMode < 0.5)
    {
        // L'image tient dans un carré de côté uSize (en hauteur d'écran)
        float h = uAsp >= 1.0 ? uSize / uAsp : uSize;
        uv = vec2 (p.x / (h * uAsp) + 0.5, p.y / h + 0.5);
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) discard;
    }
    else
    {
        // Plein écran, bords coupés (COVER)
        float h = max (1.0, screenAsp / uAsp);
        uv = clamp (vec2 (p.x / (h * uAsp) + 0.5, p.y / h + 0.5), 0.0, 1.0);
    }
    float split = 0.004 * uMove;
    vec4 c = texture2D (uImg, uv);
    float r = texture2D (uImg, uv + vec2 (split, 0.0)).r;
    float b = texture2D (uImg, uv - vec2 (split, 0.0)).b;
    vec3 rgb = vec3 (r, c.g, b);
    rgb = mix (rgb, uCol3 * c.a, uTint);           // le logo (blanc) prend la couleur de la palette
    float lum = dot (rgb, vec3 (0.299, 0.587, 0.114));
    if (uPalTint > 0.001)
        rgb = mix (rgb, pal (lum) * 1.2 * c.a, uPalTint);
    rgb *= 1.0 + 0.4 * uFlash;
    if (uMode > 1.5)
    {
        // MASK : multiplie la scène (1 = visible, 0 = noir) ; OPACITY règle la force du masque
        float m = smoothstep (0.03, 0.5, lum) * (1.0 + 0.4 * uFlash);
        gl_FragColor = vec4 (mix (vec3 (1.0), vec3 (min (m, 1.0)), uOpacity), 1.0);
    }
    else
        gl_FragColor = vec4 (rgb, c.a) * uOpacity;     // prémultiplié (SCREEN : ajouté sans dépasser le blanc)
}
)";
} // namespace prism::shaders
