# AURELIA / STAȚIA 07: brief de producție pentru Codex

> Dezvoltarea este în pauză la Valul 1. [Starea la predare](docs/PROGRES.md) și [instrucțiunile de pornire](opt/examples/fh/aurelia/README.md) descriu versiunea jucabilă. Planul de mai jos rămâne pentru o eventuală reluare.

FPS sci-fi single-player construit pe CLove + FH + Box3D. Ia acțiunea deschisă din Halo 1, felul de a povesti din Half-Life 1 și fizica și tensiunea din Half-Life 2, cu lume, personaje, nume și design originale.

**Ținta:** demonstratorul actual devine un vertical slice: meniu principal, Nivelul 1 complet (16-20 minute), roboți și creaturi infectate, 3 arme, rover, salvare și final.

**Decizii creative · 17 decembrie 2026.** Ilinca este AI-ul din casca lui Sava și singura lui interlocutoare. Sava nu are replici. Jocul este integral în engleză. Direcția vizuală devine industrială, sobră și low-poly. Secțiunile 2, 3, 7 și 10 descriu experiența pe care o construim.

**Stadiu.** Valul 1 se poate juca pe F9, cu radarul actualizat și sunetul activ. Vlad a aprobat [furtuna și vizorul](docs/storm/README.md) pentru [întregul joc actual](docs/expedition/README.md). Păstrăm jocul, editorul, amplasările și capturile de referință. Proba de zece minute a arenei rămâne condiția separată pentru Valul 2.

---

## 0. Prompt de reluare

Pune fișierul în rădăcina proiectului și dă-i lui Codex textul de mai jos:

```text
Citește integral BRIEF_AURELIA_V3.md. Ești agentul principal (Arhitectul).

Lucrezi pe branch-ul local curent, inclusiv pe modificările necomise.
Sursa de adevăr pentru API-ul FH, CLove și motor este codul din acest
working tree, nu repo-urile publice de pe GitHub, care sunt în urmă.

Citește AGENTS.md, docs/PROGRES.md și docs/CONTRACTS.md. Reia de la ultima
etapă verificată. Păstrează sistemele funcționale și modificările locale.
Lucrează singur după Valul 0, conform indicației lui Vlad.

Pentru orice model 3D, inclusiv prototipuri și modificări, folosește întotdeauna [Sculta](art/sculta/README.md). Sursele Blender rămân în arhivă.
Furtuna și vizorul sunt aprobate și integrate.
Vezi docs/expedition și art/expedition. Păstrează studiile istorice în art/coast.
Jocul pornește cu sunetul activ. Testele automate folosesc ieșirea audio simulată.
Verifică separat condițiile de trecere între valuri din secțiunea 15.
Fiecare commit respectă secțiunea 12.
```

---

## 1. De unde pornim

Mai jos este baza tehnică a insulei. Arena F9, editorul F8 și studiul F7 sunt documentate în [progresul proiectului](docs/PROGRES.md). Aspectul lor actual rămâne disponibil pentru comparație.

Există deja, pe branch-ul local, rulând nativ pe un Mac cu Apple M4:

- motor: CLove cu randare 3D OpenGL, import GLB, skybox, Box3D folosit direct (C17, fără adaptor C++), logică în FH
- **insula**: țărm, apă turcoaz, iarbă și nisip, stânci ocru, planeta roz dungată pe cer
- **Stația 07**: clădire alb-gri cu dungi portocalii, terasă, turn și **interior** accesibil
- **roverul** portocaliu cu șase roți, cameră din spate, viteză pe ecran, coborâre cu E
- **roboți** bipezi verde închis, cu vizor cyan, animați
- **scannerul** portocaliu ținut în mână, cu patru celule cyan; click sau F scanează balizele
- **trei balize** portocalii, contor `BEACONS 0/3`
- HUD în engleză, radar rotund dreapta sus, energie stânga jos, sunete
- cameră FPS, mers, sprint, săritură

Ce lipsește ca demonstratorul să devină joc:

| Lipsă | De ce contează |
|---|---|
| Luptă cu feedback | Este activitatea repetată la fiecare 30 de secunde |
| Inamici care iau decizii vizibile | Animația fără intenție pare decor |
| Motiv pentru balize | Acum sunt o listă de bifat; trebuie să schimbe lumea |
| Ritm | Tensiune, liniște, surpriză |
| Început, eșec, reluare, final | Meniu, moarte, checkpoint, ecran de final |

---

## 2. Viziunea

> Din capsulă vezi luminile stației prin ceață. Pe plajă, o turmă își croiește drum prin vânt. Înăuntru, cineva tocmai a făcut cafea pentru nouă oameni. De unsprezece zile, nimeni nu răspunde.

### Pilonii (orice idee care nu servește unul dintre ei se taie)

1. **Pare în regulă, până nu mai e.** Indiciile sunt la vedere din primul minut. La a doua jucare, începutul trebuie să sperie.
2. **Lupta se citește dintr-o privire.** Știi cine te atacă, ce urmează să facă și de ce ai murit.
3. **Roboții văd, fungusul aude.** Două feluri de inamici, două feluri de a juca.
4. **Tu ai făcut-o.** Dezastrul pornește din mâna jucătorului, făcând exact ce i s-a cerut.
5. **Controlul nu se ia niciodată.** Povestea se întâmplă în jurul tău, nu în filmulețe.
6. **În cască sunteți doi.** Îi răspunzi Ilincăi prin ceea ce privești și faci. Când ea tace, îți dai seama cât de mult te bazai pe prezența ei.

### Repere de atmosferă și de joc

| Joc | Principiul | Cum îl folosim |
|---|---|---|
| **Half-Life 1** | începe ca o zi obișnuită de muncă | coborâre calmă, sarcini banale, 4 minute fără luptă |
| | un experiment de rutină declanșează dezastrul | aprinderea ultimei balize |
| | scene văzute din ochii tăi, cu controlul la tine | toate momentele de poveste |
| **Half-Life 2** | întâi înveți în siguranță, apoi sub presiune, apoi combinat | fiecare inamic și mecanică nouă |
| | mediul povestește ce s-a întâmplat | cele nouă căni, baricada întoarsă invers |
| | fizica rezolvă probleme | pompele, lăzile, obiectele aruncate ca momeală |
| **Halo 1** | spațiu deschis, vehicul, lupte mici combinate liber | Releul și Pompele |
| | scară monumentală și o inteligență apropiată în cască | gigantul gazos, coasta văzută din coborâre, relația dintre Ilinca și Sava |
| | la mijloc, jocul se schimbă sub tine | apare o a treia tabără, iar foștii inamici nu mai sunt inamici |
| **Thief 1 și 2** | penumbră, ecou și tăcere care schimbă felul în care mergi | trecerea de pe nisip pe grătare metalice, pasul care se aude prea departe, pauza dinaintea deschiderii unei uși |
| **Dishonored** | arhitectură expresivă, patină, culori reținute și melancolie | macarale și pasarele care descriu munca oamenilor, camere îngrijite de roboți după dispariția echipajului |

**Curba nivelului.** De sus, lumea pare aspră și liniștită. La sol, rutina e credibilă. Curiozitatea devine neliniște, apoi vin lupta, izolarea, groaza, haosul și fuga. Cauza dezastrului se dezvăluie treptat.

**Interzis:** nume, siluete, armuri, sunete, muzică, HUD sau texte din Halo, Half-Life ori alte jocuri. Fără lume-inel, fără supersoldat în armură verde, fără paraziți care sar pe cap, fără rangă, fără costum portocaliu de protecție, fără armă gravitațională, fără bărbat misterios în costum. Fără asset-uri extrase din alte jocuri.

### Direcția artistică

**O lume străină, locuită până de curând.** Renunțăm la FEZ ca reper vizual. Păstrăm geometria low-poly și lizibilitatea la distanță. Urmărim proporții credibile, utilaje care par grele și lumină dramatică. Frumusețea vine din scară, vreme și contrastul dintre peisajul rece și puținele locuri unde oamenii și-au făcut un cămin.

- **De pe orbită.** Gigantul gazos roz se pierde parțial în nori. Prin geamul zgâriat al capsulei apar fâșii de ocean rece, cu reflexe metalice. Iluminatul cald al instrumentelor se reflectă discret în geam. Titlurile lasă orizontul liber.
- **Sub plafonul de nori.** Stâncile masive ies pe rând din ceață. Vegetația stranie se apleacă în vânt. O turmă uriașă înaintează lent, iar la capătul plajei se vede turnul stației. Citim scara după distanța dintre turmă, rover și instalații. Din aer nu se vede ce a pățit echipajul.
- **Pe platformă.** Stâlpii susțin pasarelele, conductele duc spre pompe, macaralele deservesc Depozitul. Pe balustrade, trepte și mânere vopseaua s-a tocit prin folosire. Sarea a lăsat urme sub îmbinări. Marcajele de siguranță indică margini, tensiune și sarcini. Fiecare urmă are o cauză.
- **La scară umană.** O lampă de lucru rămasă aprinsă, o haină la uscat, un caiet și aburul cafelei sugerează o tură obișnuită. Discrepanța dintre grija roboților și absența oamenilor apare înaintea oricărei explicații. Evităm ruinele ostentative, sângele, alarmele generale și indiciile care dezvăluie carantina la aterizare.
- **În mișcare.** Hamalii sunt utilaje de marfă. Se văd prinderile, pistoanele, cadrul de transport și articulațiile care preiau sarcina. Talpa se așază înainte ca greutatea să treacă pe picior. Roverul, armele și ușile au aceeași logică mecanică. Evităm volumele de jucărie, culorile de plastic și decorul presărat uniform.
- **Lumină și culoare.** Domină oțelul albastru-gri, piatra umedă, verdele stins și lumina rece filtrată de nori. Lămpile calde desenează trasee prin penumbră. Rozul discret leagă florile de gigantul gazos. Portocaliul, cyanul, galbenul și roșul rămân accente funcționale. Din umbră trebuie să poți citi un vizor, un adăpost și o ieșire.

| Culoare | Cod orientativ | Semnificație |
|---|---|---|
| Portocaliu de stație | `#F07A1E` | al tău: rover, unelte, balize, obiective |
| Cyan | `#6FE3EA` | energie, scut, robot calm |
| Galben | `#FFC83D` | robot bănuitor |
| Roșu | `#E5412D` | robot ostil, pericol |
| **Roz-lila** | `#E79AC4` | **fungusul**; la început pare doar floră, aceeași nuanță cu planeta |
| Alb-gri | `#E6E4DC` | stație, text |
| Bleumarin | `#141C28` | panouri HUD, umbre |

Tabelul păstrează semnificațiile și reperele cromatice ale demonstratorului. Nuanțele materialelor din joc se găsesc în `data/palette.json`. Verificăm lizibilitatea în toate cele patru lumini.

**Florile roz** sunt plasate din primul minut: pe stânci, pe pervaz, pe spatele animalelor. Reguli fixe, pe care jucătorul le poate descoperi:

- se întorc încet spre orice zgomot, inclusiv spre jucător
- sunt mai dese lângă balize și lângă apă
- roboții le tund în fiecare zi, iar a doua zi sunt la loc
- nu cresc niciodată pe metal curat

**Vizorul robotului îi arată starea.** Cyan când muncește, galben când bănuiește, roșu când atacă. Pâlpâie când e confuz și se stinge când a renunțat. Se citește de departe și după schimbarea siluetei.

**Lumina urmează povestea.** Azi e zi de eclipsă. Ilinca o spune din primul minut, ca pe o curiozitate. Cerul avansează odată cu balizele:

| Balize aprinse | Cerul |
|---|---|
| 0 | dimineață rece, plafon jos de nori, o dungă palidă de lumină pe ocean |
| 1 | soare jos printre nori, reflexe de chihlimbar pe metal, umbre lungi |
| 2 | marginea planetei atinge soarele, coasta se răcește, se disting luminile de lucru |
| 3 | **eclipsă**: lumină violet, stele, balizele sunt cele mai puternice lumini |

Tehnic: patru seturi de parametri pentru cer, soare, ceață și apă, interpolate în 20-30 s.

#### Amurgul de pe Aurelia

**Direcția cerută de Vlad.** O nostalgie neliniștitoare. Sava intră într-un loc în care ultima tură pare să fi rămas neterminată. Un terminal stins, hârtii lipite de podeaua udă, stuf uscat care intră printr-o fereastră ruptă. Peste golful pustiu încă se plimbă un stivuitor cu aceeași ladă prinsă în chingi. Tensiunea vine din această rutină. Evităm sperieturile gratuite și gore-ul.

Ținem culorile vii. Arămiul de pe apă și rugina rămân lângă umbre petrol, nori vineții și câteva ferestre aprinse. Iluminatul de urgență capătă o tentă bolnăvicioasă în spațiile umede. O granulație foarte fină, stabilă, se vede în semitonuri. Textul și radarul rămân curate. Din spațiile de serviciu din *Left 4 Dead* și campania umană din *Aliens versus Predator* reținem izolarea, scara utilajelor, ecoul și vulnerabilitatea unui om. Toate locurile, mașinile, armele și semnele se proiectează pentru Aurelia.

**Poveste.** Gigantul gazos roz taie lumina directă peste o parte a lunii. În regiunea Stației 07, ziua seamănă cu un apus prelungit, chiar de la sosire. Din orbită, Sava vede o parte a lumii în penumbră. La sol linia umbrei se apropie. Păstrăm ca posibilitate o regiune permanent întunecată. Ilinca poate semnala cât de lent se mișcă hotarul luminii, de pildă “That shadow was here on the last survey.” Cele 11 zile măsoară tăcerea stației. Coroziunea, reparațiile și neglijența începuseră cu mult înainte.

**Utilaje.** Transportor industrial 6×6, cabină protejată, troliu, scară, roată de rezervă și benă pentru echipament. Stivuitorul poartă pe furci un palet asigurat. Hamalul lucrează pe șenile, cu un clește de prindere și nituitor. Sculele explică atacul. Starea optică se poate citi chiar și pe o carcasă uzată. Silueta, centrul de greutate, punctele de sprijin și locul sarcinii trebuie să arate cum muncește fiecare utilaj. Evităm cutiile pe picioare și proporțiile de jucărie.

#### Modelare curentă

Creăm și modificăm toate modelele în [Sculta](art/sculta/README.md). Păstrăm sursa, exportul GLB și imaginile PNG și SVG, apoi verificăm piesa în CLove cu paleta comună. Scenele și sursele realizate anterior rămân disponibile.

#### Prima comparație după confirmarea instalării Blender

**17 decembrie 2026.** Vlad a confirmat instalarea Blender. Am refăcut [flancul dinspre plajă](docs/coast/README.md) în Blender 5.3.1 și am capturat ambele variante în CLove la 1920 × 1080. Poziția camerei, unghiurile, câmpul vizual, reculul și momentul loviturii sunt aceleași.

În [comparația interactivă](docs/coast/index.html) urmărim greutatea mecanică a Hamalului, lizibilitatea armei și a vizorului, scara instalațiilor, materialele și atmosfera coastei. Prima probă rămâne în arhivă pentru comparație. Păstrăm referințele F7 și F9 și facem capturi reale în CLove la fiecare pas 3D important.

#### Furtuna de pe chei

Vlad a apreciat primul studiu și a cerut o atmosferă mai sumbră înainte de extindere. În [a doua comparație](docs/storm/index.html) păstrăm pasul 227, unghiul de pe plajă, pozițiile Hamalilor și reculul Nituitorului. Lumina rămasă pe mare scoate în evidență cablurile instalației. Pe chei, metalul ud și lămpile de lucru ghidează privirea spre amenințări. Ploaia și reflexiile sunt pregătite pentru această vedere fixă.

Vlad a aprobat extinderea pe 17 decembrie. [Jocul actual](docs/expedition/README.md) folosește un cer complet, ploaie animată, reflexii statice pe metal și vizorul comun pe jos, în rover și în luptă. Tab în F7 readuce studiul V0-07 pentru comparație. Radarul comun insulei și arenei este deja în joc. Nordul se mișcă pe margine, iar contactele apropiate ocupă mai mult loc. Distanțele de detecție și regulile scanării se păstrează.

#### Continuitate tehnică și referințe istorice

V0-07 a rezolvat în cadrul de studiu nepotrivirea dintre stația cubică și zgomotul fotografic de pe stânci și iarbă. [Cele patru comparații](docs/terrace/README.md) și [arena Valului 1](docs/duel/README.md) sunt martori ai etapelor trecute. Tehnic, păstrăm următoarele reguli până la o decizie explicită de schimbare.

- Densitate unică de 16 texeli/metru pe stânci, iarbă, stație, rover, animale și armă.
- Fiecare material folosește 4–6 tonuri din paleta comună `data/palette.json`. Un script din `tools/` semnalează densitățile greșite și texturile cu prea multe culori.
- Păstrăm grila de construcție de 0,5 m și iarba care atârnă 2–3 texeli peste muchie. Terasele și blocurile de piatră formează siluete geologice credibile. Coliziunea rămâne netedă dedesubt.
- Iarba are pete late de culoare și smocuri rare. Se elimină zgomotul uniform.
- Umbre colorate, niciodată negre. Ocluzie ambientală discretă coaptă în vârfuri. Ceața preia culoarea orizontului.
- Texeli clari, mipmap-uri și MSAA pentru stabilitate în depărtare. Totul trebuie să ruleze pe OpenGL 4.1 pe macOS.
- Fără lens flare, bloom puternic sau aberație cromatică. La cererea ulterioară a lui Vlad, profilul de amurg folosește o granulație fină, statică, numai în lumină.

**Referință V0-07.** Aceste valori se păstrează în `data/terrace_sky.json`. Jocul folosește `data/sky.json`, cu treceri de 24 s și nori de furtună.

| Balize | Cer sus | Orizont | Lumină | Umbră |
|---|---|---|---|---|
| 0 | `#4C8DD6` | `#BFE6EC` | `#FFF3D6` | `#4A6FA5` |
| 1 | `#6C7FC4` | `#FFD09A` | `#FFC078` | `#6B5B95` |
| 2 | `#5A4E8C` | `#F29A8E` | `#F0A08A` | `#4B3F72` |
| 3, eclipsă | `#17153A` | `#8E5BA6` | `#A58BD6` | `#1F4A5C` |

**Viață măruntă.** Fluturi, pescăruși, crabi, peștișori, iarbă culcată de vânt, rufe pe terasă, abur din căni și urme în nisip. Animații de 4–6 cadre la 8 cadre/s. Detaliile se împuținează după fiecare baliză, fără anunț. La eclipsă dispar cu totul.

**Locuri de privit.** Hubloul capsulei, terasa stației și creasta Releului rămân fără inamici sau obiective. Muzica se rărește și HUD-ul dispare după 3 s.

**Secrete (P1).** Uneori florile roz formează un desen repetat care conduce la o înregistrare ascunsă. Jocul nu îi anunță existența.

Muzica pornește cu câteva note calde de sintetizator în interiorul capsulei. Pe măsură ce se răcește, lasă tot mai mult loc vântului, utilajelor și pașilor. Percuția intră doar în luptă.

---

## 3. Povestea

### Pe scurt

Cobori cu o capsulă de pe *Prag* ca să repari trei balize pe o insulă izolată. Ilinca îți ține companie în cască. Echipajul stației lipsește, iar roboții încearcă să te oprească. Abia când aprinzi balizele înțelegi că roboții țineau insula în carantină. Un fungus a pus stăpânire pe animale, iar semnalul pe care tocmai l-ai pornit îl trezește.

### Lumea

**Aurelia** este o lună cu ocean, pe orbita unei gigante gazoase roz. **Stația 07** are trei balize, care ghidează navele la aterizare, și un echipaj de nouă oameni. Nu mai răspunde de **11 zile**. Pare o simplă defecțiune.

### Personaje

- **Sava Corvin** este balizor, un tehnician trimis la o intervenție. Pe tot parcursul jocului, inclusiv în introducere, la avarie, la moarte și în final, Sava nu are voce, replici scrise, monolog interior sau opțiuni de dialog. Se pot auzi respirația în mască și mișcările costumului. Privirea, ezitarea și acțiunile sunt răspunsurile lui.
- **Ilinca Dragoș** este inteligența artificială integrată în casca lui Sava și singura lui interlocutoare în timp real. Are acces la imaginea din vizor, microfoane, senzori și funcțiile vitale. Prin radio ține legătura cu sistemele navei *Prag*, unde dorm 312 oameni și mai sunt rezerve pentru câteva ore. Locul vocii ei este în cască. O întrerupere a legăturii cu orbita o lasă fără date noi de pe navă.
- **Dr. Anca Vlaicu**, biologul stației, apare în înregistrări și în documente. La început e fascinată. În ultimele înregistrări abia îndrăznește să șoptească.
- **Nea Tudose**, cel mai vechi robot al stației, nu luptă. Îl recunoști după felul atent în care așază un obiect fără să-l lase să cadă. Te avertizează și te ajută prin gesturi. La final înțelegi de ce se mișca atât de încet.

### Ilinca în cască

**Relația este miza.** La început ai încredere în priceperea ei. Pe plajă descoperi că poate fi la fel de curioasă ca tine. Pe drum te tachinează. În stație începe să se îndoiască de explicația ei. Când se teme pentru tine, își pierde pentru o clipă siguranța și îți spune pe nume. Abia când rămâi singur îți dai seama cât te liniștea vocea ei.

Ilinca e inteligentă, calmă și atentă, cu un umor sec, uneori sarcastic. Are propriile temeri, mai ales pentru Sava și oamenii de pe *Prag*. Poate greși sincer. Trage concluzii din ce a văzut, auzit sau primit prin telemetrie. Nu știe ce este dincolo de ușă, ce intenții au roboții ori ce va declanșa semnalul. Când nu înțelege ceva, poate să lase întrebarea deschisă.

**Cum se poartă conversația**

- Ilinca observă, întreabă sau sugerează. Jucătorul poate privi într-o direcție, se poate apropia, scana, opri roverul sau continua drumul. Reacția ei depinde de gestul real. Dacă jucătorul ignoră o invitație, își păstrează controlul, iar scena continuă fără reproșuri sau reluări în buclă.
- În luptă intervine scurt, când vede un pericol sau o oportunitate pe care jucătorul o poate rata. Lasă HUD-ul să comunice valorile obișnuite. Păstrează tăcerea când jucătorul descoperă singur o legătură.
- Fiecare observație are un context. O glumă despre condus expiră dacă începe o luptă. Replicile personale nu se repetă la fiecare incident sau după fiecare moarte. Ordinea Releu–Pompe ori Pompe–Releu nu schimbă ce putea afla deja.
- Alte destine ajung la jucător prin înregistrări, documente, obiecte, gesturi și urme în lume. Nicio altă voce nu îl ia pe Sava în conversație. Toate replicile, înregistrările, subtitrările și textele afișate sunt în engleză.

**Repere de scriitură și interpretare.** Aceste exemple păstrează tonul convenit. Pauzele sunt la fel de importante ca textul.

| Moment și condiție | Replica Ilincăi în engleză | Ce rămâne în mâna jucătorului |
|---|---|---|
| Capsula tocmai s-a așezat pe nisip | “Good morning, Sava. Let's see if everything survived the descent.” Apoi “Look at the blue light above the hatch.” | Îți miști liber privirea. Lumina albastră e parte din capsulă. |
| Sava privește lumina | “There you are.” | Confirmarea vine numai după gest. Trapa poate fi folosită și dacă nu te uiți. |
| Primul molcom se apropie | “Oh…” O pauză. “Hold on. I want to get a better look at this.” Dacă rămâi lângă el, “Beautiful, isn't it?” | Poți lăsa animalul să te miroasă sau poți merge mai departe. |
| O manevră riscantă cu roverul, în afara luptei | “You do remember I'm in here with you, right?” | Moment scurt de complicitate, o singură dată. |
| Sava observă masa pregătită și cafeaua | “Nine crew members. Eleven days without contact.” Pauză. “And somebody made coffee this morning.” | Rămâne timp să vezi cine schimbă cana. |
| Păsările au amuțit după a doua baliză | “Sava…” Pauză. “I've been comparing the ambient recordings since we landed.” Pauză. “When was the last time you heard a bird?” | Ascultă. Ilinca nu explică motivul. Replica apare doar dacă pe plajă s-au auzit păsări și acum lipsesc. |
| Revenirea după izolarea din Depozit | “Sava?” Pauză. “I'm here.” | Poți să te oprești sau să continui. Nicio explicație tehnică peste acest moment. |

### Când dispare vocea

La intrarea în Depozit se întrerupe treptat conexiunea locală a Ilincăi cu senzorii și canalul audio al căștii. Semnalul de la navă și legătura internă a costumului sunt distincte. Un sunet scurt se pierde, apoi urmează câteva minute fără ea. Cât timp legătura este căzută, Ilinca nu observă acțiuni și nu trimite replici, subtitrări, alerte vocale ori mesaje de consolare după moarte.

Pașii, respirația, servomotoarele costumului, un obiect care cade după un geam și fâșâitul dintr-o hală întunecată țin locul muzicii. Sava trebuie să învețe singur cum aude creatura. La restabilirea legăturii, primele cuvinte sunt cele din tabel. Jocul îi lasă câteva clipe înainte să reia misiunea. Această absență pregătește alegerea de mai târziu din „Țineți liniștea”.

### Fungusul

Echipajul i-a spus **Surdina**, pentru că în jurul lui toți au învățat să tacă.

- Trăiește ca o pânză pe fundul oceanului. La suprafață face flori roz.
- Crește în animale. La început par sănătoase și blânde. Apoi se opresc din mâncat. Apoi stau.
- **Nu vede. Aude.** Sunetul îi spune unde să crească, iar balizele sunt cel mai puternic sunet de pe lună.
- Pânza gândește ca un întreg: ce aude un animal, află turma.
- Pe metal nu prinde. De aceea roboții sunt singurii care pot face ce fac.

### Adevărul

Când au înțeles, cei nouă au oprit balizele și le-au dat roboților ultimul ordin: **„Țineți liniștea.”** Roboții nu sunt defecți. Tund florile, închid animalele, opresc orice zgomot și pe oricine vrea să pornească o baliză.

### Ce află jucătorul și când

| Moment | Ce crede | Ce vede, de fapt |
|---|---|---|
| Plaja | locul e aspru, dar turma e liniștită | florile se întorc după pașii lui |
| Stația | echipajul e plecat la lucru | roboții pun masa pentru nouă și cafeaua e caldă |
| Releul | roboții sunt defecți | trag mai ales în baliză, nu în el |
| Pompele | animalele dorm în picioare | toată turma stă cu fața spre baliză |
| Depozitul | roboții apără intrarea | baricada e întoarsă **spre interior** |
| Baliza 3 | gata, treaba e făcută | tocmai le-a spus tuturor unde este |

Fiecare rând trebuie să fie vizibil în joc, dar niciodată explicat de vreun personaj înainte de Depozit.

### Arcul complet (context; se construiește **doar Nivelul 1**)

1. **O zi frumoasă** (*A Beautiful Day*). Titlul capătă un sens ironic. Aprinzi balizele. Insula se trezește.
2. **Reflux.** Pe fundul mării, prin pânză, spre far. Roboții sunt acum aliații tăi.
3. **Nouă căni.** Laboratorul doctoriței Vlaicu și ce s-a întâmplat cu echipajul.
4. **Coborârea.** *Prag* aterizează ghidat de balizele tale, cu 312 oameni și motoare care se aud pe toată luna.
5. **Țineți liniștea.** Ca să-i salvezi, trebuie să stingi tot, inclusiv vocea Ilincăi.

Tema: ai îndeplinit ordinul corect, pe informația greșită. Ce faci după?

---

## 4. Bucla de joc

- **30 de secunde:** observi, alegi ținta, spargi scutul sau flanchezi, te acoperi, recuperezi.
- **5 minute:** vezi baliza, te apropii, cucerești zona, o scanezi și o repornești, se schimbă lumina.
- **18 minute:** coborâre, stație, rover, două balize în ordine liberă, depozitul, eclipsa, fuga pe fundul mării.

### Comenzi implicite (toate remapabile)

| Acțiune | Tastă | Acțiune | Tastă |
|---|---|---|---|
| Mișcare | WASD | Foc | Click stânga |
| Sprint | Shift | Ochire | Click dreapta |
| Săritură | Space | Reîncărcare | R |
| Ghemuit | Ctrl | Schimbă arma | Q / rotiță |
| Interacțiune / rover | E | Grenadă | G |
| Scanare | F | Melee | V |
| Lanternă / far | L | Claxon (în rover) | H |
| Pauză | Esc | Obiective | Tab |

Suportul de gamepad este P1 (secțiunea 16).

---

## 5. Jucătorul și armele

Toate valorile sunt **puncte de pornire** și stau în fișiere de date, niciodată în cod.

### Jucătorul

| Parametru | Valoare |
|---|---|
| Viață | 100, nu se reface singură |
| Scut | 100, începe refacerea la 4,5 s după ultima lovitură, plin în 2,5 s |
| Mers / sprint / ghemuit | 5,0 / 7,5 / 2,5 m/s |
| Săritură | 1,2 m înălțime |
| Toleranță la marginea platformei (coyote time) | 0,10 s |
| Memorarea tastei de săritură | 0,12 s |
| Arme purtate | 2, plus scannerul (Arc) |
| Grenade | maximum 4 |
| Trusă | +50 viață |

Sprintul blochează focul; trecerea din sprint în tras durează 0,2 s.

### Regula de avarie

1. Avaria se înmulțește cu factorul armei față de scut sau carcasă.
2. Surplusul de la spargerea scutului **nu** trece în carcasă. Spargerea este un moment distinct, cu sunet și flash proprii.
3. Există o singură funcție de avarie, pentru jucător, inamici și obiecte.

### Armele

**Scannerul din mână devine arma Arc.** Este aceeași unealtă și același model: F scanează, click trage o descărcare. Cele patru celule cyan de pe el arată căldura, deci muniția se vede pe armă. Este mereu la tine și nu ocupă niciunul dintre cele două locuri de armă. Astăzi click scanează; de acum scanarea rămâne doar pe F.

| | **Nituitor** | **Arc** | **Abataj** |
|---|---|---|---|
| Rol | automat universal | sparge scuturi | aproape, decisiv |
| Avarie | 9 | 14; încărcat 55 | 10 alice x 12 |
| Cadență | 10/s | 5/s; încărcare 0,9 s | 1,1/s |
| Factor scut | x0,6 | x2,0 | x0,8 |
| Factor carcasă | x1,0 | x0,5 | x1,0 |
| Factor fungus | x0,6 | x1,5 | x1,0 |
| Muniție | 36 + 180 | căldură 0-100 | 6 + 24 |
| Reîncărcare | 2,0 s | răcire 35/s după 0,4 s | câte un cartuș, 0,5 s |
| Tip | proiectil 120 m/s | proiectil 70 m/s | hitscan, slăbește după 12 m |

- **Arc:** +9 căldură pe foc, +70 la foc încărcat. La 100 se blochează 1,8 s.
- **Grenada de mină:** fitil 2,0 s, 120 avarie în centru, scade liniar la 0 la 6 m, împinge corpurile dinamice.
- **Melee (cheia de balizor):** 50 avarie, rază 2,0 m, pauză 0,8 s. Din spate, pe un inamic nealertat: x3.

### Verificare de echilibru (devine test automat)

Timp de la primul foc la doborâre, toate lovituri reușite, fără reîncărcare, dacă nu scrie altfel:

| Țintă | Nituitor | Arc, foc simplu | Abataj, toate alicele |
|---|---|---|---|
| Hamal (45 carcasă) | 5 focuri, 0,4 s | 7 focuri, 1,2 s | 1 foc |
| Înflorit (70 fungus) | 13 focuri, 1,2 s | 4 focuri, 0,6 s | 1 foc |
| Înflorit mare (240 fungus) | 45 focuri, 6,4 s cu o reîncărcare | 12 focuri, 2,2 s | 2 focuri, 0,9 s |
| Maistru (100 scut + 90 carcasă) | 29 focuri, 2,8 s | 17 focuri, se supraîncălzește înainte | 3 focuri, 1,8 s |

Combinația dorită contra Maistrului: Arc încărcat (110 pe scut, îl sparge), apoi 10 focuri de Nituitor. Trebuie să fie mai rapidă decât Nituitorul singur.

### Senzația de tragere (obligatorie, nu „polish”)

- recul vizual pe armă, separat de reculul real al țintei
- flash la gura țevii, trasor, scântei în funcție de material, urmă de impact
- marcaj de lovitură: cyan pe scut, alb pe carcasă, roșu la doborâre
- sunet diferit pentru scut, carcasă și spargerea scutului
- inamicul reacționează la lovitură în maximum 100 ms
- oprire foarte scurtă a imaginii (40 ms) doar la melee și explozii, cu opțiune de dezactivare

---

## 6. Inamicii

Două tabere, cu reguli opuse:

| | **Roboții** | **Fungusul** |
|---|---|---|
| Simt | văd | aud |
| Îi păcălești | ieșind din vedere | tăcând sau făcând zgomot în altă parte |
| Luptă | de la distanță, în echipă | de aproape, în val |
| Arma bună | Nituitor, Arc pe scut | Arc, Abataj |
| Când cad | rămân jos | se pot ridica o dată |

Cele două tabere se atacă între ele. După a treia baliză, roboții nu mai trag în jucător.

### A. Roboții

Toți sunt utilaje ale aceleiași stații. Construcția lor arată ce muncă făceau. Silueta spune rolul, vizorul spune starea, ambele de la 40 m.

### Hamalul (comun)

- **Aspect.** Hamal verde industrial, cu cadru de cărat pe spate, ancoraje, articulații portante și număr de inventar vopsit pe lateral. Păstrăm semnele de recunoaștere ale robotului existent.
- **Valori:** 45 carcasă, 4,2 m/s, rafală de 3 x 8 avarie la 45 m/s, pauză 1,6 s.
- **Caracter:** curajos în grup, pierdut singur.
- **Semnătura:** când moare Maistrul din echipa lui, **își pierde ordinul** 4-6 s: vizorul pâlpâie, arma coboară. Apoi o parte fug, o parte reiau lupta, iar câte unul ridică o ladă și se întoarce la muncă. Cel care muncește nu mai atacă decât dacă este lovit.

### Scutierul (problemă de poziționare)

- **Aspect:** 1,9 m, poartă ca scut o ușă albă de stație, cu dungă portocalie. Se văd picioarele și vizorul printr-o fantă.
- **Valori:** 60 carcasă, 2,8 m/s. Ușa oprește gloanțele din față și cade la 150 avarie. Lovitură de ușă: 25.
- **Semnătura:** se întoarce cu maximum 90°/s, deci poate fi ocolit. Grenada îi smulge ușa. Hamalii se adăpostesc în spatele lui.

### Iscoada (presiune de sus)

- **Aspect:** dronă de inspecție de 0,6 m, două elice, un ochi.
- **Valori:** 25 carcasă, 8 m/s, laser 4 avarie pe impuls.
- **Semnătura:** întâi **te luminează** 1,5 s. Dacă nu o dobori, toată echipa îți află poziția. Amenințarea este informația, nu avaria.

### Maistrul (liderul)

- **Aspect:** 2,3 m, zvelt, alb, cu umeri portocalii și antenă. O bandă cyan îi arată scutul.
- **Valori:** 100 scut + 90 carcasă, 5,5 m/s, rafală de 5 x 12 avarie, pauză 1,8 s. Scutul revine după 5 s fără lovituri.
- **Semnătura:** dă ordine vizibile. Ridică brațul, iar Hamalii se mișcă. Când îi cade scutul se retrage la acoperire; dacă îl urmărești imprudent, te lovește de aproape (45).

### B. Creaturile

Fauna sănătoasă inspiră curiozitate prin scara, greutatea și calmul mișcărilor. Păstrăm silueta și paleta când apare infectarea. Postura, florile și schimbarea mersului o fac înfricoșătoare.

**Molcomul (sănătos)**

- **Aspect.** Între zimbru și elefant, cu anatomie proprie, exprimată prin volume low-poly. Adultul are 3,2 m la greabăn și 4,5 m lungime, umeri masivi, cocoașă, blană brun-crem până la genunchi, frunte lată și trompă scurtă. Puiul are 1,5 m.
- **Mers:** 1,0 m/s, greu și lin. Pasul se simte în pământ și se aude jos, ca o tobă îndepărtată. Nimic brusc.
- **Turma:** 5 adulți și 2-3 pui. Adulții țin puii la mijloc. Când se opresc, se opresc toți.
- **Caracter:** cel mai liniștit lucru de pe insulă. Nu se teme de tine. Dacă stai în calea lui, se oprește, coboară capul până la ochii tăi, te miroase, apoi ocolește.
- **Împușcături:** turma se strânge în cerc în jurul puilor, apoi pleacă. Nu atacă niciodată.
- **Roboții nu trag dacă un molcom este pe traiectorie.** Jucătorul se poate adăposti lângă turmă. Este și un indiciu: îi îngrijesc.

Senzația urmărită: respect, nu drăgălășenie. Jucătorul trebuie să vrea să meargă puțin lângă ei. De asta depinde tot restul.

**Înfloritul (pui infectat, comun)**

- **Aspect:** puiul de molcom, nemișcat, cu flori roz pe spate și ochii închiși. Capul se înclină după sunet.
- **Valori:** 70 viață, 1,2 m/s în repaus, 7,0 m/s când atacă, izbitură 25.
- **Semnătura:** stă. Dacă aude, își deschide florile (0,6 s, cu un fâșâit), apoi aleargă drept spre **locul sunetului**. Te poți da la o parte.
- **Se ridică o dată:** doborât cu Nituitorul, se ridică după 8 s cu 35 viață. Doborât cu Arc, Abataj sau explozie, ori lovit cu melee când e jos, rămâne jos.

**Înfloritul mare (adult infectat, rar)**

- **Valori:** 240 viață, pornește greu (1,2 s), ajunge la 9,0 m/s, izbitură 45 și împinge tot ce e dinamic. Nu se poate întoarce în plină fugă: maximum 35°/s.
- **Semnătura:** este un berbec viu. Sparge lăzi, baricade, ușile marcate ca fragile. Îl poți **folosi**: un zgomot bine pus îl trimite prin obstacol sau printre roboți. Oprit de un zid, rămâne amețit 3 s.
- Maximum unul activ, doi în lupta din eclipsă.
- Ce era liniște devine amenințare: aceeași greutate, aceiași pași, dar acum spre tine.

**Săltărețul (mic, în grup; P1)**

- **Aspect:** cât o pisică, urechi mari. Sănătos: țopăie și fuge de tine.
- **Valori:** 10 viață, 9 m/s, fără avarie directă.
- **Semnătura:** infectat, se agață de tine și **țipă**, chemând Înfloriții. Îl dai jos cu melee. E o alarmă, nu o armă.

**Bătrâna turmei (moment scenariat, nu se poate ucide)**

- **Aspect:** un molcom uriaș, 9 m, acoperit de flori, cu pânza atârnând ca o trenă.
- Apare de departe la Pompe, nemișcată, ca o stâncă roz. În final se ridică.
- Nu are bară de viață. Se ocolește, se ademenește, se lasă în urmă.

**Spori**

- Nori roz la florile dese: 3 avarie/s direct în viață, ecran ușor lăptos, sunete mai apropiate. Arc îi arde pentru 10 s.
- Jucătorul nu se infectează în Nivelul 1.

### Comportamentul

Percepție și mișcare în cod nativ, decizie în FH.

```text
MUNCEȘTE/PATRULEAZĂ -> BĂNUIEȘTE -> INVESTIGHEAZĂ -> LUPTĂ -> CAUTĂ -> revine
                                                     |
                     LUPTĂ: trage / repoziționează / acoperă / flanchează /
                            evită grenada / melee / confuz / fuge
```

**Percepție**

- Vedere: con de 110°, 45 m; ghemuitul reduce distanța la 60%; în eclipsă scade la 70%, dar lanterna aprinsă o crește la 130%.
- Alertă 0-1: crește cu apropierea și vizibilitatea. La 0,4 investighează, la 1,0 luptă.
- Auz: ghemuit 1,5 m, mers 6 m, scanare 10 m, sprint 14 m, rover 50 m, foc 60 m, claxon 80 m, explozie 90 m.
- **Creaturile infectate folosesc doar auzul.** Pot trece la 2 m de un jucător nemișcat. Fiecare zgomot are poziție, rază și vechime; aleargă spre cel mai puternic zgomot recent.
- Momeli: obiect aruncat sau împins (15 m), grenadă, claxon, robotul care trage în altă parte.
- Inamicii cunosc doar **ultima poziție văzută**. Nu citesc niciodată poziția reală a jucătorului fără contact.

**Echipa**

- O echipă are 3-6 roboți și, opțional, un lider.
- **Jetoane de atac:** câți inamici pot trage simultan. Ucenic 1, Calfă 2, Meșter 3. Cei fără jeton semnalizează și se repoziționează.
- Maximum un robot flanchează. Maximum o grenadă în aer per echipă.
- Doi roboți nu rezervă același punct de acoperire.

**Corectitudine față de jucător**

- Prima rafală a unui inamic abia alertat ratează intenționat.
- Orice atac are semnal de minimum 0,35 s (lumină, gest sau sunet).
- Inamicii din afara ecranului trag cu precizie înjumătățită.
- Niciun inamic nu apare în câmpul vizual sau la mai puțin de 25 m.
- Precizie de bază: Hamal 50%, Maistru 55%, redusă când jucătorul se mișcă lateral.

**Semnale între roboți.** Poziția corpului, vizorul și semnalele mecanice scurte transmit intenția. Limităm semnalele ambientale la unul la 2,5 s pe echipă. Avertismentele de atac au prioritate.

- La bănuială, Hamalul întrerupe lucrul și orientează vizorul spre sursa zgomotului.
- În luptă, Maistrul indică baliza sau flancul cu brațul. Lansarea grenadei are un declic și un semnal luminos distinct.
- Când cade liderul, răspunsul la ordin întârzie, vizoarele pâlpâie. Un Hamal își reia traseul cu aceeași ladă numerotată.

Gesturile repetă ideea de *liniște* și *ordin*. Jucătorul le înțelege abia la final. Ilinca rămâne singura voce care i se adresează.

Fungusul nu vorbește. Are un singur sunet comun, un fâșâit care trece dintr-un animal în altul. La a treia baliză se aude pe toată insula deodată.

### Decizia Înfloritului

```text
ÎNCREMENIT -> (zgomot) -> ASCULTĂ -> DESCHIDE FLORILE -> FUGĂ SPRE SUNET
     ^                       |                               |
     +---- liniște 6 s ------+------ CAUTĂ 4 s <-------------+
DOBORÂT -> (8 s, doar dacă nu a fost ars sau zdrobit) -> SE RIDICĂ, o singură dată
```

### Exemplu de decizie în FH

Ilustrativ: arată împărțirea responsabilităților. Sintaxa și bindingurile se adaptează la versiunea FH de pe branch-ul local.

```text
fn hamal_decide(s) {
    if (s.grenade_near) { return "evita"; }
    if (s.leader_lost_t < s.confuz_dur) { return "confuz"; }
    if (s.alert < 0.4) { return "munceste"; }
    if (s.alert < 1.0) { return "investigheaza"; }
    if (s.hp < s.hp_max * 0.35 && s.allies < 2) { return "fuge"; }
    if (!s.sees_player) {
        if (s.lost_t > 6.0) { return "cauta"; }
        return "avanseaza";
    }
    if (s.has_token && s.dist < 22.0) { return "trage"; }
    return "repozitioneaza";
}
```

---

## 7. Nivelul 1 · A Beautiful Day

### Harta, insula existentă, extinsă la aproximativ 450 x 450 m

```text
              [A] RELEUL  (pe stânci, +45 m)
                   |  serpentină + potecă pe jos
                   |
 [C] DEPOZITUL ----+---- STAȚIA 07 ---- [B] POMPELE
 (tunel în stâncă, |   (existentă,       (pe țărm, utilaje
  ușă blocată)     |    punct central)    în mișcare)
                   |
                PLAJA (start) ~ ~ ~ ocean ~ ~ ~ FARUL (insulița din larg)
```

- A și B se fac **în orice ordine**. Ele dau curent ușii de la Depozit, deci C este mereu ultima. Așa avem și libertatea din Halo, și ritmul controlat din Half-Life.
- De pe terasa stației se văd balizele A și B, intrarea Depozitului și farul.
- Cu roverul, 20-35 s între zone. Distanțe de luptă: Releul 25-50 m, Pompele 10-30 m, Depozitul 2-12 m.
- Dacă balizele actuale sunt în alte poziții, se adaptează zonele la ele când se poate.

### 1. Coborârea (0:00–1:30) · calm sub un cer greu

Începi în capsulă, cu controlul privirii din prima clipă. Nava *Prag* rămâne pe orbită. Prin hubloul zgâriat vezi gigantul gazos și, prin rupturile din nori, oceanul metalic. Ilinca își face verificările. În primul minut strecoară o observație despre eclipsă și reflux. Pare o zi obișnuită de lucru.

Sub nori apar coasta, turnul și turma care trece pe plajă. Titlurile se reflectă pe geam. Capsula atinge nisipul. Motoarele se opresc unul câte unul. Pentru prima dată auzi vântul. Abia acum Ilinca îți cere să privești lumina albastră de deasupra trapei, conform secțiunii 3. La hublou nu apare niciun obiectiv.

### 2. O zi de lucru (1:30-5:00) · liniște și curiozitate

- Pe plajă se aud păsările peste vânt și valuri. Înveți mișcarea, săritura, ghemuitul și F, scanând capsula. Turma de molcomi trece pe lângă tine. Pământul vibrează. Unul coboară capul și te miroase. Ilinca se oprește din verificări ca să-l vadă și ea. Nu apare niciun obiectiv peste scenă. Subtitrările rămân disponibile.
- Roboții te văd și **își văd de treabă**. Unul tunde flori roz. Unul pune degetul la vizor.
- În demonstrator, două stivuitoare duc cartușe de alimentare pe paleți la peretele dinspre mare. Un mecanic își întrerupe rondul doar după ce șoferul automat a eliberat locul. Ridică piesa în clește, o montează și fixează contactele cu nituitorul. Alimentarea revine numai la panoul reparat. Pe urmă verifică iar ambele circuite. Paleții se întorc cu lăzile goale. Munca continuă fără ordin nou, deși nimeni nu mai vine la schimb. [Capturi din joc](docs/shift/README.md).
- În stație găsești nouă căni aburinde și nouă farfurii. Un robot înlocuiește cafeaua rece cu una caldă. Ilinca remarcă nepotrivirea după ce ai văzut masa.
- În prima înregistrare, doctorița Vlaicu e încântată de felul în care florile par să asculte muzică.
- Scanezi panoul principal, care scoate un țiuit. Toți roboții se opresc. Unul duce degetul la vizor și întrerupe alimentarea. Ilinca te roagă să repornești panoul.
- **Îl pornești tu.** Vizoarele devin roșii. Prima luptă, cu trei Hamali, cu Arcul din mână. Nituitorul e în dulapul din spate.

### 3. Releul și Pompele (5:00-11:30) · acțiune

Drumul se deschide între faleze. Roverul intră în bătaia vântului. O rază joasă de soare alunecă pe metalul umed al conductelor. Gluma Ilincăi despre condus poate apărea pe drumul liber.

| | **A. Releul** | **B. Pompele** |
|---|---|---|
| Luptă | urcare sub supraveghere, Iscoade, distanță | flancare printre utilaje, Scutier, Maistru |
| Problemă fizică | aliniezi antena împingând contragreutatea | eliberezi pompa blocată de lăzi și o folosești ca pod |
| Câștig | radarul vede patrulele | farul puternic al roverului |
| Indiciu | roboții apără baliza cu spatele la tine, trag în ea | turma stă nemișcată, cu fața spre baliză; printre ei, „stânca” roz |
| După aprindere | florile de pe creastă se deschid toate odată | turma întoarce capul, apoi revine |

Pornirea: cureți sau ocolești zona, rezolvi problema fizică, scanezi 4 s, reziști 45 s. A doua baliză aprinsă aduce cu o echipă mai mult, indiferent care e.

**Între ele, pe drum:** vezi de departe o echipă de roboți trăgând în ceva din spatele unei stânci. Când ajungi, nu mai e nimeni. Doar flori.

După a doua baliză, oricare ar fi ordinea, lasă mai întâi jucătorul să audă lipsa păsărilor. Întrebarea Ilincăi vine într-un moment de liniște, înainte de intrarea în Depozit. Dacă sunetele de luptă acoperă momentul, replica poate fi omisă.

### 4. Depozitul (11:30-15:00) · groază

Soarele e pe jumătate acoperit. Muzica dispare.

1. **Baricada.** Lăzile, tabla și robotul dezactivat sunt îndreptate spre ușă. Nea Tudose îți oferă **Abatajul**. Îi prinde cureaua înainte ca metalul să atingă podeaua. Își duce un deget la vizor și se dă la o parte. La trecerea pragului, Ilinca pierde legătura cu senzorii și vocea ei se stinge.
2. **Coridorul.** 60 s fără niciun inamic. Flori pe pereți. În liniștea căștii îți auzi respirația, pasul pe grătar și un zgomot greu de localizat. În a doua înregistrare, doctorița șoptește “It can't see us. Don't speak.” Alegi dacă o asculți acum sau mai târziu. Nimic nu pornește automat în locul Ilincăi.
3. **Geamul (înveți în siguranță).** Un Înflorit, într-o cameră închisă. Un recipient cade de pe raft și el se izbește exact acolo. Înțelegi singur: aude.
4. **Sala de sortare (sub presiune).** Hală înaltă de 8 m, cu patru Înfloriți și, la mijloc, un Înflorit mare, toți nemișcați. Ușa din capăt e blocată cu lăzi: dacă îl atragi, o sparge el. Poți trece ghemuit, poți arunca un obiect, poți trage și suporta urmarea. Există și un ocol pe schelă. Toate variantele funcționează.
5. **Camera balizei.** După sala de sortare revine legătura locală. Auzi “Sava?” și, după o pauză, “I'm here.” Nouă scaune în cerc, nouă haine împăturite, flori. A treia înregistrare se întrerupe la “If anyone else comes here, don't let them turn on…” Când privești consola, Ilinca spune “Last one, Sava. Let's bring them home.” Ea încă încearcă să salveze oamenii de pe *Prag*.
6. **O pornești.** Nu există altă cale, iar jucătorul trebuie să ezite.

### 5. Eclipsa (15:00-17:00) · haos

- Baliza urlă. Planeta acoperă soarele. Fâșâitul se aude peste tot.
- Ieși din tunel: insula e violet și **toate florile luminează**. Turma de la Pompe aleargă.
- Roboții luptă cu ei. Primul robot care te vede ridică arma, trage **pe lângă tine**, în Înfloritul din spate. Vizorul îi e cyan.
- Luptă în trei tabere până la rover, cu tot ce ai învățat. Balizele încă sună: îi atrag pe infectați, deci roverul e de partea mai sigură.
- Nea Tudose aprinde pe rând lămpile de ghidaj spre far. Ilinca vede direcția prin vizor și îți confirmă traseul. Lămpile trebuie să fie suficiente pentru orientare și fără voce.

### 6. Refluxul (17:00-18:30) · fugă

Planeta și soarele, aliniate, trag marea: un reflux uriaș, anunțat de Ilinca la început. Fundul gol arată un drum vechi spre far și **pânza roz** întinsă cât vezi cu ochii.

- 90 s cu roverul, printre epave. Claxonul îi adună pe infectați într-o parte.
- Bătrâna turmei se ridică în spate. Nu te ajunge dacă nu te oprești.
- Roboții stau pe margini cu luminile aprinse și îți arată drumul. Se sting pe rând.
- Avertisment la 90 s, eșec abia la 150 s, reluare de la începutul fugii.

Tehnic: planul de apă coboară lin; fundul mării este geometrie ascunsă până atunci, cu coliziuni active de la început.

### 7. Finalul (18:30-19:30)

Poarta farului. Nea Tudose rămâne afară și o ține închisă cu umărul. Liniște.

În cască, Ilinca primește confirmarea de la *Prag*. O auzi ușurată pentru prima dată după Depozit.

> **ILINCA** — “Sava, all three beacons are green. I've got a clean signal from Prag. **They've started their descent. One hour to touchdown.**”

Prin geam, pe cer, o luminiță se desprinde de pe orbită. Toate florile se întorc spre ea.

Negru. `AURELIA`. Statistici.

### Regula celor trei pași

Orice element nou se arată în siguranță, apoi sub presiune, apoi combinat. Se verifică la fiecare tichet:

| Element | Siguranță | Presiune | Combinat |
|---|---|---|---|
| Arc | scanarea capsulei | primii Hamali | Arc + Nituitor pe Maistru |
| Fizica | contragreutatea, fără inamici | podul, sub foc | momeli în sala de sortare |
| Zgomotul | florile se întorc spre tine | geamul, apoi sala | claxonul, în fugă |
| Infectații | turma liniștită de pe plajă | sala de sortare | lupta în trei tabere |

### Checkpointuri

După plajă, la ieșirea din stație, după fiecare baliză, la intrarea în Depozit, după geam, la ieșirea din tunel, la începutul fugii. Reluarea după moarte durează sub 3 s. Nu se salvează în timpul luptei sau al căderii. Checkpointul păstrează starea conexiunii Ilincăi și replicile deja consumate. La reluarea după geam, casca rămâne tăcută până la ieșirea din sala de sortare.

### Cazuri-limită de tratat

- Balizele A-B și B-A; C rămâne blocată până sunt ambele aprinse.
- Jucătorul ucide molcomi sănătoși: se poate, ceilalți fug, Ilinca reacționează o singură dată. Se notează în statistici.
- Jucătorul trece prin Depozit fără niciun foc sau trage tot timpul: ambele duc la final.
- Un Înflorit nu se poate ridica în interiorul unui obiect sau al jucătorului.
- Dacă roboții mor toți în eclipsă, drumul rămâne posibil.
- Roverul răsturnat (ține E 1 s și se îndreaptă), distrus sau pierdut (reapare la stație).
- Jucătorul pleacă în timpul contraatacului: inamicii îl urmăresc 80 m, apoi se întorc.
- Salvare cu o armă aruncată sau cu ambele arme goale: lângă fiecare baliză și înainte de sala de sortare există muniție de bază.
- Apa adâncă: după 3 s revii pe mal, fără avarie. Roverul se oprește în apă peste roți și poate fi recuperat la stație.
- Cădere în afara hărții: revenire la ultimul sol sigur, cu 25 avarie.

---

## 8. Roverul

Condusul, camera și afișarea vitezei există. Se adaugă doar ce lipsește de mai jos.

- Intrare/ieșire cu E, 0,6 s; ieșirea caută un loc liber și nu te scoate în perete.
- Cameră la persoana a treia, cu evitarea obstacolelor; persoana întâi opțional.
- 18 m/s pe teren bun, 10 m/s pe nisip. Tracțiune și suspensie reglabile din date.
- 300 integritate; scapă fum sub 35%. Explodează la 3 s după ce ajunge la 0.
- Far (L): util în eclipsă și în tunel, dar crește distanța de la care ești văzut.
- Acoperire reală: oprește proiectile când stai în spatele lui.
- Avarie la impact peste 6 m/s.
- Fără armă montată în Nivelul 1.

---

## 9. Meniul și interfața

### Meniul principal

Nu este o imagine, ci o **scenă 3D vie**: roverul parcat în fața Stației 07, valuri, planeta uriașă pe cer, un robot care mătură liniștit în fundal. Camera se mișcă foarte lent. Meniul e în stânga, în panouri bleumarin ca HUD-ul existent, cu o linie portocalie la selecție.

**Scena reflectă salvarea.** La 0 balize, în lumina rece a dimineții, robotul tunde florile și un molcom paște lângă rover, mai înalt decât el. La 2, animalul stă nemișcat, cu fața spre baliză. După final e eclipsă, florile luminează și se întorc după cursorul mouse-ului.

```text
AURELIA
STATION 07

CONTINUE          A Beautiful Day · 2/3 beacons · 08:41
NEW GAME
MISSIONS
OPTIONS
CREDITS
QUIT
```

- **Continue** apare doar dacă există o salvare validă și este selecția implicită.
- **New Game** deschide alegerea dificultății și cere confirmare dacă suprascrie.
- La selectarea jocului, camera se ridică spre planetă până umple ecranul: tranziția ascunde încărcarea.
- Complet navigabil din tastatură și mouse.

**Dificultăți:** *Ucenic* (povestea), *Calfă* (recomandat), *Meșter* (inamicii colaborează mai bine). Dificultatea schimbă jetoanele, precizia și timpii de reacție, **nu** viața inamicilor.

### Opțiuni

- **Imagine:** rezoluție, mod fereastră, VSync, câmp vizual 70-110, umbre, scară de randare, luminozitate.
- **Sunet.** Volum general, muzică, efecte, vocea din cască, radio și înregistrări.
- **Comenzi:** remapare, sensibilitate, inversare Y, ține apăsat sau comută pentru ochire, sprint, ghemuit.
- **Accesibilitate:** subtitrări cu vorbitor și mărime, culori alternative pentru scut/pericol, reducerea tremuratului și a flashurilor, țintă reglabilă, reducerea balansului camerei.

### HUD

Se păstrează stilul și așezarea existente:

- Stânga sus, panoul `AURELIA / STATION 07` cu `BEACONS 0/3`.
- Dreapta sus: radarul rotund, rază 40 m. Roboții apar în culoarea vizorului; inamicii doar dacă se mișcă sau trag.
- Stânga jos: segmentele de energie devin **scutul** (cyan); sub ele se adaugă viața (alb).
- Jos, panoul contextual (`F / Scan`, `E / Enter rover`, viteza roverului).
- Dreapta jos, nou: arma, muniția, grenadele. Căldura Arcului se vede pe celulele scannerului.
- Nou: țintă în centru, direcția avariei ca arc roșu, marcaj de lovitură.
- Scut spart: marginile ecranului se răcesc, sunetul se înfundă, pulsul se aude.
- Textele mici se măresc: în capturile actuale panoul de jos e greu de citit. Minimum 18 px la 1080p, reglabil.

**Limba jocului este engleza.** Meniurile, obiectivele, dialogul, înregistrările, subtitrările și semnalizarea din lume folosesc engleza. Numele proprii își păstrează diacriticele. Pentru campanie se prevede un singur catalog, `data/strings_en.json`. În documentație putem folosi denumirile românești.

**Pauză:** reia, ultimul checkpoint, opțiuni, meniu principal.
**După moarte, în campanie**, ecranul trece în portocaliu, apoi în negru. Ilinca poate avea o reacție scurtă dacă legătura funcționează. În secvența de izolare se păstrează tăcerea. Reluarea nu așteaptă o replică.
**Final:** timp, balize în ordinea aprinsă, precizie, roboți doborâți și **roboți cruțați** (afli abia atunci că se numărau).

---

## 10. Sunetul

**Temporar, la cererea lui Vlad, ieșirea audio a jocului rămâne la zero la fiecare pornire.** Păstrăm muzica, efectele și evenimentele de joc. Reactivăm redarea doar la cererea lui explicită.

- **Ilinca.** O voce caldă, umană, aproape de ureche, cu respirații, ezitări și pauze naturale. Se înțelege clar peste motor și ploaie. Poziția ei rămâne stabilă când întorci capul. Înregistrările și recepția de pe orbită au o textură distinctă. La vorbire, muzica și ambianța coboară discret. Avertismentele de atac rămân clare.
- **Ce aude lumea.** Vocea din cască, mesajele interne și respirația auzită în interiorul măștii sunt private. Nu generează evenimente `noise`. Pașii pe grătare, impacturile, scanarea și motoarele au surse fizice în lume. Indiciile sonore trebuie să funcționeze și cu muzica oprită.
- **Ce vede jucătorul.** Subtitrările în engleză identifică `ILINCA` și deosebesc înregistrările arhivate. Respectă pauza dintre “Sava?” și “I'm here.” A doua replică nu apare în avans. În perioada fără legătură se opresc inclusiv replicile rămase în coadă.
- Muzică pe straturi sincronizate: explorare, tensiune, luptă. Trecerea urmează starea echipelor inamice.
- Minimum 4 variante pentru foc și pași, cu mici variații de ton.
- **Sunetul este mecanică.** Pentru zgomotele din lume, percepția creaturilor și redarea audio folosesc același eveniment `noise`. Volumul ales de jucător în meniu nu schimbă ce detectează creaturile.
- HUD: când ești ghemuit în Depozit, un cerc fin în jurul țintei arată cât zgomot faci.
- Filtru de ocluzie când sunetul vine din spatele unui perete.
- Maximum 32 de voci simultane, cu priorități: avaria primită și semnalele de atac nu se pierd niciodată.
- Fiecare baliză aprinsă adaugă o notă. Trei note fac un acord care, la eclipsă, primește o a patra notă, de jos: fâșâitul.

---

## 11. Arhitectura

### Împărțirea cod nativ / FH

„Cod nativ” înseamnă C sau C++, după cum este fiecare fișier pe branch.

| Cod nativ (des, sensibil la performanță) | FH (rar, se schimbă mult) |
|---|---|
| randare, fizică, mișcare | fluxul misiunii |
| percepție, navigație, proiectile | decizii AI, la 10 Hz |
| animație, mixaj audio | compoziția întâlnirilor |
| desenarea HUD-ului, salvare pe disc | dialog, declanșatoare, efectele balizelor |

Regula: **FH decide ce se întâmplă, codul nativ decide cum.** FH nu rulează pentru fiecare proiectil, os sau triunghi.

### Reguli tehnice

1. **Pas fix** de 60 Hz pentru simulare, cu interpolare la randare. Dacă există deja un pas fix, se păstrează.
2. **Ordinea unui pas:** intrare, misiune/evenimente, percepție, decizii, mișcare, fizică, avarie, evenimente audio/vizuale.
3. **Referințe prin ID cu generație.** FH primește numere, niciodată pointeri.
4. **Evenimente** pentru legăturile între sisteme: `enemy_died`, `shield_broken`, `beacon_lit`, `noise`, `creature_bloomed`, `faction_changed`, `checkpoint`. Se procesează într-un punct fix al pasului.
5. **Decizii eșalonate:** inamicii nu decid toți în același cadru.
6. **O eroare de script nu închide jocul.** Se scrie în jurnal cu fișier și linie, inamicul trece pe comportamentul sigur „acoperă”, iar în build de dezvoltare apare pe ecran.
7. **Reîncărcarea scripturilor** cu F5 în dezvoltare: noul script se validează înainte; dacă pică, rămâne cel vechi. Starea misiunii se păstrează ca date.
8. **Box3D:** se confirmă pe versiunea folosită local. Documentația publică descrie mecanismul de mișcare a personajului ca experimental și separat de corpurile rigide, deci trebuie verificate explicit treptele, pantele, platformele mobile și împingerea obiectelor.
9. **Navigație:** mai întâi se folosește ce există. Dacă nu există nimic, Arhitectul alege între Recast/Detour și un graf de puncte și notează motivul. Sunt necesare două mărimi: raza de 0,5 m (roboți, pui) și de 1,6 m (molcomi adulți). Turma urmează un lider pe o cale desenată în editor, cu evitare locală.
10. **macOS:** OpenGL se oprește acolo la 4.1, deci fără compute shaders și fără funcții din 4.3+. Orice efect se testează pe Mac-ul cu M4.
11. **Biblioteca de tip Flixel** pentru FH, dacă este deja pe branch, se folosește și în joc; nu se scrie una paralelă.
12. **Fără rescrieri.** Niciun motor paralel, niciun ECS nou, nicio schimbare de bibliotecă fără aprobare.

### Contractul cod nativ / FH (nume orientative)

```text
Evenimente primite de FH
  on_event(nume, id_entitate, date)
  ai_decide(tip, instantaneu) -> intenție

Comenzi oferite lui FH
  spawn_squad(sablon, zona)      squad_set_order(squad, ordin)
  objective_set(cheie, n, total) radio_play(cheie)
  beacon_set(id, stare)          world_phase(nume)
  checkpoint(nume)               timer_start(nume, secunde)
  faction_set(a, b, relatie)     herd_set_state(turma, stare)
  sky_phase(nume, secunde)       flowers_react(poz, raza)
```

Instantaneul AI conține doar valori simple: viață, scut, distanță, `sees_player`, `lost_t`, `alert`, `has_token`, `allies`, `leader_lost_t`, `grenade_near`.

### Date

```text
data/weapons.json     data/enemies.json    data/difficulty.json
data/creatures.json   data/rover.json      data/strings_en.json
data/prefabs/*.json   data/scenes/nivel_01.json
scripts/ai/*.fh       scripts/missions/nivel_01.fh
```

Exemplu de inamic:

```json
{
  "id": "maistru",
  "hull": 90, "shield": 100, "shield_delay": 5.0,
  "speed": 5.5, "sight_m": 45, "fov_deg": 110,
  "attack": { "burst": 5, "damage": 12, "cooldown": 1.8, "telegraph": 0.35 },
  "brain": "maistru_decide", "model": "models/maistru.glb"
}
```

### Salvarea

JSON cu număr de versiune. Se păstrează misiunea, checkpointul, balizele și ordinea lor, armele, muniția, viața, roverul, dificultatea, statisticile, roboții cruțați, starea legăturii din cască și identificatorii replicilor consumate. Scriere în fișier temporar, apoi înlocuire. O salvare coruptă produce un mesaj clar și permite revenirea la meniu.

### Bugete (build de release, 1080p, pe Mac-ul cu Apple M4)

| | Țintă |
|---|---|
| Cadru total | sub 16,6 ms (peste 60,2 FPS) |
| FH, toate scripturile | sub 1,5 ms |
| Fizică | sub 3 ms |
| Entități cu decizii, simultan | 12, plus o turmă de 8 molcomi |
| Încărcarea misiunii | sub 10 s |

Raportăm întotdeauna timpul unui cadru complet împreună cu echivalentul în FPS, calculat ca `1000 / ms`. Distingem echivalentul unui singur cadru de media întregii probe. Timpii FH și ai fizicii sunt costuri parțiale. Valorile din Faza 0 rămân referință.

### Instrumente de dezvoltare

- F1: percepție, alertă, stare, jeton și țintă deasupra fiecărui inamic
- F2: coliziuni și navigație
- F3: timpi pe sistem
- F5: reîncărcare scripturi și date
- F6: salt la orice moment al misiunii
- F7: invincibilitate
- F8: joc / editor

---

## 12. Calitatea codului

Scopul: peste șase luni, Vlad deschide un fișier, înțelege ce face în două minute și îl poate repara fără ajutor.

### Reguli

1. **Fără numere magice.** Valorile de gameplay stau în `data/`. Constantele tehnice au nume și unitate: `kFixedStepSeconds`, `kMaxMoverPlanes`. Sunt acceptate direct doar 0, 1, 2 și valorile evidente din formule.
2. **Fără coordonate în cod.** Nicio poziție, rotație, mărime de zonă sau listă de inamici în cod nativ sau FH. Toate vin din scenă (secțiunea 13).
3. **O clasă, o responsabilitate, descrisă într-o propoziție fără „și”.** Fără `GameManager`, `Utils` sau `Helpers` care adună de toate.
4. **Compoziție, nu ierarhii.** Moștenire doar pentru interfețe mici. Un Hamal este date + comportament, nu `class Hamal : Enemy : Actor : Entity`.
5. **Dependențele se primesc prin constructor.** Fără singletonuri noi și fără stare globală nouă.
6. **Proprietate clară:** RAII și `std::unique_ptr` în C++. În codul C din CLove se respectă stilul existent, cu perechi `create`/`destroy`; nu se convertește în C++.
7. **Simularea nu știe de randare.** Poate rula fără fereastră. Fără asta nu există teste.
8. **Enum și tipuri proprii**, nu șiruri comparate prin cod. Șirurile rămân la granița cu FH și JSON, unde se validează o dată.
9. **Erorile se tratează sau se raportează.** Niciun rezultat ignorat, niciun `catch` gol.
10. **Comentariile spun de ce**, nu ce. Fără cod comentat, fără `TODO` fără tichet.
11. **FH, la fel:** un modul per fișier, funcții scurte, date separate de logică, fără variabile globale partajate între module.

Repere, nu dogme: funcții sub 40 de linii, fișiere sub 400. Depășirea se justifică în revizie.

### Împărțirea pe clase (orientativă; se adaptează la ce există)

```text
src/sim/     World  EntityRegistry  EventQueue  FixedClock
src/combat/  DamageResolver  Health  Shield  Weapon  ProjectileSystem
src/ai/      SightSense  HearingSense  Squad  AttackTokens  Herd  Navigator
src/scene/   SceneDocument  SceneLoader  SceneValidator  PrefabLibrary
src/script/  ScriptHost  ScriptBindings  ScriptReloader
src/editor/  EditorApp  CommandHistory  Selection  Viewport3D  Inspector
src/ui/      MainMenu  Hud  OptionsScreen  SubtitleQueue
```

### Exemplu

```cpp
// Respins: de unde vin 0.6, 120 și 34.2? Cine le schimbă?
if (dist(p, vec3(34.2f, 1.0f, -118.5f)) < 120 * 0.6f) spawnEnemy(3);

// Acceptat: regula în cod, valorile în date, locul în scenă.
const TriggerZone& zone = scene.trigger(event.triggerId);
if (zone.contains(player.position()))
    encounters.start(zone.encounterId());
```

### Ce numim „AI slop” și se respinge la revizie

- strat abstract cu o singură implementare, „pentru viitor”
- funcții duplicate cu nume ușor diferite, în loc să fie găsită cea existentă
- comentarii care repetă codul, antete decorative, fișiere `*_new`, `*_v2`, `*_final`
- verificări pentru situații imposibile, care ascund eroarea reală
- teste care verifică doar că funcția a fost apelată
- sisteme scrise, dar nelegate la joc
- decor împrăștiat aleator ca să pară plin; fiecare obiect are un rost: acoperire, reper, drum sau poveste
- raport „gata” fără ca jocul să fi fost pornit

### Porți automate

Rulează local, cu o singură comandă (`tools/check.sh`), și blochează integrarea:

- `clang-format` și `clang-tidy`, inclusiv `readability-magic-numbers` și `readability-function-size`, doar pe cod nou sau modificat; codul vechi se curăță când este atins
- compilare cu `-Wall -Wextra -Werror` pentru codul jocului, nu și pentru bibliotecile terțe
- teste, plus o rulare cu AddressSanitizer și UBSan
- un script care refuză coordonate literale în `scripts/` și în codul de gameplay
- validarea tuturor scenelor și fișierelor din `data/`

### Revizia

Agentul **Revizor** citește fiecare schimbare înainte de integrare și nu scrie cod. Răspunde la patru întrebări: Este cel mai simplu lucru care merge? Există deja în proiect? Pot șterge ceva? Ar înțelege Vlad peste șase luni? Obiecțiile lui se rezolvă sau se duc la Vlad.

---

## 13. Lumea, scena și editorul 3D

Răspunsul la întrebarea „cine pune pozițiile?”: **nimeni, în cod.** Le pui tu, cu mouse-ul.

### Cine face ce

| Unealtă | Face | Nu face |
|---|---|---|
| **Sculta** | modele de teren, clădiri, stânci, creaturi, utilaje și piese articulate | nu plasează inamici și nu conține logică de joc |
| **Editorul 3D** | așezare: obiecte, inamici, zone, căi, balize, lumină | nu modelează și nu sculptează terenul |
| **FH** | reguli: ce se întâmplă când intri într-o zonă | nu conține coordonate |

Punctul comun este **un singur fișier de scenă**, JSON, pe care jocul și editorul îl citesc cu același cod.

### Fișierul de scenă

```json
{
  "version": 1,
  "id": "nivel_01",
  "terrain": "models/insula.glb",
  "entities": [
    { "id": "e_0412", "name": "Baliza Releu", "prefab": "baliza",
      "position": [0, 0, 0], "rotation": [0, 0, 0, 1],
      "props": { "beacon": "releu" } },
    { "id": "e_0413", "name": "Turma de pe plaja", "prefab": "turma_molcomi",
      "position": [0, 0, 0],
      "props": { "adults": 5, "calves": 3, "path": "cale_plaja" } }
  ],
  "triggers": [], "paths": [], "cover": []
}
```

Zerourile sunt doar exemplu; valorile reale le scrie editorul.

- **ID-ul este stabil** și nu depinde de nume sau de ordine. Scripturile găsesc obiectele prin nume sau `props`, niciodată prin index.
- **Prefab:** șablon în `data/prefabs/`. Scena păstrează doar ce diferă de el. Schimbi Hamalul o dată, se schimbă peste tot.
- Scriere deterministă: aceeași scenă produce același fișier, ca diferențele din git să poată fi citite.
- Versiune și migrare pentru formatele vechi.

### Editorul 3D, pornind de la editorul 2D existent

**Întâi audit, apoi decizie.** Codex citește editorul 2D de pe branch-ul local și scrie în `docs/EDITOR.md` ce este independent de 2D și ce nu. Nu pornește altul de la zero fără să explice de ce.

```text
Nucleu comun:   document, selecție, anulare/refacere, salvare, proprietăți, validare
        |                                   |
   Vedere 2D (existentă,              Vedere 3D (nouă:
   rămâne funcțională)                cameră, selecție cu raza, mânere)
```

Dacă nucleul 2D este prea legat de hărți cu pătrate, se extrage doar ce se poate refolosi, în pași mici, cu editorul 2D funcțional după fiecare.

**Editorul rulează în joc:** F8 trece între joc și editare, în aceeași scenă și cu aceeași randare. Pui o echipă, apeși F8, te lupți cu ea, apeși F8, o muți.

**Versiunea 1 (atât, nimic mai mult):**

- cameră liberă; selecție cu click, selecție multiplă
- mutare, rotire, scalare cu mânere; aliniere la grilă și lipire de sol
- listă de prefaburi, cu plasare prin click
- panou de proprietăți generat din schema prefabului
- zone (cutie, sferă), căi pentru patrule și turme, puncte de acoperire
- duplicare, ștergere, căutare după nume
- anulare/refacere pentru **orice** acțiune
- salvare, copie automată la 2 minute, refuzul de a suprascrie un fișier modificat din afară
- validare cu click pe problemă: prefab lipsă, ID dublu, inamic în perete, cale ruptă, baliză fără zonă

**În afara versiunii 1:** sculptare de teren, modelare, editor de materiale, editor de animație, scripting vizual, colaborare. Editorul este o unealtă pentru Aurelia, nu un concurent pentru Unity.

### Lumea: cum se face bine

1. Codex propune o așezare cu forme cenușii, direct în fișierul de scenă, pornind de la harta din secțiunea 7.
2. Vlad o plimbă în editor și mută ce nu îi place. Din acel moment, **așezarea este a lui**: niciun agent nu mută obiecte existente fără cerere.
3. Abia după ce drumurile și luptele funcționează, vine decorul.

---

## 14. Asset-uri

Pentru prototipuri folosim forme simple în Sculta, cu dimensiunile corecte. [Prima probă artistică](docs/coast/README.md) rămâne în arhivă.

- **Modelăm în Sculta și așezăm obiectele în editor** (secțiunea 13). Folosim piese denumite, proporții la scară și export GLB cu texturi incluse. Verificarea se face în CLove. Importatorul curent citește geometrie statică. Mișcările picioarelor, reculul și reîncărcarea se pot testa cu piese rigide articulate. Importul animațiilor scheletale, al coliziunilor (`col_`) și al punctelor de prindere (`socket_`) se verifică separat înainte să depindem de ele. Numele necunoscute se semnalează.
- Refolosește roboții animați existenți: întâi scalare, culori și accesorii diferite, apoi modele dedicate.
- Animații minime pe robot: `idle`, `walk`, `run`, `aim`, `fire`, `hit`, `death`, plus cea specifică: `work`, `confused`, `order`, `bash`. Creaturi: `idle`, `graze`, `walk`, `run`, `sniff`, `frozen`, `bloom`, `hit`, `down`, `rise`. Înfloritul folosește modelul și scheletul molcomului, cu flori atașate. Puiul are proporții proprii, nu este adultul micșorat. Dacă una lipsește, se folosește `idle` și se scrie în jurnal.
- 1 unitate = 1 metru. Originea între tălpi. Axa „înainte” se documentează o singură dată, în CONTRACTS.md.
- `assets/LICENTE.md`: sursă, autor, licență și modificări pentru fiecare fișier. Fără licență clară nu intră în build.
- **Voce.** Prototipul poate folosi subtitrări englezești temporizate. Pentru a evalua relația cu Ilinca și efectul revenirii ei, proba narativă are nevoie de o voce în cască, inclusiv în introducere și în final. Sava nu are înregistrări vocale.

---

## 15. Organizarea agenților

### Faza 0: doar Arhitectul

1. **Protejează munca necomisă.** Worktree-urile noi pornesc dintr-un commit și **nu conțin** modificările necomise. Cere-i lui Vlad acordul pentru un commit de referință local, apoi marchează-l cu un tag. Nu folosi `reset`, `clean` sau `stash drop`. Nu face push.
2. Compilează, rulează, verifică lista din secțiunea 1.
3. Scrie `docs/AUDIT.md`: unde este fiecare sistem, ce API are FH local, ce se poate refolosi, unde există numere magice și poziții fixate în cod, starea editorului 2D, riscuri, performanța actuală.
4. Scrie `docs/CONTRACTS.md`: evenimente, ID-uri, bindinguri FH, ordinea pasului, scheme JSON, axe și unități.
5. Adaptează structura de foldere de mai jos la cea existentă. Nu muta fișiere doar ca să semene cu brief-ul.
6. Scrie `AGENTS.md` cu regulile din această secțiune și definițiile agenților.
7. Pregătește fișiere-schelet, ca fiecare agent să compileze de la început.

### Agenții

| Agent | Deține | Nu atinge |
|---|---|---|
| **Arhitect** | contracte, CMake, bucla principală, integrarea | – |
| **Punte** | legătura FH, evenimente, date, salvare, reîncărcare | AI, UI |
| **Luptă** | jucător, arme, avarie, proiectile, rover | scripturi de misiune |
| **Minte** | percepție, navigație, echipe, creaturi, `scripts/ai` | arme, randare |
| **Lume** | `data/scenes`, prefaburi, balize, `scripts/missions`, dialog | codul motorului |
| **Atelier** | scenă, validare, editorul 3D | gameplay |
| **Interfață** | meniu, HUD, opțiuni, subtitrări | gameplay |
| **Imagine** | efecte, lumină, animație, cer, post-procesare | gameplay |
| **Sunet** | mixaj, muzică pe straturi, efecte | gameplay |
| **Verificare** | teste, robot de joc, rapoarte | cod de producție |
| **Revizor** | citește fiecare schimbare (secțiunea 12) | nu scrie cod |

### Valurile

După Valul 0, Vlad a cerut să se lucreze individual. Perechile din tabel indică ordinea responsabilităților. Dacă Vlad cere din nou delegare, limita este de doi subagenți în paralel. Fiecare etapă se încheie cu un rezultat jucabil, verificat și salvat în Git.

| Val | Perechi, în ordine | Rezultat jucabil |
|---|---|---|
| **0. Temelia** | Punte + Atelier, apoi Atelier + Verificare | jocul de azi, identic, dar încărcat din scenă; F8 mută roverul și îl salvează |
| **1. Duelul** | Punte + Luptă, apoi Minte + Verificare | în fața stației: Arc și Nituitor contra Hamali, scut, moarte, reluare |
| **2. Echipa** | Luptă + Minte, apoi Interfață + Sunet | toți inamicii, toate armele, HUD, jetoane, confuzia |
| **3. Insula** | Lume + Punte, apoi Imagine + Minte | coborârea, Ilinca și răspunsul prin privire, plaja, stația, Releul, Pompele, turma, schimbarea cerului și dispariția păsărilor |
| **4. Liniștea** | Minte + Lume, apoi Sunet + Imagine | Înfloritul, zgomotul, Depozitul, absența și revenirea Ilincăi, eclipsa |
| **5. Fuga** | Lume + Imagine, apoi Interfață + Verificare | refluxul, mesajul de la Prag transmis de Ilinca, finalul, meniul viu |
| **6. Finisarea** | Verificare, apoi reparații țintite | build de release, 30 de minute fără erori grave |

La fiecare val: `docs/PROGRES.md` spune ce e gata, ce e în lucru și următorul pas, ca o sesiune nouă să poată continua fără istoric.

În valurile 1–3, editorul se completează doar când lipsește o funcție necesară. Revizia se face la finalul fiecărei etape.

**Valul 0 încheiat.** Vlad a acceptat testul automat de mutare, salvare și regăsire a trei obiecte la repornire. Aprobarea vizuală a terasei privește studiul V0-07 și arena Valului 1.

**Poarta după valul 1:** Vlad joacă arena 10 minute. Dacă lupta cu un singur tip de inamic nu este plăcută, nu se trece mai departe; se reglează. Este cea mai importantă decizie din plan.

**Poarta după valul 4.** Vlad joacă Depozitul cu căști, pe întuneric. Verificăm dacă îi lipsește vocea Ilincăi, dacă încă se poate orienta singur și dacă revenirea ei aduce ușurare. Dacă sala de sortare nu ține respirația în loc, se reglează ritmul și sunetul înainte de fugă.

### Reguli pentru toți

- Fiecare agent lucrează în worktree-ul și pe branch-ul lui, doar în fișierele deținute.
- Înainte să scrie ceva nou, caută dacă există deja.
- O schimbare de contract se cere Arhitectului; nu se face direct.
- Commituri mici, care compilează. Niciun test dezactivat ca să treacă.
- Arhitectul integrează câte un branch, compilează și testează după fiecare.
- Dacă FH sau CLove are o eroare, se repară la sursă, cu test de regresie. Nu se ocolește în joc.
- Agentul raportează: ce a făcut, cum a verificat, ce nu a putut verifica, ce a rămas. „Ar trebui să meargă” nu este verificare.

### Definiția unui agent Codex

Codex citește agenți de proiect din `.codex/agents/*.toml`; câmpurile obligatorii sunt `name`, `description` și `developer_instructions`. Exemplu:

```toml
name = "minte"
description = "Percepție, navigație, echipe și decizii AI în FH."
developer_instructions = """
Citește AGENTS.md, docs/CONTRACTS.md și secțiunile 6, 11 și 12 din brief.
Modifică doar fișierele atribuite agentului Minte.
Inamicii folosesc ultima poziție văzută, nu poziția reală.
Livrează cod, teste și un raport scurt cu ce ai verificat efectiv.
"""
```

Limita de agenți simultani, în `.codex/config.toml`:

```toml
[agents]
max_concurrent_threads_per_session = 2
```

Dacă versiunea locală de Codex nu recunoaște câmpul, verifică documentația ei: https://learn.chatgpt.com/docs/agent-configuration/subagents

---

## 16. Priorități

**P0 narativ.** Ilinca în cască, protagonistul fără voce, răspunsul prin privire și acțiune, izolarea din Depozit și revenirea ei fac parte din experiența de bază. Nicio tăiere de conținut nu mută dialogul către alt personaj.

**P0, fără ele nu există slice:** scena în fișier, editorul 3D versiunea 1, porțile automate; pas fix și evenimente; Nituitor și Arc; scut/viață; Hamal și Maistru; jetoane și percepție; culorile vizorului; confuzia Hamalilor; turma de molcomi și Înfloritul; auzul; balizele A și B în orice ordine, apoi C; cerul pe etape; tabere; checkpoint; meniu, HUD, pauză; refluxul și finalul.

**P1, îl fac bun:** Înfloritul mare, Săltărețul, Bătrâna turmei, Scutier, Iscoadă, Abataj, grenadă, muzică pe straturi, meniul care reflectă salvarea, Nea Tudose, roboți cruțați, gamepad, accesibilitate completă.

**P2, doar dacă restul e gata:** inamicul greu **Ciocanul**, mod foto, realizări, meteo dinamic.

**În afara proiectului:** multiplayer, lume deschisă, meșteșugit, arbori de abilități, editor generic pentru alte jocuri, Nivelurile 2-5.

Dacă timpul nu ajunge, se taie în ordinea: P2, Iscoada, Abataj, pasul fizic al balizelor. Nu se taie: trecerea liniștită a turmei, geamul, sala de sortare, robotul care trage pe lângă tine, replica finală a Ilincăi.

---

## 17. Tichetele valurilor 0 și 1

### Valul 0

**V0-01 Plasa de siguranță (Verificare).** Capturi din cinci puncte fixe și un traseu înregistrat, înainte de orice modificare. Gata când: se pot compara automat cu versiunea de după.

**V0-02 Scena în fișier (Atelier).** Mută toate pozițiile existente din cod în `nivel_01.json`. Gata când: jocul arată și se comportă identic cu V0-01, iar căutarea de coordonate în cod nu mai găsește nimic.

**V0-03 Valorile în date (Punte).** Vitezele, energia, raza radarului și restul valorilor existente trec în `data/`. Gata când: F5 schimbă viteza de mers fără repornire, iar o valoare greșită este refuzată cu numele câmpului.

**V0-04 Auditul editorului 2D (Atelier).** `docs/EDITOR.md`, cu ce se refolosește și ce nu. Gata când: Vlad a aprobat direcția.

**V0-05 Editor 3D, primul pas (Atelier).** F8, cameră liberă, selecție, mutare, anulare, salvare. Gata când: 100 de operații urmate de 100 de anulări lasă fișierul identic, iar editorul 2D încă funcționează.

**V0-06 Porțile automate (Verificare).** `tools/check.sh`. Gata când: un număr magic și o coordonată puse intenționat sunt respinse.

**V0-07 Cadrul-etalon (Imagine + Verificare), încheiat.** Studiul a refăcut un singur loc, terasa stației cu vedere spre plajă. Se păstrează [capturile și măsurătorile originale](docs/terrace/README.md). Noua probă industrială din secțiunea 2 este separată.

Condițiile verificate la încheierea studiului au fost următoarele.

- Există patru perechi de capturi înainte/după din același punct și cu aceeași orientare, câte una pentru fiecare lumină.
- Cadrul rămâne sub 16,6 ms (peste 60,2 FPS) pe Mac-ul cu Apple M4, în condițiile din secțiunea 11.
- Vlad a aprobat cadrul pentru Valul 1 și, ulterior, direcția industrială pentru întregul joc.

### Valul 1

**V1-01 Evenimente și ID-uri (Punte).** Gata când: un ID vechi nu mai găsește entitatea refolosită; ordinea evenimentelor este aceeași la două rulări.

**V1-02 Puntea FH (Punte).** Gata când: o eroare intenționată în `ai_decide` apare în jurnal cu linia ei și jocul continuă; F5 schimbă un comportament fără repornire.

**V1-03 Avarie și scut (Luptă).** Gata când: tabelul din secțiunea 5 trece ca test; scutul revine la 4,5 s cu toleranță de un pas.

**V1-04 Nituitor (Luptă).** Gata când: proiectilul nu trece prin pereți subțiri la 120 m/s; există toate elementele din „Senzația de tragere”.

**V1-05 Percepție (Minte).** Gata când: jucătorul din spatele unui perete nu este văzut; după pierderea contactului inamicul merge la ultima poziție, nu la jucător.

**V1-06 Hamal (Minte).** Gata când: parcurge muncă, bănuială, luptă, căutare și revenire; F1 arată starea și motivul; niciodată mai mulți trăgători decât jetoane.

**V1-07 Arena și reluarea (Arhitect).** Zona din fața Stației 07, cu trei acoperiri și terasa ca al doilea nivel. Gata când: 20 de morți și reluări consecutive, fără scurgeri sau inamici dublați.

**V1-08 Robotul de joc (Verificare).** Rulează simularea fără fereastră, cu sămânță fixă. Gata când: 100 de lupte se termină, iar raportul conține durata, precizia și cauza morții.

La începutul fiecărui val, Arhitectul scrie tichetele lui în același format.

---

## 18. Când este gata

Automat:

- [ ] compilare curată, teste trecute, fără erori la verificarea memoriei
- [ ] ambele ordini ale balizelor (A-B, B-A) duc la final
- [ ] salvare și încărcare la fiecare checkpoint, în fiecare ordine
- [ ] niciun text lipsă în catalogul campaniei `data/strings_en.json`
- [ ] privirea spre lampă, ignorarea lămpii și plecarea de lângă molcom produc reacții potrivite, fără a bloca jucătorul
- [ ] ambele ordini ale balizelor respectă indiciile observate și starea păsărilor
- [ ] în Depozit, inclusiv după încărcare sau moarte, nu scapă nicio replică ori subtitrare a Ilincăi până la restabilirea legăturii
- [ ] vocea din cască nu declanșează percepția creaturilor
- [ ] nicio coordonată și niciun număr magic în codul nou
- [ ] scena salvată, încărcată și salvată din nou este identică
- [ ] bugetele din secțiunea 11 respectate în cea mai grea luptă

Pentru Vlad:

- [ ] adaugă o echipă de inamici din editor, fără să scrie cod
- [ ] schimbă avaria unei arme dintr-un fișier, cu jocul pornit
- [ ] găsește singur, în cinci minute, codul unui comportament

Jucat de un om:

- [ ] coborârea sugerează un loc străin, apăsător și încă funcțional, fără să dezvăluie cauza dezastrului
- [ ] în cadrul comparativ, Hamalul pare capabil să ridice încărcătura, iar silueta, vizorul și căile de acces se disting în umbră
- [ ] jucătorul simte că i-a răspuns Ilincăi printr-un gest, deși Sava nu rostește nimic
- [ ] îi simte lipsa în Depozit și recunoaște imediat vocea care revine
- [ ] cineva care n-a văzut jocul termină nivelul fără ajutor
- [ ] după o moarte poate spune ce l-a ucis
- [ ] înțelege singur, la geam, că fungusul aude
- [ ] ezită înainte să pornească ultima baliză
- [ ] spune, fără să fie întrebat, că roboții aveau dreptate
- [ ] vrea să știe ce urmează

Ultimul punct este criteriul adevărat.
