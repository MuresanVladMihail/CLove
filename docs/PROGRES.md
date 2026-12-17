# Stația 07 · punct de reluare

**Dezvoltarea s-a oprit la cererea lui Vlad. Valul 1 rămâne jucabil.** Reluăm doar la cererea lui. Versiunea de predare se află pe `codex/aurelia-wrap-up`. Referința inițială este `d924586`, tag local `aurelia-phase0-reference`.

## Predare · 18 decembrie 2026

- [Pornire, comenzi și structură](../opt/examples/fh/aurelia/README.md). Pe Mac deschide `Aurelia.app`. F7 deschide terasa, F8 editorul, F9 arena, Esc închide jocul. Sunetul rămâne oprit. Titlul arată FPS-ul după prima măsurătoare.
- [Cadrul din arenă](../opt/data/station-07.jpg) și [tura roboților](shift/README.md) arată jocul în CLove. Vizorul stabilește ținta, proiectilul pleacă din țeavă, iar un obstacol apropiat îl poate opri.
- Fișierele FH ale jocului sunt în `game/`. Modelele și sunetele se află în `models/` și `audio/`. [Același script](../tools/stage_aurelia.sh) pregătește fișierele pentru pachet, teste și măsurători. Uneltele de generare rămân în `art/`.
- [Ghidul 3D reutilizabil](../.agents/skills/clove-3d/SKILL.md) acoperă motorul C și FH, proiecția, testarea și un exemplu de calcul pentru C#.

[AUDIT](AUDIT.md) · [CONTRACTS](CONTRACTS.md) · [EDITOR](EDITOR.md) ·
[brief și tichete](../BRIEF_AURELIA_V3.md) · [reguli de lucru](../AGENTS.md).

## Tura de mentenanță și planul pentru o eventuală reluare

- [Secvența din joc](shift/README.md) acoperă două livrări, transferul cartușelor, repararea circuitelor și returul paleților. `service.fh` ține starea, `service_routes.fh` formează comenzile din [plan](../opt/examples/fh/aurelia/data/scenes/service.json) și `service_view.fh` animă piesele. O tură are resurse finite. R o reia. F9 păstrează progresul.
- [Trasee în editor](EDITOR.md#trasee-de-lucru) pe F8 → P, Tab alege robotul, click adaugă, F6 salvează, F8 pornește tura. Testul din `tests/aurelia/check_paths.py` trece printr-o repornire și verifică ambele sensuri și inspecția. [Capturi înainte și după](shift/README.md#draw-a-service-route).
- Roboții se opresc la obstacole și reiau lucrul după eliberarea culoarului. [Proiectul A*](astar/README.md) a intrat ca documentație prin [#39](https://github.com/MuresanVladMihail/CLove/pull/39). Roboții folosesc traseele desenate în editor. Implementarea A* rămâne separată.
- **Înainte de Valul 2** rămâne proba F9 de zece minute a lui Vlad. Urmărim dacă se citește atacul, dacă alternarea armelor și retragerea după acoperire merită și dacă reluarea te invită să încerci iar. Reglăm duelul dacă este cazul. Proba automată acoperă corectitudinea.
- **Valul 2** începe după acceptarea luptei. Scriem întâi tichetele cu criterii de acceptare, testăm navigația și lucrăm la roluri, jetoane de atac, confuzie, arsenal și HUD. Păstrăm sunetul oprit până la cererea lui Vlad.
- **Valul 3** leagă coborârea și Ilinca de insulă, turmă, munca roboților și decizia jucătorului de a reporni panoul principal. Circuitele locale reparate azi nu pot porni lupta în locul jucătorului. Urmează Depozitul și eclipsa, apoi fuga, finalul și stabilizarea.

## Decizii de producție · 17 decembrie 2026

Aceste decizii sunt consemnate pentru campanie. Buildul jucabil rămâne cel din Valul 1.

- [Ilinca în cască](../BRIEF_AURELIA_V3.md#ilinca-în-cască) este AI-ul local al costumului și singura interlocutoare a lui Sava. El răspunde prin privire și acțiuni. Jocul rămâne în engleză. [Izolarea din Depozit](../BRIEF_AURELIA_V3.md#când-dispare-vocea) se păstrează la reluare.
- [Direcția vizuală](../BRIEF_AURELIA_V3.md#direcția-artistică) este low-poly, industrială și sumbră încă din timpul coborârii. Ce s-a întâmplat pe insulă se descoperă treptat. Aprobarea F7 și F9 rămâne valabilă pentru materialele istorice.
- [Radarul comun](radar/index.html) este în joc pe insulă și în F9. Nordul se rotește pe exterior, inamicii cu drept de atac apar ca romburi roșii, iar contactele apropiate sunt mai ușor de separat. Inelul interior corespunde la 8 m pe insulă și la 10 m în arenă. Raza de detecție și scanarea rămân la fel.
- **Tot sunetul este oprit** la fiecare pornire. Păstrăm fișierele audio și evenimentele. Reactivăm muzica și efectele doar când Vlad cere explicit.
- Vlad a aprobat [Furtuna de pe chei](storm/index.html) și vizorul pentru întregul joc. [Capturile actuale](expedition/README.md) acoperă insula, interiorul stației, roverul, F7 și F9. Sursele actuale se găsesc în `art/sculta`, iar vizorul comun în `visor.fh`.
- [Amurgul](../BRIEF_AURELIA_V3.md#amurgul-de-pe-aurelia) este direcția curentă. Umbra gigantului, rugina și obiectele lăsate în urmă sugerează o lume care se stinge. Păstrăm contrastul cromatic. Transportorul are șase roți și coliziune mărită. Roboții pe șenile ridică paleți sau folosesc clește și nituitor.
- Toate modelele noi pornesc în [Sculta](../art/sculta/README.md). În exemplul de flanșă, exporturile GLB, PNG și SVG se reproduc exact. CLove încarcă atât fișierul brut, cât și varianta adaptată la paletă. Modelele deja realizate rămân intacte.
- [Măsurătorile actuale pe M4](expedition/README.md#frame-pacing) acoperă jocul și cadrul fix la 1080p. Motorul exclude obiecte complet în afara cadrului. Păstrăm în raport intervalele lente, inclusiv cele din prezentare și evenimente.

## Starea proiectului

- [#28](https://github.com/MuresanVladMihail/CLove/pull/28) rămâne la versiunea cu trasee `dbc0dba`. Predarea include și actualizările din `origin/master` până la `8ef021f`. Copia FH este identică celei din acel commit.
- Comanda `python3 -B tools/Sublime/CLove/update_api.py` generează resursele CLove și Orbit în `tools/Sublime`, `tools/VSCode/clove` și `tools/vim/after/syntax`.
- Au trecut verificările locale descrise în audit. Folosește `tools/check.sh` pentru repetare. Buildul de test are un injectător SDL separat. Pentru joc, urmează [README-ul Aurelia](../opt/examples/fh/aurelia/README.md).
- Jocul și editorul F8 folosesc aceeași [scenă](../opt/examples/fh/aurelia/data/README.md). Istoricul editărilor este comun cu editorul 2D. Auditul descrie starea de la începutul proiectului.

| Pachet | Punct de pornire în repo sau în directorul jocului |
|---|---|
| Arhitect | CMakeLists.txt, src/fh_mainactivity.c, docs/ |
| Punte și Atelier | src/scene3d/scene.h, opt/packages/editor/, opt/examples/fh/aurelia/data/ |
| Lume și Minte | game/world/, scripts/porter.fh |
| Luptă | game/arena/, native/aurelia/, src/scene3d/arena.c |
| Interfață, Imagine și Sunet | game/ui/, game/world/display.fh, src/scene3d/render.c, src/fhapi/audio.c |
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
[Galeria istorică](terrace/index.html) păstrează ambele variante V0-07.
F7 pornește acum cu insula actuală. Tab readuce versiunea aprobată la finalul
Valului 0. Tastele 1–4 aleg lumina, iar săgețile o schimbă treptat.

## Probe de performanță și editor

- [x] După includerea evenimentelor și sunetului în bugetul limitatorului,
  9.600 de intervale la 1080p pe M4 au rămas sub 16,6 ms (60,2 FPS), maxim 11,255 ms (88,8 FPS).
  Vârful de 32,180 ms (31,1 FPS) nu s-a repetat nici în cele 7.200 de intervale de control.
  Cauza lui exactă rămâne neconfirmată. Profilarea separă acum șase etape, cu interogarea SDL și tratarea evenimentelor măsurate separat.
- [x] Vlad a acceptat pe 17 decembrie testul automat de mutare, salvare și
  repornire pentru încheierea Valului 0. Păstrează plasările lui Vlad.

## Valul 1 • Duelul

[Galerie cu 12 capturi](duel/README.md) · [Raportul celor 100 de lupte](duel/duels.csv)
· [Comenzi F9](../opt/examples/fh/aurelia/README.md#play-the-duel)

- V1-01 și V1-02 folosesc `native/aurelia/`, `src/scene3d/arena.c` și
  `scripts/porter.fh`. La fiecare reluare se schimbă generația ID-urilor.
  Deciziile FH rulează protejat la 10 Hz. F5 validează scriptul înainte de schimb.
- V1-03 și V1-04 acoperă avaria, refacerea scutului după 4,5 s,
  Nituitorul și Arcul. Testele folosesc tabelul din brief și un zid de 2 cm.
- V1-05 și V1-06 verifică vizibilitatea, ultima observație, căutarea,
  întoarcerea și limita de doi trăgători. F1 afișează aceste decizii.
- V1-07 și V1-08 includ trei acoperiri, liftul, reluarea cu Enter, revenirea
  pe insulă, 20 de morți deliberate și 80 de lupte cu mișcare laterală.
  Fiecare sămânță este reluată cu verificarea ordinii evenimentelor.
- Corecția FH din c177d94 face sprintul diagonal să avanseze 3,2 m în
  24 de pași. Traseul păstrează fișierul original și adaugă deplasarea
  calculată independent, cu toleranța inițială de 1 cm.
- Pe M4, în ultima probă la 1080p cu 4× MSAA, 1.200 de intervale în luptă
  au dat 120 FPS în medie și un maxim de 8,804 ms (113,6 FPS).
- Proba umană de zece minute decide dacă ajustăm ritmul și armele sau
  deschidem Valul 2. Cele 15 lovituri perfecte din captura de victorie
  provin din testul cu ochire automată.
