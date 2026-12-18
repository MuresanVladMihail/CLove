# Adăugarea unui model de intarsie

Copiază [exemplul cu șase piese](../tests/six.json) în acest dosar sub un nume cum ar fi `04-mugur.json`. Alege un identificator nou și editează titlurile, lemnul și locașurile. [Vezi exemplul montat în joc](../docs/extension.jpg). Ordinea alfabetică a fișierelor stabilește ordinea din meniu. Pentru o compoziție mai complexă vezi [Fluture de lună](02-moth.json).

Din `opt/examples/fh/artisan-workshop/`, după instalarea [dependențelor de generare](#generare), o comandă generează modelele și parcurge ambele moduri pentru fiecare nivel

```sh
./tools/levels.sh --playtest
```

Pentru a previzualiza noul model și a actualiza aplicația după verificare, folosește identificatorul său în locul lui `bud`

```sh
./tools/preview.sh bud
./tools/package.sh
```

## Format

| Câmp | Cum se folosește |
|---|---|
| `id` | Identificator permanent și unic de 1–32 de caractere, cu literă mică la început, apoi litere mici ASCII, cifre sau `_`. Evită numele rezervate `bench`, `tools`, `fit`, `sort`, `home`. |
| `title`, `ro` | Titlu englez și traducere română opțională, fiecare de cel mult 17 caractere. |
| `wood` | Trei valori RGB între 1 și 255 pentru tonul de bază al capacului. |
| `lidPitch` | Opțional, multiplicator între 0,85 și 1,15 pentru sunetul de contact și rezonanța capacului. Implicit 1. Fluturele sună mai grav, iar ramurile mai înalt. Scrie zecimalele cu punct în JSON. |
| `engraving` | `plain` păstrează rama și contururile. `rosette`, `moth` și `grove` folosesc gravuri fixe, desenate pentru modelele existente. |
| `slots` | Între 3 și 12 locașuri, câte 1–4 din fiecare profil. Ordinea definește piesele și poziția în rândul tăvii. |
| `shape` | `leaf` pentru frunză de 84 × 166, `kite` pentru romb de 88 × 142 sau `gem` pentru hexagon de 56 × 88. |
| `x`, `y` | Centrul locașului față de centrul capacului. Dreapta și jos au semn pozitiv. O unitate reprezintă 0,6 mm. |
| `turn` | Întreg de la 0 la 7, în pași de 45° în sens orar de la verticală. Rotațiile la 180° se potrivesc de asemenea. |
| `sample` | Index de la 0 la 7 în paleta de prezentare. Jucătorul poate folosi orice nuanță. |

Capacul măsoară 528 × 528 de unități. Conturul decupajului, inclusiv toleranța de 2,2%, trebuie să rămână între −231 și +231 pe ambele axe. Lasă spațiu și pentru conturul auriu. Generatorul respinge suprapunerile și ieșirile în ramă înainte de a copia rezultatele. Verifică vizual ornamentele și titlurile în ambele limbi.

**Compatibilitatea salvărilor** depinde de `id` și de ordinea și geometria locașurilor. Păstrează fișierele publicate. Pentru o compoziție schimbată creează un alt identificator. Poți insera modele între cele existente fără să le schimbi textura sau asocierea cu lucrările salvate. Pentru a testa această situație într-o copie temporară, rulează cu Python care are NumPy și Pillow

```sh
python3 -B tests/restart.py --extra node_modules/sculta-3d/bin/sculta.mjs
```

## Generare

`./tools/levels.sh` folosește Node, Sculta 0.4.7, Python cu NumPy și Pillow, fonturile macOS și utilitarele CLove. Pentru a regenera resursele pe macOS din dosarul atelierului, folosește Python 3.12 și Node cu npm. Versiunile Python testate sunt în `tools/requirements.txt`.

```sh
python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install -r tools/requirements.txt
npm install --prefix . --ignore-scripts --no-save --package-lock=false sculta-3d@0.4.7
```

Dacă ai deja dependențele, setează `PYTHON` și `SCULTA_CLI` cu căile către interpret și `sculta.mjs`. Generarea interfeței folosește Avenir Next și Baskerville din sistem. Rularea jocului folosește imaginile prerandate.

[Generatorul](../tools/model.py) produce decupajele Sculta și contururile FH din aceleași coordonate. [Texturarea](../tools/finish.py) păstrează pivotul în centrul feței superioare și grosimea furnirului de 3 mm. Exporturile brute GLB, desenele SVG, imaginile PNG și verificările stricte sunt în `art/`. Jocul citește `game/patterns.json`, `game/pattern.fh`, `game/sizes.json`, imaginile și modelele texturate din `game/models/`.

Bancul și uneltele se regenerează separat, doar când se schimbă geometria lor

```sh
python3 -B tools/bench.py node_modules/sculta-3d/bin/sculta.mjs
python3 -B tools/bench_finish.py
python3 -B tools/equipment.py node_modules/sculta-3d/bin/sculta.mjs
```

Cu cele trei profiluri curente, o compoziție nouă are nevoie doar de JSON. O gravură figurativă originală cere desen suplimentar în [engraving.py](../tools/engraving.py). Un profil nou sau mai multe rânduri cer și modificarea tăvilor și a logicii FH.
