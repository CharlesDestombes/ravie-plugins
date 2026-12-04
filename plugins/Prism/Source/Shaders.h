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
uniform float uClean; // 1 = image nette (LASERS) : pas de lignes d'écran
uniform float uVig;   // force de la vignette (BOUNCE : faible, l'objet doit rester visible dans les coins)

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
    if (uBandFx * uHighE * (1.0 - uClean) > 0.02)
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
        float ringD = (length (q0) - radius) * 18.0; // pas de pow() : base négative = indéfini en GLSL
        float ring = exp (-ringD * ringD) * uDropFx;
        col += ring * (uSafe > 0.5 ? 0.35 : 0.8) * vec3 (1.0);
    }
    vec2 q = (uv - 0.5) * vec2 (uRes.x / uRes.y, 1.0);
    col *= mix (1.0, smoothstep (1.25, 0.35, length (q)), uVig);
    col *= 0.94 + 0.06 * (1.0 - uClean) * sin (uv.y * uRes.y * 1.5708);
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

// --- LASERS : un vrai show laser de club vu depuis la piste ------------------------------------
// Ce qui fait « vrai » : des faisceaux très fins (1 à 2 pixels) qu'on ne voit que grâce à la fumée
// (le hazer), donc irréguliers sur leur longueur ; une ou deux couleurs pures à la fois ; des
// mouvements lents et calés sur les mesures ; le cœur du faisceau qui sature vers le blanc.
// Figures (uPattern) : 0 éventail, 1 quatre têtes en vague, 2 croisement depuis les coins,
// 3 nappe (« liquid sky » : un plafond de lumière qui ondule), 4 tunnel (cône vers le public).
inline const char* lasersFragment = R"(
varying vec2 vUv;
uniform vec2 uRes;
uniform float uTime, uBeat, uMove, uFlash, uGain;
uniform float uSub, uBass, uMid, uHigh, uAir;
uniform vec3 uCol1, uCol2, uCol3;
uniform float uPattern; // figure en cours (0..4)
uniform float uEnv;     // extinction entre deux figures (0..1)
uniform float uCalm;    // 1 = pas de kick (break) : figures plus lentes et plus douces
uniform float uDrop;    // 1 au drop, retombe en une mesure
uniform float uPhrase;  // position dans la phrase de 16 temps (0..16)
uniform float uAlt;     // 1 = la deuxième couleur de la palette mène

const float TAU = 6.2831853;
float px;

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
    for (int i = 0; i < 4; i++) { v += a * noise (p); p = p * 2.07 + vec2 (1.7, 9.2); a *= 0.5; }
    return v;
}

// Densité de la fumée : nuages qui roulent lentement, plus denses vers le sol
float haze (vec2 p)
{
    vec2 q = p * vec2 (1.1, 1.8) + vec2 (uTime * 0.035, -uTime * 0.07);
    vec2 warp = vec2 (fbm (q * 0.5 + uTime * 0.03), fbm (q * 0.5 - uTime * 0.025 + 4.0));
    float h = fbm (q + 1.6 * warp);
    // fines volutes étirées à l'horizontale, par-dessus les gros nuages
    float wisp = fbm (vec2 (p.x * 2.2 - uTime * 0.05, p.y * 7.0 + uTime * 0.04) + 2.0 * warp);
    h = smoothstep (0.22, 0.78, 0.75 * h + 0.25 * wisp);
    return h * h * (0.65 + 0.5 * smoothstep (0.8, -1.0, p.y));
}

// Balancier adouci : une période = 'beats' temps
float swing (float beats, float offset) { return sin ((uBeat / beats + offset) * TAU); }

// Un faisceau : x = cœur net, y = lumière diffusée par la fumée autour, z = point de sortie
vec3 beam (vec2 p, vec2 o, float ang)
{
    vec2 dir = vec2 (sin (ang), cos (ang));
    vec2 rel = p - o;
    float along = dot (rel, dir);
    float src = exp (-length (rel) / (3.0 * px));
    if (along <= 0.0)
        return vec3 (0.0, 0.0, src);
    float perp = abs (rel.x * dir.y - rel.y * dir.x);
    float w = px * (0.75 + 1.1 * along);                // le faisceau s'ouvre un peu en approchant
    float core = exp (-perp * perp / (w * w)) * (0.75 / (0.75 + 1.1 * along));
    float scat = exp (-perp / (0.010 + 0.035 * along)) / (1.0 + 1.5 * along);
    return vec3 (core, scat, src);
}

void main()
{
    float aspect = uRes.x / uRes.y;
    vec2 p = (vUv - 0.5) * vec2 (aspect, 1.0) * 2.0;
    px = 2.0 / uRes.y;
    float hz = haze (p);
    float energy = 1.0 - uCalm;
    // Poursuite : en 2e moitié de phrase, quand ça joue, un faisceau sur deux, qui alterne à chaque temps
    float chaseOn = energy * step (8.0, uPhrase) * (1.0 - uDrop);
    float beatParity = mod (floor (uPhrase), 2.0);

    vec3 acc = vec3 (0.0);
    float sheet = 0.0; // lumière en nappe (figures 3 et 4)

    if (uPattern < 0.5)          // ÉVENTAIL depuis la régie : s'ouvre / se ferme sur 4 mesures, penche sur 2
    {
        vec2 o = vec2 (0.0, -0.18);
        float spread = mix (0.9, 2.5, 0.5 + 0.5 * swing (16.0, 0.75)) + 0.9 * uDrop;
        float centre = 0.38 * swing (8.0, 0.0) * (1.0 - 0.6 * uCalm);
        for (int i = 0; i < 9; i++)
        {
            float fi = float (i);
            float on = 1.0 - 0.8 * chaseOn * abs (mod (fi, 2.0) - beatParity);
            acc += beam (p, o, centre + (fi / 8.0 - 0.5) * spread) * on;
        }
    }
    else if (uPattern < 1.5)     // QUATRE TÊTES sur le pont, faisceaux serrés qui ondulent en vague
    {
        float span = min (aspect, 1.9) * 0.78;
        for (int h = 0; h < 4; h++)
        {
            float fh = float (h);
            vec2 o = vec2 ((fh / 3.0 - 0.5) * 2.0 * span, -0.3);
            float mirror = fh < 1.5 ? -1.0 : 1.0;
            // 1re moitié : vague qui traverse les têtes ; 2e moitié : en miroir (les faisceaux se croisent)
            float wave = mix (swing (4.0, -fh * 0.12), mirror * swing (4.0, 0.0), step (8.0, uPhrase));
            float a0 = 0.62 * wave * (1.0 - 0.5 * uCalm);
            float on = 1.0 - 0.8 * chaseOn * abs (mod (fh, 2.0) - beatParity);
            for (int k = 0; k < 3; k++)
                acc += beam (p, o, a0 + (float (k) - 1.0) * (0.12 + 0.1 * uDrop)) * on;
        }
    }
    else if (uPattern < 2.5)     // CROISEMENT depuis les deux coins bas, en ciseaux sur 2 mesures
    {
        for (int s = 0; s < 2; s++)
        {
            float side = s == 0 ? -1.0 : 1.0;
            vec2 o = vec2 (side * aspect * 0.96, -1.02);
            float sc = 0.22 * swing (8.0, side * 0.25);
            for (int k = 0; k < 5; k++)
            {
                float fk = float (k);
                float on = 1.0 - 0.8 * chaseOn * abs (mod (fk, 2.0) - beatParity);
                acc += beam (p, o, -side * (0.18 + 0.16 * fk + sc)) * on;
            }
        }
    }
    else if (uPattern < 3.5)     // NAPPE : plafond de lumière au-dessus du public, qui ondule lentement
    {
        vec2 o = vec2 (0.0, -0.12 + 0.12 * swing (16.0, 0.0));
        float tilt = 0.10 * swing (8.0, 0.25);
        vec2 rel = p - o;
        vec2 nrm = vec2 (-sin (tilt), cos (tilt));
        // ondulation : plus marquée loin du bord (perspective), lente
        float s = dot (rel, nrm);
        float ripple = 0.06 * s * sin (rel.x * 2.6 - uBeat * TAU / 8.0) + 0.025 * s * sin (rel.x * 5.3 + uBeat * TAU / 16.0);
        s += ripple;
        float above = smoothstep (-px, px, s);
        // la nappe est faite d'un faisceau qui balaie très vite : de fines stries qui partent de la source
        float ang = atan (rel.x, rel.y);
        float striae = 0.88 + 0.12 * sin (ang * 70.0 + 3.0 * noise (vec2 (ang * 6.0, uTime * 0.2)));
        sheet += above * exp (-s * 1.7) * 0.55 * striae;
        // le bord, vu par la tranche : une ligne très nette
        acc.x += exp (-s * s / (px * px * 2.2)) * 1.4;
        acc.y += exp (-abs (s) / 0.03) * 0.5;
        acc.z += exp (-length (rel) / (3.0 * px));
    }
    else                         // TUNNEL : cône de lumière tourné vers le public, qui tourne lentement
    {
        vec2 o = vec2 (0.0, 0.06);
        vec2 rel = p - o;
        float r = length (rel);
        float ang = atan (rel.x, rel.y);
        // paroi du cône : lumière continue, striée par la fumée dans le sens des rayons
        float rot = ang + uBeat * TAU / 64.0;
        // bruit lu sur le cercle (cos, sin) : pas de couture, et il « coule » vers nous avec r
        float streak = fbm (vec2 (cos (rot), sin (rot)) * 2.6 + vec2 (0.0, r * 0.9 - uTime * 0.22));
        streak = 0.35 + 0.9 * streak * streak;
        // le cône respire : son ouverture suit un balancier de 4 mesures
        float open = 0.55 + 0.35 * (0.5 + 0.5 * swing (16.0, 0.0)) + 0.4 * uDrop;
        float wall = exp (-abs (r - open) / (0.05 + 0.25 * r)) * smoothstep (0.02, 0.3, r);
        sheet += wall * streak * 0.9;
        // bord net du cône (là où il traverse la nappe de fumée la plus dense)
        float edge = (r - open) / (px * (1.2 + 1.5 * open)); // pas de pow() : base négative = indéfini en GLSL
        acc.x += exp (-edge * edge) * 0.6 * smoothstep (0.3, 1.1, streak);
        acc.z += exp (-r / (3.0 * px));
        // à chaque mesure, un anneau plus fin traverse le cône vers nous
        float ph = fract (uBeat / 4.0);
        float ringR = 0.05 + 2.2 * ph * ph;
        sheet += exp (-abs (r - ringR) / (0.01 + 0.04 * ringR)) * 0.5 * (1.0 - ph) * streak;
    }

    // Couleur : une couleur pure de la palette (normalisée), la deuxième pour les accents
    vec3 c1 = uAlt > 0.5 ? uCol2 : uCol1;
    vec3 c2 = uAlt > 0.5 ? uCol1 : uCol2;
    vec3 L = c1 / max (max (c1.r, c1.g), max (c1.b, 0.05));
    vec3 L2 = c2 / max (max (c2.r, c2.g), max (c2.b, 0.05));
    L = mix (L, L2, 0.5 * uDrop);

    float pump = (0.85 + 0.25 * uMove + 0.5 * uDrop) * uEnv;
    // On ne voit le faisceau que là où il y a de la fumée
    float vis = 0.18 + 2.2 * hz;
    float I = (acc.x * 2.4 * vis + acc.y * 0.4 * vis + sheet * vis * 0.6) * pump;
    vec3 col = L * I;
    // Cœur saturé : vire au blanc quand il est très intense (comme sur une photo)
    col += vec3 (0.55) * max (acc.x * pump - 0.55, 0.0);
    // Sortie des projecteurs : point blanc très net + petite lueur colorée
    col += (vec3 (0.9) + 0.6 * L) * acc.z * 1.2 * uEnv;
    // Fumée éclairée par l'ensemble du show : très discrète, plus forte au kick et sur le sub
    col += L * hz * 0.06 * (0.4 + 0.6 * uSub + 0.8 * uFlash) * uEnv;
    // Courbe douce : les intensités fortes saturent sans « brûler » en aplats
    col = 1.0 - exp (-col * 1.25);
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
uniform float uSat, uContrast, uColFx; // COULEUR
uniform float uBlur, uBlurMode; // BLUR : 0 MOTION, 1 KICK (radial), 2 BASS (doux)
uniform float uTime, uMove, uFlash, uGain, uSub, uBass, uMid, uHigh, uAir;
uniform vec3 uCol1, uCol2, uCol3;

// COULEUR : N&B / SEPIA / NEGATIF / DUOTONE, puis saturation et contraste (1 = inchangé)
vec3 grade (vec3 col)
{
    float l = dot (col, vec3 (0.299, 0.587, 0.114));
    if (uColFx > 3.5)
        col = mix (uCol1 * 0.55, uCol3 * 1.1, smoothstep (0.04, 0.92, l));  // DUOTONE : ombres et clairs aux couleurs de la palette
    else if (uColFx > 2.5)
        col = vec3 (1.0) - clamp (col, 0.0, 1.0);                         // NEGATIF
    else if (uColFx > 1.5)
        col = l * vec3 (1.08, 0.86, 0.62) + vec3 (0.03, 0.015, 0.0);      // SEPIA
    else if (uColFx > 0.5)
        col = vec3 (l);                                                   // N&B
    l = dot (col, vec3 (0.299, 0.587, 0.114));
    col = max (mix (vec3 (l), col, uSat), 0.0);
    return max ((col - 0.5) * uContrast + 0.5, 0.0);
}
bool graded() { return uColFx > 0.5 || abs (uSat - 1.0) > 0.002 || abs (uContrast - 1.0) > 0.002; }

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

// L'image (ou le clip) avec son effet, et la transition vers la suivante
vec3 shade (vec2 p, float screenAsp)
{
    vec3 a = effect (uImgA, uAspA, uFx, p, screenAsp);
    if (uMix < 0.999)
        return mix (effect (uImgB, uAspB, uFxB, p, screenAsp), a, uMix);
    return a;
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
    vec3 col = shade (p, screenAsp);
    // BLUR : 10 prises de vue décalées, moyennées
    if (uBlur > 0.001)
    {
        vec2 step2 = vec2 (0.0);
        float radial = 0.0, disc = 0.0;
        if (uBlurMode < 0.5)
        {
            // MOTION : traînée dans une direction qui tourne lentement, plus longue quand la musique pousse
            float ang = uTime * 0.35;
            step2 = vec2 (cos (ang), sin (ang)) * uBlur * (0.05 + 0.08 * uMove);
        }
        else if (uBlurMode < 1.5)
            radial = uBlur * (0.05 + 0.22 * uFlash);   // KICK : flou radial qui « aspire » vers le centre sur le kick
        else
            disc = uBlur * (0.012 + 0.045 * uBass);      // BASS : flou doux qui respire avec les basses
        vec3 acc = col;
        for (int i = 1; i < 10; ++i)
        {
            float t = float (i) / 9.0;
            vec2 q = p;
            if (uBlurMode < 0.5)
                q = p + step2 * (t - 0.5);
            else if (uBlurMode < 1.5)
                q = p * (1.0 - radial * t);
            else
            {
                float a2 = float (i) * 2.39996;            // spirale dorée
                q = p + vec2 (cos (a2), sin (a2)) * disc * sqrt (t);
            }
            acc += shade (q, screenAsp);
        }
        col = acc / 10.0;
    }
    // TINT : la lumière de l'image (ou du clip) repeinte avec la palette, comme les lumières DMX
    if (uTint > 0.001)
        col = mix (col, pal (dot (col, vec3 (0.299, 0.587, 0.114))) * 1.25, uTint);
    if (graded())
        col = grade (col);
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
uniform float uSat, uContrast, uColFx; // COULEUR
uniform vec3 uCol1, uCol2, uCol3;

// COULEUR : N&B / SEPIA / NEGATIF / DUOTONE, puis saturation et contraste (1 = inchangé)
vec3 grade (vec3 col)
{
    float l = dot (col, vec3 (0.299, 0.587, 0.114));
    if (uColFx > 3.5)
        col = mix (uCol1 * 0.55, uCol3 * 1.1, smoothstep (0.04, 0.92, l));  // DUOTONE : ombres et clairs aux couleurs de la palette
    else if (uColFx > 2.5)
        col = vec3 (1.0) - clamp (col, 0.0, 1.0);                         // NEGATIF
    else if (uColFx > 1.5)
        col = l * vec3 (1.08, 0.86, 0.62) + vec3 (0.03, 0.015, 0.0);      // SEPIA
    else if (uColFx > 0.5)
        col = vec3 (l);                                                   // N&B
    l = dot (col, vec3 (0.299, 0.587, 0.114));
    col = max (mix (vec3 (l), col, uSat), 0.0);
    return max ((col - 0.5) * uContrast + 0.5, 0.0);
}
bool graded() { return uColFx > 0.5 || abs (uSat - 1.0) > 0.002 || abs (uContrast - 1.0) > 0.002; }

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
    if (graded() && c.a > 0.001)
        rgb = grade (rgb / c.a) * c.a;             // couleurs prémultipliées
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

// --- BOUNCE : un logo / texte / image qui rebondit sur les bords de l'écran -----------------
// Le logo et le texte sont blancs sur fond transparent : ils prennent la couleur du rebond (uColour).
// Une image garde ses couleurs (teintée par TINT) dans un cadre lumineux. Bonus de coin : ondes et
// rayons arc-en-ciel qui partent du coin touché, logo arc-en-ciel pendant deux secondes.
inline const char* bounceFragment = R"(
varying vec2 vUv;
uniform vec2 uRes;
uniform float uTime, uMove, uFlash, uGain;
uniform vec3 uCol1, uCol2, uCol3;
uniform sampler2D uImg;
uniform vec2 uPos, uHalf;        // centre et demi-taille (unités : hauteur d'écran = 2)
uniform vec4 uCrop;              // partie utile de la texture (x0, y0, x1, y1)
uniform vec3 uColour;            // couleur du rebond
uniform float uMode;             // 0 : logo / texte (blanc) ; 1 : image
uniform float uTintAmt;          // image : part de la couleur de la palette
uniform float uRainbow;          // bonus de coin : 1 -> 0
uniform vec2 uCorner;            // coin touché
uniform float uCornerAge;        // secondes depuis le coin
uniform float uHitGlow;          // éclat bref à chaque rebond

vec3 hue3 (float h) { return clamp (abs (fract (h + vec3 (0.0, 0.6667, 0.3333)) * 6.0 - 3.0) - 1.0, 0.0, 1.0); }

float alphaAt (vec2 uv)
{
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) return 0.0;
    return texture2D (uImg, uv).a;
}

void main()
{
    float asp = uRes.x / uRes.y;
    vec2 p = (vUv - 0.5) * 2.0 * vec2 (asp, 1.0);
    vec2 local = (p - uPos) / uHalf;          // -1..1 dans le cadre de l'objet
    vec2 uv = mix (uCrop.xy, uCrop.zw, local * 0.5 + 0.5);
    vec3 col = vec3 (0.0);

    // Couleur du moment : celle du rebond, ou l'arc-en-ciel du bonus de coin (qui défile en travers du logo)
    vec3 tint = mix (uColour, hue3 (uTime * 0.9 + local.x * 0.25 - local.y * 0.15), clamp (uRainbow, 0.0, 1.0));
    float boost = 1.0 + 0.45 * uFlash + 0.35 * uHitGlow;

    if (uMode < 0.5)
    {
        float a = alphaAt (uv);
        // Halo : l'alpha autour du point (8 directions, deux distances), plus large sur le kick
        vec2 perUnit = (uCrop.zw - uCrop.xy) / (2.0 * uHalf); // une unité d'écran en coordonnées de texture
        float r = 0.012 + 0.012 * uMove + 0.01 * uHitGlow;
        float halo = 0.0;
        for (int i = 0; i < 8; ++i)
        {
            float ang = float (i) * 0.7854;
            vec2 o = vec2 (cos (ang), sin (ang)) * r * perUnit;
            halo += alphaAt (uv + o);
            halo += alphaAt (uv + o * 2.6) * 0.5;
        }
        halo /= 12.0;
        col = tint * a * boost + tint * halo * (0.35 + 0.4 * uMove) * (1.0 - a);
    }
    else
    {
        vec2 q = abs (local);
        if (q.x <= 1.0 && q.y <= 1.0)
        {
            vec3 img = texture2D (uImg, uv).rgb;
            float lum = dot (img, vec3 (0.299, 0.587, 0.114));
            col = mix (img, tint * lum * 1.35, uTintAmt) * boost;
            // liseré de la couleur du rebond
            float edge = smoothstep (0.94, 0.995, max (q.x, q.y));
            col = mix (col, tint * 1.2, edge * 0.85);
        }
        else
        {
            vec2 d = max (q - 1.0, 0.0) * uHalf;
            col = tint * exp (-length (d) * (28.0 - 12.0 * uMove)) * (0.45 + 0.4 * uHitGlow);
        }
    }

    // Bonus de coin : trois ondes et des rayons qui partent du coin
    if (uCornerAge < 2.5)
    {
        vec2 dc = p - uCorner;
        float rr = length (dc);
        float fade = 1.0 - uCornerAge / 2.5;
        float bonus = 0.0;
        for (int k = 0; k < 3; ++k)
        {
            float R = uCornerAge * 2.4 - float (k) * 0.28;
            if (R > 0.0)
            {
                float x = (rr - R) / (0.025 + 0.02 * R);
                bonus += exp (-x * x) * (1.0 - float (k) * 0.25);
            }
        }
        float ang = atan (dc.y, dc.x);
        float rays = pow (abs (sin (ang * 9.0 + uCornerAge * 3.0)), 30.0) * exp (-rr * 0.9) * smoothstep (0.0, 0.25, uCornerAge * 2.0);
        vec3 bc = hue3 (ang * 0.4 + rr * 0.5 - uCornerAge);
        col += bc * (bonus * 0.9 + rays * 0.6) * fade * fade;
    }
    gl_FragColor = vec4 (col * uGain * 1.25, 1.0);
}
)";
// --- TRANSITION : l'image d'avant par-dessus la nouvelle (fondu, volet, iris) ou un éclair blanc ---
// uAmount : 1 au début (tout l'ancien), 0 à la fin. uMode : 1 fondu, 3 volet, 4 iris, 5 éclair.
inline const char* transitionFragment = R"(
varying vec2 vUv;
uniform sampler2D uOld;
uniform vec2 uRes;
uniform float uAmount, uMode, uSafe;
void main()
{
    float a = clamp (uAmount, 0.0, 1.0);
    vec3 old = texture2D (uOld, vUv).rgb;
    float alpha = a * a * (3.0 - 2.0 * a); // départ et arrivée en douceur
    if (uMode > 4.5)
    {
        // Éclair blanc qui retombe (moins fort avec FLASH SAFE)
        gl_FragColor = vec4 (vec3 (1.0), a * a * (uSafe > 0.5 ? 0.55 : 0.95));
        return;
    }
    if (uMode > 3.5)
    {
        // Iris : la nouvelle image s'ouvre depuis le centre, bord lumineux
        vec2 p = (vUv - 0.5) * vec2 (uRes.x / uRes.y, 1.0);
        float R = (1.0 - a) * (0.62 * length (vec2 (uRes.x / uRes.y, 1.0)) + 0.06);
        float d = length (p) - R;
        alpha = smoothstep (-0.02, 0.02, d);
        old += vec3 (1.0) * exp (-d * d * 900.0) * 0.6 * (1.0 - alpha * 0.5);
    }
    else if (uMode > 2.5)
    {
        // Volet en biais, de gauche à droite
        float x = vUv.x * 0.85 + vUv.y * 0.15;
        float edge = (1.0 - a) * 1.1 - 0.05;
        alpha = smoothstep (edge - 0.015, edge + 0.015, x);
        float e = (x - edge) * 70.0; // pow() d'une base négative : indéfini sur certaines cartes
        old += vec3 (1.0) * exp (-e * e) * 0.5;
    }
    gl_FragColor = vec4 (old, alpha);
}
)";

// --- RUBANS : rubans de néon en 3D qui ondulent avec la basse, se tordent et s'épaississent au kick ---
inline const char* ribbonsFragment = R"(
varying vec2 vUv;
uniform vec2 uRes;
uniform float uTime, uMove, uFlash, uGain;
uniform float uSub, uBass, uMid, uHigh, uAir;
uniform vec3 uCol1, uCol2, uCol3;
uniform float uPhase, uSwing, uCount, uDrop;

vec3 ribbonColour (float i)
{
    float k = mod (i, 3.0);
    return k < 0.5 ? uCol1 : (k < 1.5 ? uCol2 : uCol3);
}

void main()
{
    float aspect = uRes.x / uRes.y;
    vec2 p = (vUv - 0.5) * vec2 (aspect, 1.0);
    vec3 col = vec3 (0.0);
    for (int n = 0; n < 7; ++n)
    {
        float i = float (n);
        if (i >= uCount)
            break;
        float depth = 0.55 + 0.45 * fract (i * 0.618 + 0.1);         // rubans plus ou moins loin
        float x = p.x / depth;
        float t = uPhase * (0.8 + 0.15 * i) + i * 1.9;
        float amp = (0.10 + 0.22 * uBass + 0.12 * uSwing) / depth;
        float y = amp * sin (x * (1.4 + 0.25 * i) + t)
                + 0.06 * sin (x * 3.7 - t * 1.3 + i) * (0.5 + uMid)
                + (i - (uCount - 1.0) * 0.5) * 0.11 * (1.0 - 0.6 * uDrop);
        y *= depth;
        float twist = cos (x * (1.1 + 0.1 * i) + t * 0.7 + i * 2.1);  // le ruban se tord : on voit sa face, puis sa tranche
        float w = (0.004 + 0.05 * abs (twist) * (1.0 + 0.8 * uMove)) * depth;
        float d = abs (p.y - y);
        float face = smoothstep (w, w * 0.55, d) * (0.25 + 0.75 * abs (twist));
        float k = (d - w) / (0.0025 + 0.002 * uHigh);
        float edge = exp (-k * k) * 0.9;
        float glow = 0.006 * depth / (d + 0.01);
        vec3 c = ribbonColour (i);
        float shimmer = 0.75 + 0.25 * sin (x * 18.0 - t * 4.0) * uHigh;
        col += c * (face * 0.55 * shimmer + edge * (0.6 + 0.8 * uFlash) + glow * (0.35 + 0.6 * uSub)) * (0.45 + 0.55 * depth);
    }
    // léger voile de fond
    col += uCol1 * 0.03 * (1.0 - length (p) * 0.6);
    gl_FragColor = vec4 (col * uGain, 1.0);
}
)";

// --- FAISCEAUX : faisceaux de lumière dans la fumée, partis d'un pont en haut de l'écran.
// Avec des lumières DMX dans Prism Live, ce sont les vraies lyres et PAR (couleur, niveau, pan, tilt) ;
// sinon des faisceaux virtuels qui bougent au tempo. uBeam[i] = (x d'origine, angle, ouverture, niveau).
inline const char* beamsFragment = R"(
varying vec2 vUv;
uniform vec2 uRes;
uniform float uTime, uMove, uFlash, uGain;
uniform float uSub, uBass, uMid, uHigh, uAir;
uniform vec3 uCol1, uCol2, uCol3;
uniform vec4 uBeam[12];
uniform vec3 uBeamCol[12];
uniform float uBeamCount, uHaze;

float hash (vec2 p) { return fract (sin (dot (p, vec2 (127.1, 311.7))) * 43758.5453); }
float noise (vec2 p)
{
    vec2 i = floor (p), f = fract (p);
    f = f * f * (3.0 - 2.0 * f);
    return mix (mix (hash (i), hash (i + vec2 (1.0, 0.0)), f.x), mix (hash (i + vec2 (0.0, 1.0)), hash (i + vec2 (1.0, 1.0)), f.x), f.y);
}
float smoke (vec2 p)
{
    float v = 0.0, a = 0.5;
    for (int k = 0; k < 4; ++k)
    {
        v += a * noise (p);
        p = p * 2.03 + vec2 (1.7, -0.6);
        a *= 0.5;
    }
    return v;
}

void main()
{
    float aspect = uRes.x / uRes.y;
    vec2 p = vec2 ((vUv.x - 0.5) * aspect, vUv.y);   // y : 0 en bas, 1 en haut
    // Fumée qui monte doucement : les faisceaux ne se voient que là où il y en a
    float haze = smoke (vec2 (p.x * 1.6, p.y * 1.3 - uTime * 0.05) + vec2 (uTime * 0.03, 0.0));
    haze = mix (1.0, 0.35 + 1.1 * haze, uHaze);
    vec3 col = vec3 (0.0);
    for (int n = 0; n < 12; ++n)
    {
        if (float (n) >= uBeamCount)
            break;
        vec4 b = uBeam[n];
        vec2 o = vec2 ((b.x - 0.5) * aspect, 1.02);
        vec2 dir = vec2 (sin (b.y), -cos (b.y));
        vec2 q = p - o;
        float along = dot (q, dir);
        if (along <= 0.0)
            continue;
        float across = abs (q.x * dir.y - q.y * dir.x);
        float width = 0.012 + along * b.z;
        float core = exp (-pow (across / width, 2.0) * 2.2);
        float fall = 1.0 / (1.0 + along * 0.9);
        col += uBeamCol[n] * b.w * core * fall * haze * 1.5;
        // tache au sol / sur le public
        vec2 hit = o + dir * ((o.y + 0.02) / max (0.05, -dir.y));
        float spot = exp (-pow (length ((p - hit) * vec2 (1.0, 3.0)) / (0.05 + 0.3 * b.z), 2.0));
        col += uBeamCol[n] * b.w * spot * 0.35;
        // lentille de l'appareil
        col += uBeamCol[n] * b.w * exp (-length (q) * 60.0) * 1.5;
    }
    // un peu de lumière diffuse dans la fumée
    col += (uCol1 * 0.04 + uCol2 * 0.02) * haze * (0.4 + uSub);
    gl_FragColor = vec4 (col * uGain, 1.0);
}
)";
} // namespace prism::shaders
