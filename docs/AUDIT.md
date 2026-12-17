# Aurelia · audit de producție, Faza 0

Referința este commitul `d924586` de pe `codex/aurelia-3d`, cu tag local
`aurelia-phase0-reference`. Versiunea dinaintea reorganizării jocului este
`bef551d`. Baza publică folosită la pornire a fost `bec85dd`. Auditul privește
codul local și aplicația rulată pe Mac. Nu presupune că master conține aceste API-uri.

După referință, verificarea Linux a identificat o semnătură de finalizator
incorectă la os_time. Corecția `09c39c0` acoperă și imaginile, sursele audio,
tween-urile și containerele UI. Nu schimbă scena.

## Ce se poate juca

![Stația 07 din aplicația macOS](../opt/data/example_aurelia.png)

Din rădăcina CLove urmează [instrucțiunile de build](../opt/examples/fh/aurelia/README.md).
Jocul începe pe insulă, cu stația în față. Se pot explora exteriorul și hangarul,
conduce roverul, împinge lăzi, opri temporar roboții și activa balizele.
La 3/3 poți continua explorarea sau apăsa R pentru a reîncepe.

| Cerință verificată | Observație | Dovadă și limită |
|---|---|---|
| Mac M4, C, FH, OpenGL | Build Release arm64. SDL 3.4.16, OpenGL 4.1 Metal, GLSL 4.10, FH 1.0.rc6 | Executabil lansat și din bundle. Semnătură ad-hoc locală. Distribuirea notarizată rămâne separată. |
| Insulă, apă, vegetație, planetă, Stația 07 | Geometrie GLB, cer pe o cupolă, ocean cu UV animat, hangar accesibil | Capturi din exterior și interior. Textura fină a stâncilor și ierbii contrastează cu roverul. Planeta din această versiune are inele și tonuri calde. |
| Rover cu șase roți | E, urmărire din spate, direcție, viteză indicată, două ieșiri verificate cu raze | Scenariu drive și reintrare în mers pe jos. Corp unic cu rotație controlată. Viteza afișată derivă din viteza comandată. Fără suspensie pe roți. |
| Roboți și scanner | Trei patrule bipede, vizor cyan, picioare procedurale, unealtă cu patru celule vizuale | Click stânga sau F, impuls pe ladă, oprire temporară. Fără schelet importat, percepție sau decizie tactică. |
| Trei balize | O activare pe baliză, culori schimbate, mesaj la final | Test de dublă activare și resetare. Nicio poartă A/B → C, schimbare a cerului sau salvare încă. |
| FPS și HUD | Mișcare, sprint, săritură, radar, încărcarea scannerului, panou contextual, pauză | SDL injectează Esc în joc și în pauză. P suspendă jocul. HUD în engleză. Bara reprezintă reîncărcarea scannerului. |
| Audio | Două fișiere WAV sintetizate, încărcate prin OpenAL | Testul de redare și apelurile din joc trec. Mixajul, percepția umană și vocile rămân de evaluat. |

## Unde se lucrează

Căile FH de mai jos sunt relative la [opt/examples/fh/aurelia](../opt/examples/fh/aurelia).

| Sistem | Implementare actuală | Ce se păstrează |
|---|---|---|
| Pornire și evenimente | `src/main.c`, `src/fh_mainactivity.c`, `src/keyboard.c`, `src/mouse.c` | Intrarea SDL, starea din love_load protejată la GC, callbackurile opționale. Evenimentele SDL sunt acum citite după prezentare. |
| API FH | `src/fhapi/namespace.c`, `src/fhapi/*.c`, `src/scene3d/{scene,model}.c` | 575 funcții în buildul cu 3D, inclusiv 13 operații scene și șase nume pentru modele și desen. [Catalogul de apeluri](../SKILLS.md) și [exemplul minim](../opt/examples/fh/aurelia/examples/minimal.fh). |
| VM | `src/3rdparty/FH/src/{vm,gc,value,program,parser}.c` | Colectare repetată, rădăcini temporare C, capturi relocate, valori reținute de resurse și tabele de metode. gc_info exclude buffere separate, pool și resurse externe. |
| Randare | `src/scene3d/render.c`, `display.fh`, `generate.py`, `export.py` | Biblioteci GLB cu mesh-uri denumite, instanțe cu transformări proprii, texturi incluse, patru straturi, stare GL restaurată la ieșire. Ierarhiile glTF, animațiile scheletale și texturile externe lipsesc. |
| Fizică | `src/scene3d/scene.c`, `level.fh`, `motion.fh`, `actions.fh` | Box3D C17 direct, pas 60 Hz cu patru subpași, maximum 384 corpuri. Scena curentă folosește 41 volume statice de teren, jucător, rover, trei balize, nouă lăzi și trei patrule. |
| Joc | `main.fh`, `tuning.fh`, `level.fh`, `motion.fh`, `actions.fh`, `hud.fh` | [Orbit](../opt/packages/orbit/README.md) furnizează comenzile, ceasul, grupul de modele și corpul roverului. Un singur punct de legătură pentru callbackurile fără argument de stare. |
| Editor | `opt/packages/editor`, `opt/packages/scene`, `opt/examples/fh/game` | Document, selecție și istoric există deja. [Analiza componentelor](EDITOR.md) explică limita actuală de 40 de anulări. |
| Verificări | `tools/check.sh`, `tests/`, `checks.fh`, `.github/workflows/check.yml` | Teste FH, pixelii 2D, API, input, modele, Orbit, traseul balizelor și bundle local. Valul 0 adaugă comparația automată a capturilor. |

## Numere și poziții care mai trebuie migrate

- `level.fh` grupează punctul de pornire, orientarea, balizele, lăzile, patrulele și dimensiunile corpurilor. `terrain.fh` este generat. Ambele surse trebuie înlocuite prin importul fidel în scena V0-02. Pozițiile testelor rămân în fixture-uri.
- `generate.py` combină geometrie, plasarea decorului, coliziuni și generarea de sunete. Nu modifica parametrii de amplasare la export după ce scena devine autoritară. Separă elementele care trebuie mutate individual de geometria fixă.
- `tuning.fh` păstrează temporar reglajele cu unități. `actions.fh` mai are toleranțe de sol. `display.fh` are punctele locale ale scannerului și robotului. `hud.fh` are geometria panourilor, culorile și textele. V0-03 trece valorile de joc în date validate.
- `scene.c` definește gravitația, densitățile, pragul de sol și limita de cadre. Bugetul, dimensiunile și unitățile trebuie diferențiate de reglajele jocului. `render.c` are lentila, distanțele de ceață, culoarea orizontului și viteza apei în shader.
- Exemplul Harbor folosește poziții demonstrative proprii. Un exemplu portabil Orbit nu trebuie să depindă de fișierele Aurelia.

## Măsurători locale

Apple M4, Release, fereastră 1920 × 1080, VSync oprit, limitator intern de 120 cadre/s.
Comanda `python3 tools/profile_aurelia.py` creează o copie temporară, păstrează
camera de start, exclude primele 60 de intervale și măsoară următoarele 600.
În acest eșantion au avut loc 327 de pași ficși. Încărcarea din love_load a durat
13,89 ms cu resursele locale deja accesate. Timpul de pornire la rece rămâne separat.

| Măsură | Mediană | Percentila 95 | Interpretare |
|---|---:|---:|---|
| Interval între cadre | 9,262 ms | 10,876 ms | Include prezentare și limitator. Bugetul vizat este 16,6 ms. |
| Callbackuri FH cu apelurile native, fără step și finish | 1,174 ms | 1,596 ms | Include și trimiterea comenzilor grafice. Măsurarea nu izolează VM-ul. Pragul de 1,5 ms pentru FH rămâne de verificat. |
| Box3D cumulat pe cadru | 0,004 ms | 0,055 ms | Unele cadre nu conțin pas fizic. Bugetul vizat este 3 ms. |

Măsurarea descrie doar demonstratorul de pornire. Nu certifică terasa în patru lumini,
un vârf de încărcare cu 12 decizii și opt animale sau stabilitatea timp de 30 de minute.

`tests/bench_api/main.fh` face opt serii de 300.000 de citiri cu aceeași sumă.
Pe M4, o iterație a durat aproximativ 8,3 ns prin funcția directă, 28,8 ns prin
map, 15,9 ns prin metoda cu două puncte și 8,5 ns printr-o referință locală.
În bucle scurte repetate se poate păstra funcția local. Aceste măsurători nu
estimează viteza unei operații GPU.

Într-o comparație separată între FH din `bec85dd` și versiunea actuală, 200.000 de
iterații cu șiruri, hărți și tablouri temporare au folosit aproximativ 166,3 MB
și 8,7 MB RSS maxim. Mediana a trei rulări a fost 71,1 ms și respectiv 49,9 ms.
Funcția churn din testul `test_gc_pressure.fh` reproduce alocările. Pragurile de
timp și RSS nu sunt aserțiuni portabile.

## Riscuri și abateri

1. Este un demonstrator de explorare. Meniul, campania, luptele, creaturile, eclipsa, salvarea și finalul din brief rămân planificate. Mersul pe pante, urcatul treptelor și platformele mobile nu sunt certificate. Capsula actuală folosește o singură rază de sol, iar geometria de coliziune este din cutii rotite doar în jurul Y. Impulsul pe ladă și blocarea la zid sunt testate.
2. Nu am găsit un navigator reutilizabil în joc. Propun un graf de puncte pe căi editate, cu distanța liberă pe segment pentru cele două raze de agent. Harta este mică, geometria simplă, iar această alegere păstrează proiectul în C. Verificarea pe trasee dificile precede orice extindere.
3. Butoanele, textele și stilul rămân cele ale demonstratorului englez. Brief-ul cere Esc pentru pauză și un catalog românesc. În prezent P deschide pauza, Esc închide, click stânga și F scanează. Schimbarea comenzilor se face odată cu meniul. Textele engleze rămân implicite până la o decizie explicită de localizare.
4. Există culori și coordonate în sursele vechi. Paleta comună, verificarea texelilor, MSAA, cerul interpolat și comparațiile de la terasă aparțin V0-07. Niciun restilizaj global nu a fost aplicat.
5. Cele 60 de scripturi FH de nivel superior au trecut cu ASan și UBSan. Cele 74 de cazuri CLove și verificările suplimentare de input, 575 de aliasuri, Orbit, modele și Aurelia au trecut local. Sanitizatoarele nu acoperă încă întregul executabil grafic. Buildul are avertismente istorice, inclusiv versiunea de deployment a PhysFS. Verificările statice complete din V0-06 rămân deschise.
6. Worktree-ul inițial a fost protejat prin commituri după cererea explicită de publicare. Cele două PR-uri sunt în amonte prin fork, fără merge. Agenții lucrărilor anterioare au încheiat sau s-au oprit înainte de audit. Faza 0 s-a făcut individual. Valul 0 necesită aprobarea lui Vlad.
