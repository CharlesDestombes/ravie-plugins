#!/usr/bin/env python3
"""Tests de non-régression du son des plugins RAVIE.

Lance chaque outil tools/render-* (voir cases.json), vérifie que ses auto-tests
passent, puis compare chaque WAV rendu à une "empreinte" de référence
(references/<cas>.json) : niveau RMS tranche par tranche, crête, spectre en
tiers d'octave et largeur stéréo. On ne compare pas les échantillons un par un,
car Windows (MSVC) et Linux (GCC) ne calculent pas les flottants exactement pareil :
on tolère de petits écarts, mais un son qui change vraiment fait échouer la CI.

Usage :
  python tools/audio-regression/check.py --build build            # vérifie
  python tools/audio-regression/check.py --build build --update   # réécrit les références
  python tools/audio-regression/check.py --build build --only hammer-presets

Dépendance : numpy.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
import wave
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
REF_DIR = HERE / "references"

SEGMENT_S = 0.25          # durée d'une tranche pour l'enveloppe RMS
SILENCE_DB = -60.0        # en dessous, une tranche (ou bande) est considérée muette
FLOOR_DB = -140.0

# Tolérances par défaut (surchargeables par cas dans cases.json, clé "tolerance")
DEFAULT_TOL = {
    "segment_rms_db": 1.0,   # écart max d'une tranche de 250 ms
    "peak_db": 1.0,          # écart max de la crête du fichier
    "band_db": 1.5,          # écart max d'une bande de tiers d'octave
    "side_db": 2.0,          # écart max du rapport side / mid (largeur stéréo)
    "frames": 0,             # écart max de durée, en échantillons
}

# Motifs qui signalent un auto-test raté dans la sortie console des outils
FAIL_PATTERN = re.compile(r"\bECHEC\b|\bECHECS\b|\bFAIL(ED)?\b|!! NaN")

THIRD_OCTAVES = [31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000,
                 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000]


# --- Lecture WAV ---------------------------------------------------------------

def read_wav(path: Path) -> tuple[np.ndarray, int]:
    """Renvoie (échantillons [frames, canaux] en float64 dans [-1, 1], fréquence)."""
    with wave.open(str(path), "rb") as w:
        ch, width, sr, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
        x = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16))
        x = np.where(x & 0x800000, x - 0x1000000, x).astype(np.float64) / 8388608.0
    elif width == 2:
        x = np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0
    elif width == 4:
        x = np.frombuffer(raw, dtype="<i4").astype(np.float64) / 2147483648.0
    else:
        raise ValueError(f"{path}: format WAV non géré ({width * 8} bits)")
    return x.reshape(-1, ch), sr


def db(x: np.ndarray | float) -> np.ndarray | float:
    return np.maximum(20.0 * np.log10(np.maximum(np.abs(x), 1e-12)), FLOOR_DB)


# --- Empreinte -----------------------------------------------------------------

def fingerprint(path: Path) -> dict:
    x, sr = read_wav(path)
    frames, chans = x.shape
    seg = max(1, int(SEGMENT_S * sr))

    segments = []
    for c in range(chans):
        col = x[:, c]
        n = (frames + seg - 1) // seg
        rms = [float(np.sqrt(np.mean(col[i * seg:(i + 1) * seg] ** 2))) for i in range(n)]
        segments.append([round(float(v), 2) for v in db(np.array(rms))])

    mid = x.mean(axis=1)
    side = (x[:, 0] - x[:, 1]) * 0.5 if chans > 1 else np.zeros_like(mid)

    # Spectre moyen (Welch, fenêtre de Hann 8192) regroupé en tiers d'octave
    nfft = 8192
    win = np.hanning(nfft)
    spec = np.zeros(nfft // 2 + 1)
    hop = nfft // 2
    count = 0
    padded = mid if len(mid) >= nfft else np.pad(mid, (0, nfft - len(mid)))
    for start in range(0, len(padded) - nfft + 1, hop):
        spec += np.abs(np.fft.rfft(padded[start:start + nfft] * win)) ** 2
        count += 1
    spec /= max(count, 1)
    freqs = np.fft.rfftfreq(nfft, 1.0 / sr)
    norm = (win.sum() ** 2) / 2.0
    bands = []
    for fc in THIRD_OCTAVES:
        lo, hi = fc / 2 ** (1 / 6), fc * 2 ** (1 / 6)
        sel = (freqs >= lo) & (freqs < hi)
        p = spec[sel].sum() / norm if sel.any() else 0.0
        bands.append(round(float(10.0 * np.log10(max(p, 1e-14))), 2))

    mid_rms = float(np.sqrt(np.mean(mid ** 2))) if frames else 0.0
    side_rms = float(np.sqrt(np.mean(side ** 2))) if frames else 0.0

    pcm = np.round(x * 8388608.0).astype(np.int32)
    return {
        "sample_rate": sr,
        "channels": chans,
        "frames": frames,
        "peak_db": round(float(db(np.max(np.abs(x)) if frames else 0.0)), 2),
        "rms_db": round(float(db(np.sqrt(np.mean(x ** 2)) if frames else 0.0)), 2),
        "side_to_mid_db": round(float(db(side_rms) - db(mid_rms)), 2),
        "bands_hz": THIRD_OCTAVES,
        "bands_db": bands,
        "segment_s": SEGMENT_S,
        "segments_db": segments,
        # Purement informatif : change au moindre bit (et d'un compilateur à l'autre)
        "sha256": hashlib.sha256(pcm.tobytes()).hexdigest(),
    }


def compare(ref: dict, new: dict, tol: dict) -> tuple[list[str], list[str]]:
    """Renvoie (erreurs, remarques)."""
    errs, notes = [], []
    if ref["sample_rate"] != new["sample_rate"] or ref["channels"] != new["channels"]:
        errs.append(f"format {ref['sample_rate']} Hz / {ref['channels']} canaux -> "
                    f"{new['sample_rate']} Hz / {new['channels']} canaux")
        return errs, notes
    if abs(ref["frames"] - new["frames"]) > tol["frames"]:
        errs.append(f"durée {ref['frames'] / ref['sample_rate']:.3f} s -> {new['frames'] / new['sample_rate']:.3f} s")

    d = new["peak_db"] - ref["peak_db"]
    if abs(d) > tol["peak_db"]:
        errs.append(f"crête {ref['peak_db']:.2f} -> {new['peak_db']:.2f} dBFS ({d:+.2f} dB)")

    worst = (0.0, None)
    for c, (rs, ns) in enumerate(zip(ref["segments_db"], new["segments_db"])):
        for i, (a, b) in enumerate(zip(rs, ns)):
            if max(a, b) < SILENCE_DB:
                continue
            if abs(b - a) > abs(worst[0]):
                worst = (b - a, (c, i, a, b))
    if worst[1] and abs(worst[0]) > tol["segment_rms_db"]:
        c, i, a, b = worst[1]
        t = i * ref["segment_s"]
        errs.append(f"niveau à {t:.2f} s (canal {c + 1}) : {a:.1f} -> {b:.1f} dB ({b - a:+.2f} dB)")

    worst = (0.0, None)
    for fc, a, b in zip(ref["bands_hz"], ref["bands_db"], new["bands_db"]):
        if max(a, b) < SILENCE_DB - 20:
            continue
        if abs(b - a) > abs(worst[0]):
            worst = (b - a, (fc, a, b))
    if worst[1] and abs(worst[0]) > tol["band_db"]:
        fc, a, b = worst[1]
        errs.append(f"spectre autour de {fc:g} Hz : {a:.1f} -> {b:.1f} dB ({b - a:+.2f} dB)")

    if ref["channels"] > 1:
        a, b = ref["side_to_mid_db"], new["side_to_mid_db"]
        if max(a, b) > -50 and abs(b - a) > tol["side_db"]:
            errs.append(f"largeur stéréo (side/mid) {a:.1f} -> {b:.1f} dB")

    if not errs and ref.get("sha256") != new.get("sha256"):
        notes.append("échantillons différents de la référence, mais dans la tolérance")
    return errs, notes


# --- Exécution des cas -----------------------------------------------------------

def find_tool(build: Path, name: str) -> Path | None:
    exe = name + (".exe" if os.name == "nt" else "")
    hits = [p for p in build.glob(f"**/{name}_artefacts/**/{exe}") if p.is_file()]
    # Préfère Release si plusieurs configurations ont été compilées
    hits.sort(key=lambda p: ("Release" not in p.parts, len(p.parts)))
    return hits[0] if hits else None


def run_case(case: dict, build: Path, work: Path, update: bool, timeout: int) -> tuple[bool, list[str]]:
    lines: list[str] = []
    tool = find_tool(build, case["tool"])
    if tool is None:
        return False, [f"outil {case['tool']} introuvable dans {build} (compiler avec -DRAVIE_BUILD_TOOLS=ON)"]

    cwd = work / "runs" / case["name"]
    shutil.rmtree(cwd, ignore_errors=True)
    cwd.mkdir(parents=True)
    cmd = [str(tool)] + case.get("args", [])

    t0 = time.time()
    try:
        proc = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, errors="replace", timeout=timeout)
    except subprocess.TimeoutExpired:
        return False, [f"délai dépassé ({timeout} s)"]
    log = proc.stdout + proc.stderr
    (cwd / "console.txt").write_text(log, encoding="utf-8")
    lines.append(f"{' '.join(case.get('args', []))} -> code {proc.returncode} en {time.time() - t0:.1f} s")

    ok = True
    expected_code = case.get("exit_code", 0)
    if proc.returncode != expected_code:
        ok = False
        lines.append(f"code de sortie {proc.returncode} (attendu {expected_code})")
    bad = [l for l in log.splitlines() if FAIL_PATTERN.search(l)]
    if bad and not case.get("ignore_fail_words"):
        ok = False
        lines += ["auto-test : " + l.strip() for l in bad[:10]]

    tol = {**DEFAULT_TOL, **case.get("tolerance", {})}
    ref_path = REF_DIR / f"{case['name']}.json"
    refs = json.loads(ref_path.read_text(encoding="utf-8")) if ref_path.exists() else {}
    new_refs = {}
    for wav in case.get("wavs", []):
        f = cwd / wav
        if not f.exists():
            ok = False
            lines.append(f"{wav} : fichier non produit")
            continue
        fp = fingerprint(f)
        new_refs[wav] = fp
        if update:
            continue
        if wav not in refs:
            ok = False
            lines.append(f"{wav} : pas de référence (lancer avec --update puis committer references/)")
            continue
        errs, notes = compare(refs[wav], fp, tol)
        if errs:
            ok = False
        lines += [f"{wav} : {e}" for e in errs] + [f"{wav} : ({n})" for n in notes]
        if not errs:
            lines.append(f"{wav} : son conforme ({fp['frames'] / fp['sample_rate']:.1f} s, crête {fp['peak_db']:.1f} dBFS)")

    # Empreintes du rendu actuel, à recopier dans references/ si le changement de son est voulu
    if new_refs:
        cand = work / "new-references"
        cand.mkdir(parents=True, exist_ok=True)
        (cand / f"{case['name']}.json").write_text(json.dumps(new_refs, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")

    if update and new_refs and ok:
        REF_DIR.mkdir(exist_ok=True)
        ref_path.write_text(json.dumps(new_refs, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
        lines.append(f"référence écrite : {ref_path.relative_to(HERE)}")
    elif update and not ok:
        lines.append("référence NON écrite : l'outil a échoué")
    return ok, lines


def start_virtual_display() -> list[subprocess.Popen]:
    """Sous Linux sans écran : lance Xvfb + un gestionnaire de fenêtres (openbox).
    Plusieurs outils ouvrent l'interface (captures, undo / A-B) et Prism ouvre une vraie
    fenêtre OpenGL plein écran, qui plante sous X sans gestionnaire de fenêtres."""
    if not sys.platform.startswith("linux") or os.environ.get("DISPLAY") or not shutil.which("Xvfb"):
        return []
    disp = ":97"
    procs = [subprocess.Popen(["Xvfb", disp, "-screen", "0", "1920x1080x24", "-nolisten", "tcp"],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)]
    os.environ["DISPLAY"] = disp
    time.sleep(1.0)
    if shutil.which("openbox"):
        procs.append(subprocess.Popen(["openbox"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
        time.sleep(1.0)
    else:
        print("attention : openbox absent, les tests de fenêtre de Prism risquent d'échouer")
    return procs


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", default="build", help="dossier de build CMake (avec RAVIE_BUILD_TOOLS=ON)")
    ap.add_argument("--work", default=None, help="dossier où écrire les rendus (défaut : <build>/audio-regression)")
    ap.add_argument("--update", action="store_true", help="réécrire les références au lieu de comparer")
    ap.add_argument("--only", action="append", help="ne lancer que ce(s) cas (nom ou préfixe)")
    ap.add_argument("--timeout", type=int, default=600)
    a = ap.parse_args()

    build = Path(a.build).resolve()
    work = Path(a.work).resolve() if a.work else build / "audio-regression"
    cases = json.loads((HERE / "cases.json").read_text(encoding="utf-8"))["cases"]
    if a.only:
        cases = [c for c in cases if any(c["name"].startswith(o) for o in a.only)]

    summary = ["| Cas | Résultat | Détails |", "|---|---|---|"]
    failures = known = 0
    display = start_virtual_display()
    try:
        for case in cases:
            print(f"=== {case['name']}", flush=True)
            ok, lines = run_case(case, build, work, a.update, a.timeout)
            # Échec connu (bug signalé, pas encore corrigé) : affiché, mais ne bloque pas la CI
            allowed = (not ok) and case.get("known_failure")
            if allowed:
                known += 1
                lines.append("échec connu, ne bloque pas : " + case["known_failure"])
            elif not ok:
                failures += 1
            for l in lines:
                print("   " + l)
            status = "OK" if ok else ("ECHEC CONNU" if allowed else "ECHEC")
            print("   " + status, flush=True)
            details = "<br>".join(l.replace("|", "\\|") for l in lines[1:]) or "—"
            summary.append(f"| {case['name']} | {'✅' if ok else ('⚠️' if allowed else '❌')} | {details} |")
    finally:
        for p in reversed(display):
            p.terminate()

    verdict = f"{len(cases) - failures - known}/{len(cases)} cas conformes" + (f", {known} échec(s) connu(s)" if known else "")
    print("\n" + verdict)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as s:
            s.write("## Rendu audio : non-régression\n\n" + verdict + "\n\n" + "\n".join(summary) + "\n")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
