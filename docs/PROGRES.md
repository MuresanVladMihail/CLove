# Stația 07 · punct de reluare

**Vlad a aprobat direcția vizuală și a cerut Valul 1.** Referință jucabilă `d924586`, tag local `aurelia-phase0-reference`.
[AUDIT](AUDIT.md) · [CONTRACTS](CONTRACTS.md) · [EDITOR](EDITOR.md) ·
[brief și tichete](../BRIEF_AURELIA_V3.md) · [reguli de lucru](../AGENTS.md).

- În master au intrat [#27](https://github.com/MuresanVladMihail/CLove/pull/27) pentru FH, input și 2D și [#29](https://github.com/MuresanVladMihail/CLove/pull/29) pentru biblioteca standard FH. [#28](https://github.com/MuresanVladMihail/CLove/pull/28) păstrează aceste actualizări și adaugă scene, Orbit, Aurelia și auditul. Comanda `python3 -B tools/Sublime/CLove/update_api.py` generează resursele CLove și apoi apelează generatorul FH pentru funcțiile standard și pachetul VSIX.
- Au trecut verificările locale descrise în audit. Folosește `tools/check.sh` pentru repetare. Buildul de test are un injectător SDL separat. Pentru joc, urmează [README-ul Aurelia](../opt/examples/fh/aurelia/README.md).
- Jocul și editorul F8 folosesc aceeași [scenă](../opt/examples/fh/aurelia/data/README.md). Istoricul editărilor este comun cu editorul 2D. Auditul descrie starea de la începutul proiectului.

| Pachet | Punct de pornire în tree |
|---|---|
| Arhitect | CMakeLists.txt, src/fh_mainactivity.c, docs/ |
| Punte și Atelier | src/scene3d/scene.h, opt/packages/editor/, opt/examples/fh/aurelia/data/ |
| Lume și Minte | opt/examples/fh/aurelia/scripts/, level.fh, motion.fh |
| Luptă | opt/examples/fh/aurelia/actions.fh, motion.fh |
| Interfață, Imagine și Sunet | hud.fh, display.fh, src/scene3d/render.c, src/fhapi/audio.c |
| Verificare și Revizor | tests/, tools/check.sh, tools/profile_aurelia.py, docs/AUDIT.md |

## Implementare și verificări automate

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
introduc voit o coordonată, un număr magic și o funcție prea lungă.

V0-07 are [opt capturi la 1080p și timpii pe M4](terrace/README.md).
Deschide [galeria interactivă](terrace/index.html) local sau apasă F7 în joc.
Tab comută între variante, 1–4 aleg lumina, iar săgețile schimbă lumina
treptat. Previzualizarea folosește un GLB separat. Insula jucabilă a rămas
neschimbată. Vlad a aprobat direcția vizuală pe 17 decembrie 2026.

## Probe de performanță și editor

- [x] După includerea evenimentelor și sunetului în bugetul limitatorului,
  9.600 de intervale la 1080p pe M4 au rămas sub 16,6 ms, maxim 11,255 ms.
  Vârful de 32,180 ms nu s-a repetat nici în cele 7.200 de intervale de control.
  Cauza lui exactă rămâne neconfirmată. Profilarea separă acum cele cinci etape.
- [ ] Verificarea manuală a celor trei mutări după salvare și repornire
  rămâne distinctă de proba automată. Păstrează plasările lui Vlad.
