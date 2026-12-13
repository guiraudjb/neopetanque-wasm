#!/usr/bin/env python3
"""Emballe les assets de Neo Pétanque (depuis forkAGYNeoPetanque) pour le port natif WebAssembly :
  - web/assets/tiles.bin     : tuiles 16x16 indexées 4 bits (128 octets/tuile), 1-à-1 avec TUILES_SPRITES[]
  - web/assets/font.bin      : 96 glyphes ASCII 32..127 (8x8 octets : 0=transp, 1=texte, 2=ombre)
  - web/assets/sons/<id>.mp3 : bruitages ADPCM-A convertis en MP3 léger (compatible LG webOS / Safari / Xbox)
  - web/assets/musiques.json : partitions exactes des 5 compositions originales (composer.py)
"""
import argparse
import importlib.util
import json
import os
import re
import subprocess
import sys
from pathlib import Path

from PIL import Image


def parse_sprites_c(path: Path):
    txt = path.read_text(encoding="utf-8")
    m_spr = re.search(r"SPRITES\[NB_SPRITES\]\s*=\s*\{(.*?)\};", txt, re.S)
    m_tab = re.search(r"TUILES_SPRITES\[\]\s*=\s*\{(.*?)\};", txt, re.S)
    assert m_spr and m_tab, "Format inattendu dans sprites.c"
    sprites = []
    for m in re.finditer(r"\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\}\s*,\s*/\*\s*([^\s*]+)\s*\*/", m_spr.group(1)):
        sprites.append({
            "tuile": int(m.group(1)),
            "larg": int(m.group(2)),
            "haut": int(m.group(3)),
            "palette": int(m.group(4)),
            "id": m.group(5),
        })
    table = [int(x) for x in re.findall(r"\d+", m_tab.group(1))]
    return sprites, table


def pack_tiles(src_root: Path, out_bin: Path):
    sprites, table = parse_sprites_c(src_root / "build/gen/sprites.c")
    max_tile = max(table) if table else 0
    nb_tiles = max_tile + 1
    tiles = [bytes(128)] * nb_tiles
    filled = [False] * nb_tiles
    filled[0] = True

    spr_dir = src_root / "build/sprites"
    for s in sprites:
        img = Image.open(spr_dir / f"{s['id']}.png")
        assert img.mode == "P", f"{s['id']}.png mode={img.mode}"
        px = img.tobytes()
        w = img.size[0]
        base = s["tuile"]
        larg, haut = s["larg"], s["haut"]
        for cx in range(larg):
            for cy in range(haut):
                tid = table[base + cx * haut + cy]
                if tid == 0 or filled[tid]:
                    continue
                buf = bytearray(128)
                bi = 0
                y0 = cy * 16
                x0 = cx * 16
                for y in range(16):
                    row_off = (y0 + y) * w + x0
                    for x in range(0, 16, 2):
                        p0 = px[row_off + x] & 0x0F
                        p1 = px[row_off + x + 1] & 0x0F
                        buf[bi] = p0 | (p1 << 4)
                        bi += 1
                tiles[tid] = bytes(buf)
                filled[tid] = True

    out_bin.parent.mkdir(parents=True, exist_ok=True)
    with open(out_bin, "wb") as f:
        for t in tiles:
            f.write(t)
    used = sum(filled)
    print(f"[tiles] {used}/{nb_tiles} tuiles -> {out_bin} ({out_bin.stat().st_size} octets)")


def pack_font(src_root: Path, out_bin: Path):
    src = Image.open(src_root / "assets/police/unscii8.png").convert("L").crop((2, 1, 258, 25))
    buf = bytearray(96 * 64)
    for code in range(32, 128):
        i = code - 32
        sx, sy = (i % 32) * 8, (i // 32) * 8
        glyphe = [[src.getpixel((sx + x, sy + y)) > 128 for x in range(8)] for y in range(8)]
        off = i * 64
        for y in range(8):
            for x in range(8):
                if glyphe[y][x]:
                    if x + 1 < 8 and y + 1 < 8 and not glyphe[y + 1][x + 1]:
                        buf[off + (y + 1) * 8 + (x + 1)] = 2
        for y in range(8):
            for x in range(8):
                if glyphe[y][x]:
                    buf[off + y * 8 + x] = 1
    out_bin.parent.mkdir(parents=True, exist_ok=True)
    out_bin.write_bytes(bytes(buf))
    print(f"[font] 96 glyphes -> {out_bin} ({len(buf)} octets)")


def pack_sounds(src_root: Path, out_dir: Path):
    out_dir.mkdir(parents=True, exist_ok=True)
    sons_json = json.loads((src_root / "assets/sons.json").read_text(encoding="utf-8"))
    ids = [s["id"] for s in sons_json["sons"]] + [s["id"] for s in sons_json.get("synthetiques", [])]
    wav_dir = src_root / "build/sons"
    total = 0
    for ident in ids:
        src_wav = wav_dir / f"{ident}.wav"
        dst_mp3 = out_dir / f"{ident}.mp3"
        assert src_wav.exists(), f"WAV manquant : {src_wav}"
        subprocess.run(
            ["ffmpeg", "-loglevel", "error", "-y", "-i", str(src_wav),
             "-ac", "1", "-ar", "22050", "-b:a", "48k", str(dst_mp3)],
            check=True,
        )
        total += dst_mp3.stat().st_size
    print(f"[sons] {len(ids)} bruitages MP3 -> {out_dir} ({total} octets au total)")


def pack_musics(src_root: Path, out_json: Path):
    spec = importlib.util.spec_from_file_location("composer", src_root / "outils/musique/composer.py")
    comp = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(comp)

    data = {}
    for name in ("provence", "sieste", "fin", "intro", "titre"):
        mo = comp.MORCEAUX[name]
        v, _ = comp.voies(mo)
        total_rows = len(v[0])
        voices = []
        for ch in range(4):
            events = []
            for row, ev in enumerate(v[ch]):
                if ev is None:
                    continue
                n, ins, vol = ev
                if n == comp.NOTE_OFF:
                    events.append([row, -1, -1, 0])
                else:
                    midi = n - 48
                    events.append([row, midi, ins, vol])
            voices.append(events)
        data[name] = {
            "titre": mo["titre"],
            "vitesse": mo["vitesse"],
            "rows": total_rows,
            "boucle": bool(mo.get("boucle", True)),
            "voices": voices,
        }
    out_json.parent.mkdir(parents=True, exist_ok=True)
    out_json.write_text(json.dumps(data, separators=(",", ":")), encoding="utf-8")
    print(f"[musiques] {len(data)} morceaux -> {out_json} ({out_json.stat().st_size} octets)")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", type=Path, required=True, help="Racine de forkAGYNeoPetanque")
    ap.add_argument("--dst", type=Path, required=True, help="Racine de neopetanque-wasm")
    a = ap.parse_args()

    pack_tiles(a.src, a.dst / "web/assets/tiles.bin")
    pack_font(a.src, a.dst / "web/assets/font.bin")
    pack_sounds(a.src, a.dst / "web/assets/sons")
    pack_musics(a.src, a.dst / "web/assets/musiques.json")


if __name__ == "__main__":
    main()
