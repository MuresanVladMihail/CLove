# Proveniența materialelor pentru Stația 07

## Studiul de pe coastă

Materialele de mai jos au fost create în proiectul CLove pentru Aurelia,
cu Codex și Blender. Se aplică [licența MIT a proiectului](../LICENSE.md).
Nu s-au importat modele, texturi sau imagini din alte jocuri.

| Fișier | Sursă și transformări |
|---|---|
| [Utilajele și uzura stației](../art/sculta/build.py) | Geometrie originală generată în Sculta pentru `maintenance.glb`. Șasiu 6×6, stivuitor, Hamal pe șenile, urme de coroziune, cabluri, vegetație și obiecte în hangar. Texturile sunt din paleta proiectului. |
| [Flanșa de probă](../art/sculta/) | Geometrie din instrucțiunile lui Vlad. Export GLB, PNG și SVG cu Sculta 0.4.7. [Sculta](https://github.com/wrong-nebula/sculta) este o unealtă externă de modelare. Codul său nu se distribuie în aplicație. |
| [Jocul actual](../art/expedition/) | Modele originale pentru `aurelia.glb` și `arena.glb`, generate cu Blender folosind modulele coastei și ale furtunii. Culori și texturi proprii. [Capturi CLove](../docs/expedition/) și [arhiva Valului 1](../art/coast/reference/) sub aceeași licență MIT. |
| [coast.glb](../art/coast/coast.glb) | Geometrie originală generată în Blender din [modulele studiului](../art/coast/). Iluminare și ocluzie coapte în vârfuri, texturi generate cu [funcția existentă](../opt/examples/fh/aurelia/terrace_mesh.py) și export GLB cu [exportatorul Aurelia](../opt/examples/fh/aurelia/export.py). |
| [palette.json](../art/coast/data/palette.json) | Paletă creată pentru acest cadru, cu 4–5 tonuri pe material. |
| [sky.json](../art/coast/data/sky.json) | Profil derivat din [cerul arenei](../opt/examples/fh/aurelia/data/sky.json). Studiul folosește doar prima stare. |
| [flank.json](../art/coast/data/flank.json) | Poziții și orientări înregistrate din CLove pe traseul de test al Valului 1. |
| [before.png](../docs/coast/before.png) și [after.png](../docs/coast/after.png) | Capturi directe din CLove la 1920 × 1080. Fără retuș. |
| [Furtuna](../art/coast/storm/coast.glb) | Modele originale generate în Blender din [sursele studiului](../art/coast/storm/), paletă și cer locale. Reflexii calculate pe geometria proprie, cu aceeași licență MIT. |
| [Comparația de pe chei](../docs/storm/) | Trei capturi directe CLove la 1920 × 1080, inclusiv proba de vizor FH. |
