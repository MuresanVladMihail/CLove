# Station 07 · contracte pentru integrare

**Valurile 0 și 1.** Secțiunea 1 descrie interfața executabilă. Secțiunile
2–6 păstrează și propunerile pentru valurile următoare. Pentru limitele
actuale ale documentelor consultă [formatul scenei](../opt/examples/fh/aurelia/data/README.md).
Modificările trec prin Arhitect.

## 1. Interfața de azi

- F5 validează configurația înainte să schimbe starea. F8 editează poziții în planul XZ. F6 scrie scena prin `love.filesystem.saveDocument(path, originalText, nextText)` și refuză o versiune originală depășită. Salvarea progresului din secțiunea 6 rămâne o propunere.
- F7 suspendă simularea pentru [terasa actuală](expedition/README.md). Tab comută la [cadrul-etalon V0-07](terrace/README.md). `love.scene.lighting` se apelează după `begin` și înainte de desenare. Paletele se aplică numai în cadrul curent. Modelul secundar `terrace.glb` nu adaugă corpuri fizice.

- Coordonate carteziene dreptace. Unitatea scenei este metrul. +X spre dreapta, +Y în sus, −Z înainte la orientare zero. Unghiurile din API sunt în radiani, timpul în secunde, vitezele în m/s. Yaw pozitiv virează spre dreapta, pitch pozitiv ridică privirea. Culorile HUD folosesc canale RGBA în intervalul 0–255.
- Poziția unui corp Box3D este centrul. Hx, hy, hz sunt semidimensiuni. Pentru o capsulă hx este raza. `rover` și `cargo` au originea în centrul fizic. Pentru actori noi originea vizuală va fi între tălpi. Un decalaj local din prefab aliniază cele două origini.
- `love_load()` returnează starea. `love_update(dt, state)` și `love_draw(state)` o primesc. `love_keypressed(key)` primește [nume, cod, repetare]. `love_mousepressed(mouse)` primește [x, y, buton]. Esc produce `escape`. Citirea prin `isDown` acceptă și `esc`.
- `love.scene.load(file)` înlocuiește lumea. `body`, `position`, `place`, `move`, `step` și `trace` operează pe ID-uri numerice. `mouse` și `capture` controlează privirea. `begin`, `draw`, `drawBody`, `finish` delimitează randarea. [Semnături exacte](../opt/examples/fh/aurelia/README.md).
- `love.model.new(mesh)` rezolvă un nume în biblioteca principală. `new(file, mesh)` încarcă o bibliotecă secundară în aceeași scenă. `new(file)` cere un singur mesh denumit. `unload(file)` eliberează memoria unei biblioteci secundare: modelele făcute din ea devin invalide, iar un nou `new(file)` o încarcă din nou. Modelele împrumută datele GL ale scenei. Reîncărcarea invalidează instanțele și ID-urile de corp. `model:setRotation(pitch, yaw, roll)` și `scene.draw(..., yaw, pitch, scale, layer)` au ordini diferite. Preferă instanțe pentru transformări persistente.
- Funcțiile native se apelează doar ca `love.zonă.nume` (sau ca metodă pe resursă); forma `love_zonă_nume` nu mai există pentru scripturi. Un obiect nativ primește implicit receptorul prin `:`. Un obiect Orbit leagă receptorul într-o închidere și folosește punctul. Nu expune adrese C în scripturi. Pentru resurse grafice folosește doar obiecte opace verificate.
- OrbitClock acumulează cel mult șase pași de 1/60 s pe cadru. Box3D avansează în patru subpași. În jocul de azi ceasul nu interpolează încă randarea. `scene.finish()` restaurează starea 2D. După afișare, motorul limitează cadrele cu randare 3D la circa 120 cadre/s. Timpul de prezentare intră în buget o singură dată, inclusiv când un cadru are mai multe treceri 3D.

### Arena F9

`love.arena.new(combatJson, sceneJson, source)` construiește o simulare
independentă și întoarce un obiect opac. Colectorul FH eliberează obiectul
și interpretorul separat al deciziilor. Fiecare apel `step` avansează un pas
de 1/60 s. `state` copiază valorile și evenimentele acelui pas.
După `scan`, `love.arena.step` acceptă opțional trei valori finite în metri,
`rightM, upM, forwardM`, măsurate din ochi în axele camerei. Se transmit
împreună. Adâncimea este pozitivă și distanța se încadrează în raza armei.
Fără ele se păstrează tragerea din ochi. În F9, [poziția armei](../opt/examples/fh/aurelia/game/arena/weapon.fh)
determină originea proiectilului, iar vizorul stabilește ținta. Acoperirea
dintre ochi și țeavă poate opri lovitura. Evenimentul `shot` conține poziția
de lansare, iar `state.shots[i].age` numără pașii de simulare ai proiectilului.

Consumă evenimentele o dată pe pas. Un eveniment conține `tick`, `seq`,
`kind`, `source`, `target`, `x`, `y`, `z`, `arc` și `shield`.
ID-urile sunt locale instanței. `restart` schimbă generația tuturor
sloturilor. `reload` păstrează programul anterior dacă verificarea
candidatului eșuează. O excepție în luptă este înregistrată cu linia
și ID-ul robotului, iar roboții se pun la adăpost până la următorul F5.
Vezi [controlerul FH](../opt/examples/fh/aurelia/game/arena/arena.fh) și
[testele fără fereastră](../tests/aurelia/duel.c).

## 2. Identitate și durată de viață

| Identitate | Domeniu | Regula |
|---|---|---|
| ID de document | JSON, editor, salvare | Șir unic, stabil la redenumire și reordonare. Duplicarea alocă alt ID. Referințele se validează după citire. |
| ID de entitate | Simulare și FH | Întreg pozitiv opac de generație și slot. Zero înseamnă absent. La ștergere se invalidează înainte de reutilizare. Un ID expirat produce eroare identificabilă. |
| ID de corp | CLove, pe durata scenei | Astăzi codifică revizia scenei și indexul corpului. Nu este suficient pentru reutilizarea individuală a entităților din V1-01. |
| Resursă vizuală | C și handle FH | Geometria aparține bibliotecii. Transformarea aparține instanței. Descărcarea precede distrugerea contextului GL. |

O salvare folosește ID-uri de document. Reconstruirea creează o mapare proaspătă
către ID-uri de execuție. Scripturile nu păstrează indecși în tablouri drept
identitate. Modificările editorului se aplică documentului, simularea rulează pe
o copie a stării de joc.

## 3. Pasul și evenimentele propuse

1. Eșantionează intrarea. Consumă evenimentele de apăsare o singură dată. În pauză sau în editor îngheață acumularea.
2. Livrează coada din pasul precedent către misiune. Aplică comenzile validate în ordinea emiterii.
3. Actualizează percepția din lume. Păstrează ultima observație validă.
4. La 10 Hz actualizează o fracțiune de agenți pe pas, cu faza determinată prin ID modulo 6.
5. Aplică intențiile de mișcare. Avansează Box3D exact o dată.
6. Rezolvă interacțiunile și modificările de stare. Publică evenimentele fără reapelare recursivă în același pas.
7. Predă efectele către prezentare. Interpolează doar reprezentarea vizuală. Păstrează două transformări consecutive și fracția ceasului.

Un eveniment este o valoare copiată cu câmpurile `tick`, `sequence`, `name`,
`entity` și `data`. Ordonează crescător după tick și sequence. Înainte de alocarea
numerelor de ordine, sortează rezultatele fizice echivalente după ID stabil.
Semnătura propusă este `on_event(name, entity, data)`. Înregistrarea testului
include numărul pasului, secvența și sămânța de simulare.

| Eveniment | Câmpuri în data |
|---|---|
| beacon_lit | beacon, count, order |
| noise | position, radius_m, kind, emitted_tick |
| creature_bloomed | cause_id, position |
| faction_changed | from, to, relation |
| checkpoint | key, scene_id |
| shield_broken | source_id |
| enemy_died | source_id, cause |

`noise` alimentează sunetul și comportamentul din joc prin aceeași înregistrare.
Niciun sistem de prezentare nu are dreptul să modifice lumea în timp ce o desenează.

## 4. Puntea FH propusă

`ai_decide(kind, snapshot)` produce o intenție validată de gazdă. Snapshotul
conține valori simple, fără referințe mutabile la lume. Câmpurile agreate sunt
`hp`, `shield`, `dist`, `sees_player`, `lost_t`, `alert`, `has_token`, `allies`,
`leader_lost_t`, `grenade_near`. Nu se transmite poziția reală nevăzută.

| Familie | Comenzi prevăzute în brief |
|---|---|
| Misiune | objective_set(key, n, total), beacon_set(id, state), world_phase(name), checkpoint(key), timer_start(name, seconds) |
| Populare | spawn_squad(prefab, zone), squad_set_order(squad, order), herd_set_state(herd, state), faction_set(a, b, relation) |
| Prezentare | radio_play(key), sky_phase(name, seconds), flowers_react(position, radius_m) |

Pentru campanie, separă recepția radio de la *Prag*, vocea locală a Ilincăi
și înregistrările de arhivă. Pierderea contactului cu nava nu întrerupe
automat legătura din cască. Întreruperea locală din Depozit oprește vocea
și subtitrările Ilincăi și anulează replicile în așteptare. Sunetele private
din cască nu emit `noise`. Vezi [regulile de dialog](../BRIEF_AURELIA_V3.md#ilinca-în-cască).

Validează comenzile la granița FH/C. Păstrează intenția sigură când un script
eșuează. Raportează fișierul, linia, ID-ul și numele funcției. F5 compilează și
validează o versiune separată înainte de schimb. Dacă eșuează, păstrează
versiunea activă și starea misiunii. Nu hot-reload în mijlocul unui pas.

## 5. Document și date propuse

Rădăcina jocului rămâne `opt/examples/fh/aurelia/`. Editorul și jocul vor citi
`data/scenes/nivel_01.json` prin aceeași implementare. Scena 3D are propriul
format v1. Nu o direcționa către migratorul de tile-uri. Forma minimă pentru
un test de structură este în [data](../opt/examples/fh/aurelia/data/README.md).

| Înregistrare | Câmpuri obligatorii și validare |
|---|---|
| Scene | version întreg, id stabil, terrain cale GLB relativă, entities, triggers, paths și cover ca liste. Versiuni noi necunoscute refuzate. |
| Entity | id, name, prefab, position [x,y,z]. rotation [x,y,z,w] quaternion unitar, implicit identitate. scale [x,y,z] pozitivă, implicit unitară. props include numai diferențele validate față de prefab. |
| Prefab | id, model, origine locală, tip, proprietăți cu tip, valoare implicită și limite. Referințele lipsă indică ID-ul și proprietatea. |
| Trigger | id, formă box sau sphere, position, half_extents sau radius_m pozitiv, event și target valid. O baliză necesită o zonă asociată. |
| Path | id unic, robot prin ID de patrulă, points cu 2–128 poziții XYZ finite pe sol, loop false și clearance_m cel puțin jumătate din lățimea paletului. Un singur traseu per robot. Capetele sunt punctele de apropiere ale comenzii. |
| Cover | id, position, normal unitară, tip. O rezervare aparține simulării. |

Un singur sistem de unități. Coordonate finite, căi în pachet, nume de mesh
cunoscute, ID-uri fără dubluri, verificare de suprapunere la plasare. Căutări
prin nume univoc sau proprietăți. Refuză numele ambiguu.

Scriere UTF-8 deterministă, chei în ordine canonică, ordinea listelor semantice
păstrată, normalizare numerică stabilă, LF final. Verifică semnătura fișierului
inițial înainte de suprascriere. Scrie temporar alături, verifică închiderea și
înlocuiește atomic. Copia automată la 120 s nu schimbă originalul. Migrările
sunt incrementale, validate separat. O eroare lasă documentul activ intact.

Valorile de joc se grupează după domeniu, fiecare cu versiune, tip, unitate
și limite. Pentru vizual, `palette.json` conține 4–6 tonuri per material și
densitatea comună de 16 texeli/m. `sky.json` conține patru stări cu top,
horizon, light și shadow. Interpolarea durează 20–30 s. Valorile istorice
din secțiunea 2 a brief-ului păstrează reproductibile capturile F7 și F9.
Geometria existentă a coastei păstrează [arhiva Blender](../art/expedition/).
[Sculta](../art/sculta/) produce modelele noi, în `maintenance.glb`. Jocul
le încarcă drept bibliotecă secundară după fiecare `scene.load`. Originea
transportorului salvat rămâne cea din scena inițială. Centrul corpului adaugă
decalajul vertical din prefab. Șenilele și catargul sunt componente distincte.
În profilul de amurg, al optulea parametru opțional din `scene.lighting`
conține azimut, elevație, rază unghiulară în radiani și intensitatea granulației.
F7 citește `terrace_sky.json` și `terrace_palette.json` pentru arhivă.
`scene.draw` acceptă straturile 0 (lume), 1 (cer procedural), 2 (apă),
3 (armă) și 4 (cer pictat centrat pe cameră, la adâncimea maximă).
Sfera fiecărui model din stratul 0 include scara la desenare. Se omit
doar obiectele complet în afara câmpului vizual.

[Proba de coastă](coast/README.md)
folosește `art/coast/data` și un GLB separat. Se înlocuiesc doar cerul și
biblioteca de modele într-o copie temporară a jocului. Captura după schimbare
trebuie să reproducă toate transformările primului cadru.

[Furtuna](storm/README.md) repetă cadrul cu două variante de HUD. Copia
temporară primește un alt `arena_hud.fh` doar pentru a treia captură.
Radarul rămâne identic în ambele variante. Fișierul Blender păstrează
geometria completă. Exportul GLB al acestei probe poate omite triunghiurile
statice vizibile exclusiv din alte unghiuri.

## 6. Salvare propusă

Document separat de scenă. Câmpuri obligatorii pentru v1 sunt version, scene_id,
mission, checkpoint, beacon_order, player, inventory, rover, difficulty, statistics
și spared_robots. Conținutul trebuie să corespundă versiunii scenei. Ordinea
balizelor nu admite duplicate, iar C necesită A și B. Verifică integritatea
înainte de înlocuire. Un fișier corupt dezactivează Continue și afișează un mesaj.
Nu salva în cădere sau în timpul unei lupte. Verifică ambele ordini, reluarea
fiecărui checkpoint și absența duplicării după reîncărcări repetate. În
campanie, păstrează și starea legăturii din cască și identificatorii replicilor
consumate. După geamul din Depozit, o reîncărcare păstrează tăcerea Ilincăi.
