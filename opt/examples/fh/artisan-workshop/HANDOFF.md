# Artisan Workshop · predarea jocului pentru următorul agent

**Punct de reluare · 0.3.0 · Mac cu Apple Silicon · CLove + FH**
Dosarul proiectului este `opt/examples/fh/artisan-workshop/`. Punctul de intrare este [game/main.fh](game/main.fh). Toate căile din acest document sunt relative la dosarul proiectului, cu excepția comenzilor explicit marcate pentru rădăcina CLove.

**Ultima direcție primită** este să predăm versiunea jucabilă și să lăsăm o bază pentru modele noi. Lucrul la iOS a fost amânat explicit. Următoarea sesiune începe cu cererea proprietarului. Nu există un număr de niveluri promis, un termen de lansare sau o listă de funcții viitoare aprobate.

![Meniul atelierului pe bancul 3D](docs/home.jpg)

## Primele zece minute

1. Citește [regulile depozitului](../../../../AGENTS.md), [referința FH](../../../../SKILLS.md) și, pentru modele, [ghidul CLove 3D](../../../../.agents/skills/clove-3d/SKILL.md). [Aurelia](../aurelia/README.md) a fost studiată ca exemplu de CLove 3D. Atelierul are stare și conținut propriu. Păstrează separarea față de Stația 07.
2. Rulează comenzile de mai jos. Modelul și texturile sunt deja pregătite. Nu trebuie să instalezi Sculta sau Python pentru a juca.
3. Alege **Rozetă → Creație liberă**. Selectează prima frunză, apasă H și încearcă o rotație. Schimbă nuanța unei piese montate, apoi trage-o înapoi în tavă. Verifică și revenirea după un gest greșit.
4. Încearcă **Atelier complet** pe alt capac. Sortează după contur, șlefuiește o parte și revino prin **Meniu**. Deschide **Lucrările mele** și reia exact aceeași lucrare.
5. Ascultă [muzica](docs/maple-waltz.m4a) și [un fragment captat din joc](docs/atelier-mix.wav), apoi compară-le cu sesiunea ta. Înainte de modificări vizuale păstrează o captură. Utilizatorul dorește imagini din joc la schimbările importante și comunicare în română.

Din rădăcina CLove, pe macOS cu CMake și instrumentele Xcode

```sh
cmake -S . -B build -DCLOVE_3D=ON -DUSE_FH=ON -DSTATIC_LIB=OFF -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build --target clove -j 6
cd opt/examples/fh/artisan-workshop
(cd game && ../../../../../build/clove)
```

Pornește în `game/`. Motorul rezolvă acolo resursele relative. Pentru un cadru de referință fără acces la salvările personale folosește `./tools/preview.sh moth`. Vezi [README](README.md) pentru comenzi și [ghidul de niveluri](levels/README.md) pentru producția de conținut.

## Viziunea agreată

Jucătorul se așază la un singur banc și alege ce vrea să facă astăzi. Obiectul decorativ rezultat îi aparține estetic. Atelierul trebuie să transmită răbdarea cu care alegi furnirul, verifici două culori alăturate și așezi ultima piesă. O persoană poate să se oprească după sortare și să revină când dorește.

- **Autonomie.** Orice combinație de culori este acceptată. Exemplele din meniu inspiră o compoziție posibilă. Potrivirea se verifică prin geometrie și orientare. Nu folosi culoarea drept condiție de rezolvare.
- **Senzație tactilă.** Ridicarea, deplasarea, apropierea de locaș, contactul și eventual revenirea trebuie să fie lizibile. Sunetul urmărește contactul materialului. Comenzile permit atât tragere cât și clicuri succesive.
- **ASMR.** Sunetele obiectelor trebuie să poată fi urmărite individual și la volum mic. Muzica și ambianța se reglează separat. Se preferă înregistrări autentice, cu variații firești. Evită fanfarele, vârfurile bruște sau notificările insistente.
- **Puzzle calm.** Clasificarea și potrivirea sunt provocările. O greșeală oferă informație și păstrează piesa la dispoziție. Nu există limită de timp, numărătoare inversă, bonus de viteză, scor, rang, clasament sau judecată de gust.
- **Meșteșug.** Experiența transformă materia într-un obiect concret. Sortarea, pregătirea, transformarea, montajul și finisarea sunt gesturi reutilizabile. Un proiect poate folosi doar o parte dintre ele. Lăcuirea este întotdeauna opțională.

Obiectivul se păstrează într-o singură scenă cu punct de vedere fix. Nu introduce deplasarea unui personaj, explorare, cameră liberă, administrarea atelierului, bani, angajați, obligații față de clienți, energie, serii punitive sau progresie monetizată. Ideile timpurii cu comenzi primite, ranguri de ucenic sau maestru și progres obligatoriu au fost abandonate. Cere acordul proprietarului înainte de schimbarea direcției de bază.

## De la concept la versiunea predată

| Etapă | Ce s-a decis sau testat |
| --- | --- |
| Concept | Titlu de lucru, atelier tradițional sau atelier francez rafinat, inițial cu preferință pentru 2D și interacțiune tactilă. iOS era prima țintă propusă, iar desktopul trebuia să aibă comenzi echivalente. |
| Prima probă | Un capac cu rozetă, două moduri și o ilustrație de fundal. [Cadrul vechi](docs/previous-2d.jpg) și [descrierea inițială ImageGen](docs/initial-bench-prompt.txt) sunt referințe istorice. |
| Atelier 3D | Utilizatorul a cerut CLove și FH, consultarea exemplului 3D Aurelia, folosirea fluxului actualizat pentru modele și înlocuirea băncii 2D cu un model. Rezultatul folosește Sculta, cameră fixă, modele 3D și straturi grafice 2D. |
| Continuitate | Galeria, reluarea, istoricul, rearanjarea pieselor, selecția și repetarea liberă a proiectelor au început ca propuneri. Sunt implementate în această versiune, alături de exportul PNG, ajutor și localizarea RO/EN. |
| Finisare | Utilizatorul consideră designul nivelurilor și sunetul parte din calitatea jocului. Un agent a modelat bancul, un altul a compus piesa originală. Au fost adăugate variante de rezonanță, unelte sensibile la mișcare și un mixer independent. |

Titlul final, stilul final de lansare, orientarea pe telefon, catalogul final, accesibilitatea completă, modelul de business și calendarul de lansare rămân deschise. Interfața română implicită, comenzile desktop, unghiul actual și aspectul descris mai jos sunt alegerile concrete folosite pentru această versiune.

## Cum se joacă

| Moment | Comportament de păstrat |
| --- | --- |
| Acasă | Schimbă modelul cu săgețile, butoanele laterale sau rotița. Alege un mod pentru o lucrare nouă. **Continuă** și **Lucrările mele** apar după prima salvare. Butonul EN sau RO schimbă limba. |
| Atelier complet | Pornește cu piese amestecate. Trage sau selectează și apasă pe tava cu profilul corespunzător. La final poți repeta sortarea ori trece la pregătire. |
| Pregătire | Freacă orizontal rândul. Se văd fibra, particulele, blocul de șlefuit și o urmă subțire de progres. **Asamblează** este accesibil imediat. |
| Creație liberă | Intră direct la montaj cu furnir pregătit. Poți vizita etapa de șlefuire. Ambele moduri duc la același capac și au aceeași libertate estetică. |
| Montaj | Clic pe piesă apoi pe locaș sau tragere directă. R, rotița ori încă un clic pe piesa liberă o rotesc în pași de 45°. H conturează timp de patru secunde locașurile libere pentru profilul ales. Z și Y anulează și refac acțiuni la sortare și montaj. |
| Baiț | Opt mostre rapide, mixer HSV care pornește de la tonul curent și cinci amestecuri recente. Piesa montată poate fi recolorată sau trasă în tavă. |
| Finisare | După montaj, **Finisează** deschide capacul. **Gata** fără pensulă păstrează lemnul natur. Pensula lasă luciu local. Un strat început este uniformizat la confirmare, inspecție sau închiderea normală a lucrării. Aspectul natur poate fi restaurat. |
| Galerie | Păstrează lucrări începute și terminate. Deschiderea mută lucrarea folosită la sfârșitul listei. Ștergerea cere confirmare. În vederea mărită P salvează un PNG curat, la dimensiunea ferestrei, în `~/Pictures`, cu un număr liber. |
| Confort | M activează sau dezactivează muzica. F comută pe ecran complet. ? explică comenzile. Esc închide dialogul, deschide pauza, revine din galerie sau închide jocul când ești acasă. La pierderea focalizării jocul salvează, eliberează obiectul ținut și oprește sonorul. |

![Tăvi și locașuri în timpul montajului](docs/fit.jpg)

## Direcție vizuală și senzația materialelor

Imaginează un atelier de intarsie francez privit drept de sus, în lumină caldă de după-amiază. Lemn brun cu fibră vizibilă, margini teșite, alamă, pâslă verde, ceramică, o ramură de măslin și câteva așchii. Lumina vine din stânga sus. Compasul și cana rămân în stânga, dalta și mostrele spre marginea dreaptă. Centrul rămâne liber pentru mâna imaginară a jucătorului. Piesele trebuie să poată fi citite și în tonuri de gri.

- În meniu, titlul și cele două alegeri ocupă stânga. Capacul e ușor înclinat în dreapta. La montaj, capacul se îndreaptă în stânga, iar tăvile și culorile sunt în dreapta. La final, obiectul revine în centru. Păstrează silueta, contactul cu masa și contrastul dintre fundul întunecat al locașului și furnir.
- Paleta de interfață din [ui.py](tools/ui.py) folosește crem `#ffefd0`, brun `#372113`, verde `#174d42` și auriu `#e8bd7d`. Titlurile folosesc Baskerville. Comenzile folosesc Avenir Next. Textul este rasterizat la generare pe Mac. Nu se distribuie fișierele fonturilor. Verifică diacriticele și lungimea fiecărei etichete în ambele limbi.
- Folosește mișcări scurte și discrete. Rotația durează 0,15 s. O mutare prin clic are arc de 0,26 s, iar așezarea după drag durează 0,135 s. O ratare readuce piesa în aproximativ 0,235 s. Ghidajul luminos se folosește pentru potrivire, fără semnale punitive.

| Sortare | Șlefuire |
| --- | --- |
| ![Sortare după profil](docs/sort.jpg) | ![Bloc și rumeguș](docs/sander.jpg) |
| **Indiciu opțional** | **Mixer de baiț** |
| ![Contururile potrivite](docs/hint.jpg) | ![Mixer HSV](docs/mix.jpg) |
| **Pensulă și lac** | **Lucrare în galerie** |
| ![Lac parțial](docs/coat.jpg) | ![Galeria personală](docs/gallery.jpg) |

## Nivelurile și limitele sistemului

Un nivel reprezintă un model pe care îl poți alege oricând. Complexitatea poate varia prin simetrie, apropierea pieselor, spații negative, repetiții și orientări. Cele trei modele curente au câte 12 piese. Gravura susține citirea motivului chiar înainte de montaj.

| Model și sursă | Intenție |
| --- | --- |
| [Rozetă](levels/01-atelier.json) · `atelier` | Ritm radial, frunze cardinale și romburi diagonale. Bună pentru primul contact cu rotația. Rezonanță neutră, factor 1. |
| [Fluture de lună](levels/02-moth.json) · `moth` | Simetrie bilaterală pe un capac mai rece și întunecat. Antenele și corpul gravate leagă aripile. Contact mai grav, factor 0,90. |
| [Ramuri de măslin](levels/03-grove.json) · `grove` | Siluetă vegetală, ritm ascendent și orientări în oglindă. Contact ușor mai înalt, factor 1,08. |
| [Mugur](tests/six.json) · `bud` | Exemplu de șase piese pentru testul de extindere. În copia de test este inserat înaintea celor trei modele. [Vezi rezultatul](docs/extension.jpg). Catalogul distribuit conține doar primele trei. |

![Fluture de lună](docs/moth.jpg)
![Ramuri de măslin](docs/grove.jpg)

Pentru un model nou cu piesele existente, urmează [rețeta JSON](levels/README.md). Sunt acceptate 1–4 piese din fiecare profil, adică 3–12 în total. Centrele sunt relative la centrul capacului. X crește spre dreapta, Y în jos. `turn` este un întreg de la 0 la 7, în pași de 45° în sens orar de la verticală. `sample` este exclusiv pentru prezentare. `lidPitch` este opțional. Păstrează un `id` permanent și ordinea locașurilor publicate.

Un nivel simplu poate folosi `plain`. Pentru o imagine figurativă nouă, adaugă desenul în [engraving.py](tools/engraving.py), acceptă noua cheie în [model.py](tools/model.py) și verifică în [finish.py](tools/finish.py) că desenul rămâne între decupaje. Fii atent la ramurile implicite pentru motivul vegetal. Un profil complet nou implică schimbări la generator, tava 3D, reprezentarea FH, sortare, hit testing, pictare, validarea documentului și teste. Toate profilurile actuale au simetrie la 180°. O formă asimetrică cere revizuirea comparației modulo 4 atât în joc cât și în verificarea salvării.

## Hartă tehnică pentru întreținere

| Fișier sau dosar | Responsabilitate |
| --- | --- |
| [game/config.fh](game/config.fh), [game/main.fh](game/main.fh) | Fereastra, modulele, încărcarea resurselor, coordonatele, actualizarea, mouse, tastatură, focalizare și închidere. |
| [game/craft.fh](game/craft.fh) | Inițializare, poziții în tăvi, potrivirea, sortarea, rotația, culoarea, tranzitul și istoricul. |
| [game/controls.fh](game/controls.fh) | Prioritatea dialogurilor, butoanele, HSV, frecarea și schimbarea etapei. |
| [game/tactile.fh](game/tactile.fh) | Animația așezării, atingerea lemnului, particulele, modelele uneltelor și urmele de lac. |
| [game/render.fh](game/render.fh), [game/views.fh](game/views.fh) | Proiecție 3D, straturi 2D și selecție, compoziția fiecărui ecran, galerie, fotografie fără interfață. |
| [game/library.fh](game/library.fh) | Catalogul, validarea documentelor, salvarea, reluarea, ordinea galeriei și ultimele culori. |
| [game/audio.fh](game/audio.fh) | Sursele audio, variațiile, nivelurile, mișcarea și răspunsul muzicii. |
| [game/orbit](game/orbit) | Subset local al utilitarelor CLove pentru noduri, modele și istoric. Se împachetează împreună cu jocul. |
| [levels](levels), [tools](tools), [art](art) | Proiectele editabile, generatoarele, geometria sursă și exporturile brute. |
| [game/models](game/models), [game/art](game/art), [game/sound](game/sound) | Modele texturate, interfață și sunet folosite la rulare. În pachet intră tot dosarul `game/`. |
| [tests](tests), [docs](docs) | Scenarii reproductibile și repere vizuale și audio. Rezultatele locale generate în `captures/` sunt ignorate de Git. |

Starea comună este harta FH `game`, transmisă în funcții ca `g`. Traseul principal este `home → sort → sand → fit → finish → end`. Modul creativ intră la `fit`. Există și `gallery`, iar meniul, ghidul, mixerul, confirmarea și inspecția folosesc `g.overlay`. Separă modificările persistente din `g.doc_data` de stările de moment cum sunt selecția, gestul, particulele sau animația. CLove folosește API cu punct, de exemplu `love.graphics.draw`, iar resursele native folosesc metode precum `model:draw()`. Păstrează numele callback-urilor `love_load`, `love_update`, `love_draw` etc.

### Cameră, contur și materiale

- Cadrul logic are 1280 × 800. Se păstrează proporțiile cu `zoom = min(w/1280, h/800)`, iar originea este centrată. Transformă coordonatele cursorului cu inversa aceleiași transformări. Verifică și 984 × 632 și 1152 × 648 la modificări.
- Camera privește de sus, cu înclinare de −π/2. Obiectele ridicate deasupra blatului sunt reproiectate în `solid` pentru a rămâne sub cursor. Nu modifica independent coordonatele de desen și cele de interacțiune. Centrul capacului la montaj este (420, 386). O unitate pe capac reprezintă 0,6 mm. Sculta are axa verticală Z, iar GLB axa Y.
- Capacul are latura de 528 unități. Pivotul furnirului e în centrul feței superioare, iar grosimea este 3 mm. [model.py](tools/model.py) definește profilurile convexe și mărește decupajele de 1,022 ori. Verifică marginile și suprapunerile pe axe separatoare. Tot el scrie contururile din `game/pattern.fh` și catalogul `game/patterns.json`. Editează sursele din `levels/` și generatorul, apoi regenerează.
- Bancul are 172 de corpuri Sculta, 29.532 de triunghiuri și 12 texturi integrate. [bench.py](tools/bench.py), [bench_finish.py](tools/bench_finish.py) și [bench_material.py](tools/bench_material.py) construiesc geometria și materialele. [equipment.py](tools/equipment.py) generează 108 corpuri pentru tăvi, bloc și pensulă. Numele plaselor folosite în joc sunt `bench`, `rack`, `loose`, `sanding`, `sorting`, `pad` și `brush`. Fiecare capac conține `box`, `leaf`, `kite` și `gem`. Piesele comune sunt încărcate din primul model, capacele suplimentare se încarcă la cerere.
- Păstrează [Sculta](art/bench.sculta), [GLB brut](art/bench.glb), [PNG](art/bench.png), [SVG](art/bench.svg) și [raportul strict](art/bench.log) separate de [GLB-ul de joc](game/models/bench.glb). [Exportul comun](tools/sculta_asset.py) folosește Sculta 0.4.7 cu `--strict --scene --pivot origin`. Verifică `WT=ok NM=0 B=0`, dimensiunile, orientarea, pivotul și o captură reală CLove. Urmează [convențiile proiectului](../../../../art/sculta/README.md).
- Fibra colorabilă, strălucirea, unele umbre și contururile sunt straturi 2D peste geometrie. Luciul parțial folosește 60 de benzi de decupare. Starea salvată reține lacul final ca valoare booleană. Nu se salvează traseul fiecărui fir de pensulă. În [ui.py](tools/ui.py) și [ro.py](tools/ro.py) se generează imaginile, variantele românești și dimensiunile din `game/sizes.json`.

### Salvări și compatibilitate

[game/library.json](game/library.json) este biblioteca inițială goală. La rulare normală, PhysFS montează deasupra ei directorul utilizatorului. Pe macOS este `~/Library/Application Support/Artisan Workshop/`. Nu publica biblioteca personală. Pentru verificări folosește scenariile temporare din [restart.py](tests/restart.py).

Schema 1 păstrează `works`, `colours`, `vol`, `ro` și, când se salvează, `musicRecall`. Fiecare lucrare reține `id`, indicele recalculabil `design`, modul, ordinea din tavă, etapa și documentul. Documentul conține starea de șlefuire pe trei rânduri, lacul și piesele. Fiecare piesă are profil, culoare RGB, orientare, starea sortării și indice de locaș, cu −1 pentru piesele libere.

- `resolveDesign` folosește identificatorul stabil. Pentru lucrări vechi fără ID, ordinea istorică este `atelier`, `moth`, `grove`. Nu reutiliza ID-ul unui model pentru altă geometrie. O lucrare incompatibilă poate face întreaga bibliotecă indisponibilă pentru scriere. Planifică migrarea înainte de a elimina modele.
- `remember` păstrează instantanee de document pentru anulare, cu maximum 80 de stări. Editarea după anulare golește istoricul de refacere. Animațiile și istoricul nu fac parte din fișier. Viața unei lucrări începe la prima modificare și continuă după închidere.
- `saveDocument` verifică textul citit înainte de înlocuire. Un fișier deteriorat se păstrează intact. La eroare de scriere, jocul avertizează și păstrează starea curentă în memorie. Nu deschide două instanțe pentru aceeași lucrare.
- `CLOVE_SCREENSHOT` dezactivează implicit salvările personale. `ATELIER_TEST_SAVE=yes` este rezervat copiilor temporare din teste. Nu îl activa în sursele distribuite.

## Sunet și compoziție

![Mixerul atelierului](docs/audio.jpg)

[Vals de arțar / Maple Waltz](docs/maple-waltz.m4a) este o compoziție originală pentru joc. [score.py](tools/score.py) conține cele 44 de măsuri, vocile, interpretarea, sinteza și reverberația circulară. În Re major, 3/4, tema trece de la pian cu pâslă la corzi de nailon, cu răspunsuri scurte de violoncel, o secțiune contrastantă și o revenire variată. Instrumentele sunt sintetizate. [WAV-ul din joc](game/sound/atelier.wav) are 120 s, stereo PCM16 la 32 kHz. Referințele de nivel sunt aproximativ −22 dBFS RMS și −7,5 dBFS la vârf. Bucla se păstrează între ecrane.

- Volumul global este 0,7. Valorile inițiale sunt 0,65 pentru unelte, 0,15 pentru ambianță și 0,16 pentru muzică. Preferințele salvate au prioritate, inclusiv valoarea zero din versiunea anterioară. M și pictograma notei refac ultimul nivel memorat. **De la început** repornește piesa.
- Opt contacte reale cu lemnul provin din Kenney Impact Sounds, CC0. [Creditele și proveniența](game/CREDITS.txt) rămân în pachet. Alege variații fără repetare imediată. Contactul cu tava e mai moale decât potrivirea în capac. Sunetul se declanșează la așezare, iar `seatWood` adaugă rezonanța corespunzătoare profilului și capacului.
- [sound.py](tools/sound.py) sintetizează ambianța stereo, atingerea inițială și bucle separate de frecare pentru șlefuire și lăcuire. Viteza schimbă nivelul și înălțimea sunetului. Deplasarea laterală controlează poziția stereo a uneltei. Muzica scade temporar cu până la 31% în timpul frecării și revine lin. Păstrează sliderele utilizatorului independente de această variație.
- [Exemplul cu gesturile din joc](docs/atelier-mix.wav) este o captură a ieșirii SDL, cu câștig general și estompare la capete. Ascultă pe căști și pe difuzoarele unui laptop. Pentru înlocuirea sintezei cu înregistrări proprii, înregistrează separat ridicări, lemn pe pâslă, lemn pe lemn, treceri scurte și lungi de șmirghel, pensulă și liniștea atelierului. Păstrează originalele și drepturile de utilizare documentate. Nu s-au primit încă înregistrări din atelierul real.

## Verificări și predare

Versiunea inițială a fost construită cu CLove `9e266b2`. Integrarea a fost verificată pe `master` la `81edb3e`, după actualizările API și audio. Mașina de test a fost un Mac M4, cu CLove 0.8.0, FH 1.0.rc6 și OpenGL 4.1 Metal. Folosește [instrucțiunile de generare](levels/README.md#generare) dacă modifici conținut. Versiunea macOS arm64 se construiește local prin [package.sh](tools/package.sh). Scriptul include licențele, verifică biblioteca goală, semnează local și testează arhiva. Nu există notarizare Apple sau pachet iOS.

Comenzi din dosarul atelierului, după compilarea CLove

```sh
./tests/run.sh route
./tests/run.sh catalog
./tests/run.sh narrow
./tests/run.sh wide
python3 tests/sdl.py
python3 tests/restart.py --identity
python3 tests/music.py --wrap
./tools/preview.sh fit
./tests/run.sh mix
python3 tests/check.py
./tools/package.sh
./tools/preview.sh fit zip
```

- `route` verifică ambele moduri, gesturi valide și greșite, anulare, culori, focalizare și finisaje pe rozetă. `catalog` parcurge **fiecare** model de două ori cu piese interschimbate. Testul SDL injectează evenimente de mouse într-un executabil separat și se bazează pe generatorul CMake Unix Makefiles. Testele de relansare verifică identitatea macOS temporară, păstrarea pieselor, redeschiderea, fotografiile, ștergerea, volumele și o salvare trunchiată.
- Verificările dedicate primelor trei modele cunosc ordinea lor inițială. Dacă schimbi ordinea, actualizează scenariile de selecție prin ID. Testul cu `--extra` descris în ghidul de niveluri adaugă Mugur într-o copie temporară și verifică stabilitatea modelelor și a bibliotecii. [check.py](tests/check.py) compară și pixeli din capturi. Generează cadre proaspete pentru validarea schimbărilor vizuale, altfel se folosesc imaginile din documentație.
- `music.py --wrap` trece efectiv prin capătul piesei. În versiunea mojoAL verificată, pozițiile PCM16 sunt raportate în pași de dimensiunea unui float. Corecția pentru căutarea lângă final este locală testului. Jocul caută doar poziția zero. Recontrolează acea presupunere la actualizări audio. `python3 tests/music.py` înregistrează secvența de probă pe dispozitivul SDL de fișier.
- Din rădăcina motorului, rulează și `tools/check.sh` cu dependențele din [AGENTS.md](../../../../AGENTS.md). Testele atelierului sunt separate de suita motorului. Nu include executabile, cache-uri, preferințe personale sau capturi de test nerevizuite în modificările publicate.

### Cum decidem dacă un model nou funcționează

Joacă o dată cu sunet și o dată fără, urmărește forma independent de culoare și încearcă o compoziție foarte diferită de cea din meniu. Verifică marginile și locașurile apropiate, o piesă întoarsă la 180°, un gest greșit, reluarea din galerie, o nuanță proprie și ambele finisaje. Compară vizual [cadrul de lucru](docs/bench.jpg) și [rezultatul fără comenzi](docs/portrait.jpg). Întreabă jucătorul ce i-a plăcut să atingă, unde a ezitat, dacă s-a simțit liber să aleagă și dacă ar reveni pentru alt model. Criteriul este experiența relatată. Testele automate nu înlocuiesc joaca observată.

## Idei discutate pentru mai târziu

- **Intarsie în lemn.** Următorul pas natural este conținutul nou în sistemul existent. Sunt posibile geometrii simple, motive figurative, un portret de pisică sau motivul jucăuș Pisu, panouri, capace de cutii ori fronturi de sertar. Niciun personaj nu este obligatoriu. Marchetăria cu furnir și încrustația în locașuri sunt meșteșuguri înrudite. Jocul simplifică procesul pentru claritatea gesturilor.
- **Marchetărie din paie.** A doua direcție prioritară din viziune. Sortezi după culoare, lungime sau stare, cureți, aplatizezi și colorezi opțional, apoi orientezi fibra în zone definite. Explorează reflexiile și foșnetul înainte de extinderea catalogului.
- **Metal.** Cuie, șuruburi și nituri clasificate după lungime, mărime, formă și cap. Poate funcționa ca activitate de sine stătătoare sau ca pregătire pentru un obiect. Nu este implementat.
- **Alte propuneri.** Piele și intarsie în piele, sidef, pietra dura, mozaic, kintsugi, restaurare, legătorie, ceasornicărie, bijuterii, broderie și tipar. Introdu o tehnică numai dacă îmbogățește gesturile comune ale atelierului. Evită fragmentarea în minijocuri fără legătură.
- **Platforme și confort.** iOS rămâne amânat. La reluare trebuie evaluate randarea 3D pe dispozitiv, orientarea, dimensiunea zonelor tactile, vizibilitatea sub deget, întreruperile, alternativele la taste și vibrațiile discrete opționale. Paritatea mobilă nu a fost verificată.

Pentru următoarea predare, consemnează ce s-a schimbat, ce s-a testat, ce rămâne ipoteză și ce reper vizual sau sonor ilustrează schimbarea. Actualizează acest document și ghidul de niveluri dacă se schimbă regulile conținutului.
