# Stația 07 · punct de reluare

**Faza 0.** Referință jucabilă `d924586`, tag local `aurelia-phase0-reference`.
[AUDIT](AUDIT.md) · [CONTRACTS](CONTRACTS.md) · [EDITOR](EDITOR.md) ·
[brief și tichete](../BRIEF_AURELIA_V3.md) · [reguli de lucru](../AGENTS.md).

- Există două PR-uri spre master. [#27](https://github.com/MuresanVladMihail/CLove/pull/27) acoperă FH, input și 2D. [#28](https://github.com/MuresanVladMihail/CLove/pull/28) îl include și adaugă scene, Orbit, Aurelia și auditul. Nu integra #28 separat de fundația #27.
- Au trecut verificările locale descrise în audit. Folosește `tools/check.sh` pentru repetare. Buildul de test are un injectător SDL separat. Pentru joc, urmează [README-ul Aurelia](../opt/examples/fh/aurelia/README.md).
- Motorul, aplicația macOS, editorul 2D și biblioteca Orbit sunt funcționale în limitele din audit. Următoarele directoare au fost rezervate prin documentație și exemple de structură. Nu există un al doilea încărcător sau un editor 3D fictiv.

| Pachet | Punct de pornire în tree |
|---|---|
| Arhitect | CMakeLists.txt, src/fh_mainactivity.c, docs/ |
| Punte și Atelier | src/scene3d/scene.h, opt/packages/editor/, opt/examples/fh/aurelia/data/ |
| Lume și Minte | opt/examples/fh/aurelia/scripts/, level.fh, motion.fh |
| Luptă | opt/examples/fh/aurelia/actions.fh, motion.fh |
| Interfață, Imagine și Sunet | hud.fh, display.fh, src/scene3d/render.c, src/fhapi/audio.c |
| Verificare și Revizor | tests/, tools/check.sh, tools/profile_aurelia.py, docs/AUDIT.md |

## Valul 0, aprobat

Vlad a autorizat Valul 0 și folosirea a cel mult doi agenți simultan.
V0-04 urmează direcția [editorului FH](EDITOR.md). V0-01 folosește cinci
capturi OpenGL din 19bc98b și un traseu de 228 de pași. Referințele reduse
din tests/aurelia/reference provin de pe Apple M4. Comanda tools/check.sh
compară imaginile și coordonatele la șase momente, cu Pillow instalat.
Nu regenera referințele după modificarea jocului.

V0-02 și V0-03 sunt integrate. Toate cele 58 de entități au ID-uri stabile.
Testele acoperă încărcarea scenei, mișcarea după F5, păstrarea stării,
refuzul datelor invalide și tasta F5 din coada SDL. Cele cinci imagini și
traseul coincid pe M4. V0-05 și V0-06 sunt integrate. F8 schimbă modul,
F6 salvează, Z și Y refac istoricul în ambele sensuri. Verificarea automată
a anulat 100 de mutări și a regăsit trei obiecte după o relansare. Editorul
2D păstrează formatul original. Porțile native folosesc Clang 18. Probele
introduc voit o coordonată, un număr magic și o funcție prea lungă. Ultima probă este
V0-07 pe terasa spre plajă. Păstrează restul insulei și solicită aprobarea
cadrului înainte de extinderea stilului. Înainte de Valul 1, Vlad trebuie
să confirme persistența a trei mutări după salvare și repornire.
