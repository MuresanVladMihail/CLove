# Artisan Workshop · 0.3.0

Joc de intarsie pentru desktop, verificat pe Mac cu Apple Silicon. **[Predarea completă pentru următorul agent](HANDOFF.md)** include viziunea, direcția vizuală și sonoră, reperele pentru niveluri, contractele de salvare și verificările.

![Masa de lucru și fluturele](docs/moth.jpg)

## Pornire din rădăcina CLove

Resursele de joc sunt incluse. Pe macOS cu CMake și instrumentele Xcode instalate, rulează

```sh
cmake -S . -B build -DCLOVE_3D=ON -DUSE_FH=ON -DSTATIC_LIB=OFF -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build --target clove -j 6
cd opt/examples/fh/artisan-workshop
(cd game && ../../../../../build/clove)
```

Pornește în directorul `game/`, unde se află [main.fh](game/main.fh). Toate comenzile de mai jos presupun că te afli în `opt/examples/fh/artisan-workshop/`. Pentru o aplicație macOS arm64 și o arhivă locală rulează `./tools/package.sh`. Aplicația este semnată local, fără notarizare Apple.

[Atelier](docs/home.jpg) · [Sortare](docs/sort.jpg) · [Șlefuire](docs/sander.jpg) · [Montaj](docs/fit.jpg) · [Baiț](docs/mix.jpg) · [Lăcuire](docs/coat.jpg) · [Galerie](docs/gallery.jpg)

## Prima lucrare

Alege cu săgețile **Rozetă**, **Fluture de lună** sau **Ramuri de măslin**. Toate sunt disponibile de la început. Butonul **EN** schimbă limba în engleză. Butonul **?** arată comenzile.

- În **Atelier complet**, mută piesele din stânga pe rândurile cu același contur. Poți repeta sortarea. Pentru a șlefui, ține apăsat și treci cu mouse-ul peste fiecare rând. Poți alege **Asamblează** oricând în etapa de șlefuire.
- În **Creație liberă**, piesele sunt deja pregătite. Alege una și trage-o pe capac sau apasă pe piesă și apoi pe locaș. Folosește **R**, rotița sau încă un clic pe piesa liberă pentru a o roti cu 45°. **H** evidențiază timp de câteva secunde locașurile libere cu aceeași formă.
- Alege o mostră sau apasă **Mix**. Bara de sus schimbă nuanța. În dreptunghi, mergi spre dreapta pentru saturație și în sus pentru luminozitate. O piesă montată poate fi recolorată sau trasă înapoi în tavă.
- **Z** anulează o acțiune, iar **Y** o reface la sortare și montaj. **F** comută pe ecran complet. **Esc** închide un dialog, deschide pauza sau iese din meniul principal.
- După montaj, apasă **Finisează**. Alege **Gata** direct pentru lemn natur sau trage pensula peste capac. **Gata** uniformizează un strat început. Poți aplica ori îndepărta lacul și poți modifica ulterior lucrarea.
- În **Lucrările mele**, apasă pe capacul central pentru a-l vedea de aproape. Apasă **P** sau **Salvează PNG** ca să păstrezi o fotografie fără comenzi în `~/Pictures`. Rezoluția este cea a ferestrei. Clic pe capac revine la galerie.

## Continuitate

Jocul creează o intrare în galerie la prima modificare și salvează local după gesturi. **Continuă** deschide ultima lucrare folosită. Poți lăsa mai multe proiecte în lucru. Redeschiderea actualizează aceeași lucrare, iar un proiect nou creează alta. Ștergerea cere confirmare. Se păstrează inclusiv orientarea pieselor, etapa, cele cinci amestecuri recente, limba și volumele. Istoricul de anulare rămâne în sesiunea curentă.

Fișierul este `~/Library/Application Support/Artisan Workshop/library.json`. Pentru o copie de rezervă, copiază-l cu jocul închis. Dacă fișierul este deteriorat sau incompatibil, jocul îl lasă intact și afișează un avertisment. Evită editarea simultană în două instanțe. Dacă versiunea de pe disc s-a schimbat între timp, jocul oprește suprascrierea.

## Note de design

Forma și orientarea decid potrivirea. Piesele cu același profil sunt interschimbabile. Culorile din meniu sunt exemple. Nu există cronometru, scor, progresie impusă sau evaluare estetică. Cele două moduri folosesc aceeași masă și aceleași reguli de montaj.

Bancul, scândurile, accesoriile, tăvile, uneltele, capacele și piesele sunt modele 3D Sculta. Bancul conține 172 de corpuri, 29.532 de triunghiuri și 12 texturi integrate. Camera fixă păstrează conturul fiecărui locaș aliniat cu zona de interacțiune. Interfața, fibra colorabilă, unele umbre și stratul de luciu sunt suprapuneri 2D. [Sursa bancului](art/bench.sculta) · [Modelul texturat](game/models/bench.glb) · [Desenul tehnic](art/bench.svg)

## Vals de arțar

[Ascultă piesa integrală](docs/maple-waltz.m4a) · [Ascultă un fragment cu uneltele în joc](docs/atelier-mix.wav) · [Vezi mixerul](docs/audio.jpg)

**M** sau nota muzicală din meniu oprește și pornește muzica la volumul memorat. O instalare nouă pornește la 16%. Jocul respectă nivelul din salvările vechi, inclusiv zero. În panoul cu unde sonore poți relua piesa de la început și regla separat lemnul și uneltele, ambianța și muzica.

Compoziția originală are 44 de măsuri în 3/4, în Re major. Tema trece de la pian cu pâslă la corzi de nailon, cu răspunsuri de violoncel. Toate timbrurile sunt sintetizate. [Partitura și sinteza](tools/score.py) generează [bucla stereo de 120 de secunde](game/sound/atelier.wav). Piesa continuă la schimbarea modelelor. Frecarea pensulei și a șlefuitorului urmează mișcarea mâinii. Muzica se retrage ușor în timpul acestor gesturi și apoi revine.

Cele opt eșantioane de lemn provin din Kenney Impact Sounds, sub CC0. [Generatorul de efecte](tools/sound.py) produce textura șlefuirii, pensula, ambianța stereo și rezonanța capacelor. [Credite](game/CREDITS.txt). Fragmentul de joc este captat digital din CLove, cu nivelul general ridicat pentru audiție și estompare la capete. Rămâne utilă evaluarea ASMR în căști și compararea cu înregistrări proprii din atelier.

## Dezvoltare

Pentru modele noi, vezi [ghidul de niveluri](levels/README.md). [Codul jocului](game/main.fh) folosește CLove, FH și Orbit. [Aurelia](../aurelia/README.md) a fost referința tehnică pentru modelele 3D. [Sursele Sculta](art/bench.sculta), [generatorul de texturi](tools/finish.py) și [testele](tests/) sunt incluse.

[Scriptul de împachetare](tools/package.sh) construiește o aplicație nouă, verifică semnătura, generează arhiva și păstrează aplicația anterioară în `previous/`. [Capturile de referință](docs/) provin din joc. Testele folosesc temporar o bibliotecă separată.

| Verificare | Comandă |
|---|---|
| Toate modelele în ambele moduri | `./tests/run.sh catalog` |
| Erori de potrivire, gesturi, culori, sunet, finisaje și pierderea focalizării | `./tests/run.sh route` |
| Alte dimensiuni ale ferestrei | `./tests/run.sh narrow` și `./tests/run.sh wide` |
| Evenimente SDL de mouse prin executabil de test | `python3 tests/sdl.py` |
| Relansări cu director macOS temporar, galerie, PNG și salvare deteriorată | `python3 tests/restart.py --identity` |
| Exporturi Sculta, modele, imagini și culori, cu Pillow | `python3 tests/check.py` |
| Lansare din arhiva extrasă | `./tools/preview.sh fit zip` |

Pentru a verifica bucla efectivă în CLove folosește `python3 tests/music.py --wrap`. Comanda `python3 tests/music.py` redă o secvență de montaj și șlefuire și scrie mixajul în `captures/atelier-mix.wav`. Driverul SDL de test redirecționează numai sunetul jocului spre un fișier temporar. Pentru a regenera piesa și efectele folosește `python3 tools/score.py` și `python3 tools/sound.py` cu NumPy instalat.
