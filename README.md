# Neo Pétanque — Native WebAssembly (60 FPS)

Fork natif **C99 → WebAssembly (Emscripten)** de **Neo Pétanque**, conçu pour tourner à **60 FPS constants** dans tous les navigateurs — y compris les **Smart TV LG (webOS)**, **Xbox Series X|S / One (Microsoft Edge)**, **smartphones** et **PC** — sans émuler les puces Neo Geo (68000 / Z80 / YM2610).

👉 **Jouer directement en ligne** : [https://guiraudjb.github.io/neopetanque-wasm/](https://guiraudjb.github.io/neopetanque-wasm/)

## Pourquoi un fork WebAssembly natif ?

Un émulateur Neo Geo complet en navigateur doit simuler le CPU Motorola 68000, le coprocesseur Z80, le synthétiseur FM/ADPCM YM2610 et le processeur graphique LSPC : sur le processeur ARM modeste d'une Smart TV LG webOS, cela plafonne autour de 10 FPS.

Ce dépôt compile directement le code source C du jeu (`src/core/` + `src/neogeo/`) vers WebAssembly grâce à une couche matérielle dédiée (`src/web/hal_web.c`) :

- **Rendu logiciel 320×224 pixel-exact** des tuiles 16×16 (`web/assets/tiles.bin`), des palettes 5 bits Neo Geo (reflets du logo, flashs) et du calque texte 40×28 (`web/assets/font.bin`).
- **Audio natif Web Audio API** : les 10 bruitages originaux en MP3 + séquenceur rétro 4 voies fidèle aux 5 compositions originales (`provence`, `sieste`, `fin`, `intro`, `titre`).
- **Sauvegarde persistante** dans `localStorage` (préférences, meilleurs scores).
- **100 % du contenu du jeu** : Mode Histoire, Partie Libre (1J / 2J), Épreuves Bonus, Menu Pause, Guide interactif, Mode Démo complet, place du village animée aux confettis sur les High Scores, mémorisation du dernier tir/effet.

## Contrôles

| Action | Manette (Xbox / LG BT / PS / USB) | Clavier PC | Télécommande LG webOS |
| :--- | :--- | :--- | :--- |
| **Diriger / Viser** | Stick gauche / Croix | Flèches / WASD | Flèches |
| **Valider / Lancer (A)** | A (Croix) | Espace / J / Z | OK |
| **Retour / Annuler (B)** | B (Rond) | K / X / Échap | Retour / Vert |
| **Vue / Caméra (C)** | X (Carré) | L / C | Jaune |
| **Type de tir / Effet (D)** | Y (Triangle) | I / V | Bleu |
| **Pause / Start** | Menu / Start | Entrée / 1 | Rouge / Play-Pause |
| **Aide commandes** | LB + RB | Bouton `?` | Bouton `?` |

### Astuce Xbox (Microsoft Edge)
Dans Edge sur Xbox, appuyez sur le bouton **Menu** (`≡`) et activez **« Utiliser les commandes de jeu »** (*Use game controls*) pour basculer le stick du mode curseur vers le mode jeu.

## Compilation locale

Prérequis : [Emscripten SDK (`emcc`)](https://emscripten.org/) et `gcc` pour les tests unitaires.

```bash
# Tests unitaires du moteur physique & règles (80 tests)
gcc -std=c99 -O2 -Wall -Isrc/core tests/test_core.c src/core/*.c src/gen/portees.c -o /tmp/test_core && /tmp/test_core

# Compilation native WebAssembly -> web/core/neopetanque.{js,wasm}
./tools/build_wasm.sh

# Lancer un serveur web local
python3 -m http.server 8080 --directory web
```
