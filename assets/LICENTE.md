# Proveniența materialelor pentru Stația 07

## Studiul de pe coastă

Materialele de mai jos au fost create în proiectul CLove pentru Aurelia,
cu Codex și Blender. Se aplică [licența MIT a proiectului](../LICENSE.md).
Nu s-au importat modele, texturi sau imagini din alte jocuri.

| Fișier | Sursă și transformări |
|---|---|
| [coast.glb](../art/coast/coast.glb) | Geometrie originală generată în Blender din [modulele studiului](../art/coast/). Iluminare și ocluzie coapte în vârfuri, texturi generate cu [funcția existentă](../opt/examples/fh/aurelia/terrace_mesh.py) și export GLB cu [exportatorul Aurelia](../opt/examples/fh/aurelia/export.py). |
| [palette.json](../art/coast/data/palette.json) | Paletă creată pentru acest cadru, cu 4–5 tonuri pe material. |
| [sky.json](../art/coast/data/sky.json) | Profil derivat din [cerul arenei](../opt/examples/fh/aurelia/data/sky.json). Studiul folosește doar prima stare. |
| [flank.json](../art/coast/data/flank.json) | Poziții și orientări înregistrate din CLove pe traseul de test al Valului 1. |
| [before.png](../docs/coast/before.png) și [after.png](../docs/coast/after.png) | Capturi directe din CLove la 1920 × 1080. Fără retuș. |
| [Furtuna](../art/coast/storm/coast.glb) | Modele originale generate în Blender din [sursele studiului](../art/coast/storm/), paletă și cer locale. Reflexii calculate pe geometria proprie, cu aceeași licență MIT. |
| [Comparația de pe chei](../docs/storm/) | Trei capturi directe CLove la 1920 × 1080, inclusiv proba de vizor FH. |
