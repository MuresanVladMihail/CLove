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

**Următoarea decizie îi aparține lui Vlad.** Aprobare pentru Faza 0 și direcția de
reutilizare a editorului. Până atunci nu începe Valul 0. După acord, fixează mai
întâi V0-01 cu cinci repere și un traseu comparabil automat. Capturile manuale
din audit nu închid tichetul. Urmează importul fidel și valorile în date,
editorul minim și verificările suplimentare V0-06. Ultima probă este V0-07
pe terasa spre plajă. Păstrează restul insulei și solicită aprobarea cadrului
înainte de extinderea stilului. Înainte de Valul 1, Vlad trebuie să confirme
persistența a trei mutări după salvare și repornire.
