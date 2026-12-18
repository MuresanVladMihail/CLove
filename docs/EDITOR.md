# Editorul 2D și direcția pentru 3D

**Direcție adoptată pentru Valul 0.** Păstrăm editorul FH în joc. Extragem în pași
mici funcțiile neutre care lucrează cu ID-uri și documente. Folosim un viewport
3D și același încărcător de scenă în editare și în joc. Auditul V0-04 stă la baza
implementării F8 și a salvării roverului.

| Cod citit în opt/packages | Ce putem păstra | Ce trebuie separat |
|---|---|---|
| `editor/editor.fh`, `../examples/fh/game/main.fh` | editor_toggle, editor_revision, editor_document, rutarea evenimentelor și reconstruirea după editare | Exemplul curent are propria tastă și fizică 2D. F8 va opri ceasul simulării și va elibera mouse-ul pentru editare. |
| `editor/doc.fh` | doc_find, selecție simplă/multiplă, revizie, gest unic între doc_begin_edit și doc_end_edit | doc_shape, bounds, fixtures, links, joints, rotația plană și ordinea de desen sunt specifice lumii 2D. |
| `editor/doc.fh`, `editor/const.fh` | Undo/redo pe instantanee JSON, păstrarea selecției valide după undo | `EDITOR_DOC.undo_limit` este 40. 3D are nevoie de cel puțin 100 de gesturi și de serializare canonică. Un drag complet este un singur gest. Datele GLB rămân în afara istoricului. |
| `editor/scenes.fh`, `editor/prefs.fh` | Schimbare de document, dialog nesalvat, preferințe | doc_save deschide direct fișierul cu io_open în modul w. Verificarea modificărilor externe, scrierea temporară și înlocuirea atomică sunt noi. |
| `editor/panels.fh`, `properties.fh`, `inspector.fh` | Panouri microui, câmpuri și starea de focus | Înlocuiește lista de proprietăți Box2D cu câmpuri generate din schema prefabului. |
| `editor/camera.fh`, `gizmo.fh`, `view.fh`, `cursor.fh` | Prioritatea UI înainte de selecția lumii și ciclul unui gest | Proiecție perspectivă, rază ecran–lume, selecția celui mai apropiat obiect, planul de drag și mânerele 3D sunt noi. |
| `editor/tiles.fh`, `poly.fh`, `world.fh`, `scene/scene.fh` | Convenția de încărcare din document sau cale, căutări după ID sau nume | Editorul folosește pixeli, tile-uri și Box2D. Schema 2D v2 cu migrare v1 rămâne distinctă de scena Aurelia v1 în metri. |

## Ordinea minimă

1. Protejează `tests/fh/test_editor_package.fh`, `test_editor_tiles.fh` și `test_scene_package.fh`. Adaugă un test de istoric comun înainte de extracție.
2. Creează un document editabil cu ID-uri persistente și un instantaneu de joc separat. F8 nu scrie în scenă mișcarea spontană a roverului sau a lăzilor.
3. Încarcă scena prin același cod pentru joc și editor. Folosește raza camerei numai după ce UI a refuzat clickul. Du obiectele fără collider printr-un volum de selecție.
4. Pentru V0-05 livrează strict cameră liberă, selecție, mutare, anulare/refacere și salvare. Testează 100 de mutări și 100 de anulări, apoi compară octeții. Păstrează fișierul extern dacă s-a schimbat între timp.
5. Vlad mută trei obiecte, salvează și repornește. Proprietățile, grila, rotația, scara, lipirea de sol, prefaburile, zonele, căile, punctele de acoperire, validarea navigabilă și autosalvarea la 120 s se completează în limitele versiunii 1 din brief.

Nu muta fișiere doar pentru a imita o arhitectură nouă. Nu încărca niciodată o scenă 3D prin migrarea automată a documentelor 2D.

## V0-05 implementat

F8 schimbă modul. Jocul și editorul folosesc același încărcător și aceleași
corpuri Box3D. Selecția folosește primul corp lovit de raza camerei și ID-ul
stabil din document. Mutarea lucrează în planul X/Z. Pereții integrați în
geometria insulei sunt blocați. F8 repornește simularea la spawn și păstrează
istoricul autorului. Salvarea este separată de pozițiile din simulare.

Pachetul comun `opt/packages/editor/history.fh` păstrează căutarea după ID
și instantaneele JSON. Limita rămâne 40 în 2D și este 128 în 3D. Testele
din `tests/aurelia/check_editor.py` folosesc o copie temporară și două procese.
Vlad a acceptat proba automată a celor trei obiecte pentru trecerea la Valul 1.

## Trasee de lucru

F8 → P deschide planul robotului selectat sau al primului stivuitor. Tab trece
la următorul robot. P revine la camera de scenă. A și B rămân fixe pentru
alinierea la palet sau panou. Un click pe sol inserează un punct după
marcajul portocaliu. Trage punctul, ajustează-l cu săgețile sau șterge-l cu
Backspace. Z și Y refolosesc istoricul scenei. F6 salvează în lista `paths` din
`nivel_01.json`. F8 pornește și o probă fără salvare.

[Capturile](shift/README.md#draw-a-service-route) și proba de repornire folosesc
o copie a scenei. Coridoarele verifică pereții statici pe segmente drepte.
Rotația completă a încărcăturii și întâlnirile dintre roboți rămân de verificat
în joc. Mecanicul folosește punctele pentru inspecția între două panouri.
Comenzile de reparație păstrează pozițiile necesare transferului.
