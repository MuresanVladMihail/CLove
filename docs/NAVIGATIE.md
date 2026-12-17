# Navigație 2D și 3D · propunere pentru proba următoare

[Brief, secțiunea 11](../BRIEF_AURELIA_V3.md#11-arhitectura) · [Tura roboților](shift/README.md)

## Situația actuală

CLove oferă coliziuni, corpuri și teste de vizibilitate. Nu am găsit un planificator general de trasee în codul CLove sau Orbit. În Stația 07, două stivuitoare au culoare cunoscute. Încetinesc la apropierea de palet și așteaptă dacă le blochezi drumul. După o livrare, mecanicul alege o comandă disponibilă. Un rover parcat permanent pe traseu poate opri acea livrare. Arena F9 are propria logică de luptă.

## Prima probă

Aș testa [BigZaphod/AStar](https://github.com/BigZaphod/AStar) într-un program C separat. [Interfața](https://github.com/BigZaphod/AStar/blob/master/AStar.h) permite jocului să furnizeze vecinii și costurile. [Implementarea](https://github.com/BigZaphod/AStar/blob/master/AStar.c) alocă memorie la căutare. Măsurăm costul înainte de integrare. Biblioteca nu este inclusă în CLove.

| Hartă | Noduri | Lucruri care pot invalida un drum |
|---|---|---|
| 2D | celule sau puncte de trecere între camere | colțuri închise, uși, costul terenului, lățimea personajului |
| 3D la sol | puncte XYZ pe culoare și platforme, legături explicite prin rampe și lifturi | etaje suprapuse, pante, poarta hangarului, un lift nefuncțional |
| Turmă | cale desenată pentru lider și evitare locală pentru rest | un obstacol pe cale, treceri inaccesibile adulților |

Pentru roboți și pui verificăm profilul de 0,5 m din brief, iar pentru adulți 1,6 m. Stivuitorul încărcat are nevoie de o amprentă separată. Trebuie verificat și volumul măturat de palet în viraj. Un robot zburător ar avea propriul graf de culoare aeriene.

C ține graful, costurile și căutarea. FH alege o destinație și reacționează la sosire sau la un drum blocat. Nu apelăm FH pentru fiecare vecin. Pentru aceeași destinație păstrăm drumul până când o muchie relevantă se schimbă. O persoană care traversează culoarul provoacă o oprire scurtă. Pentru un vehicul staționat persistent cerem ocolire. Păstrăm ultimii metri de aliniere pe furci și luăm rampa numai cu loc rezervat. Pentru mișcare liberă pe relief neregulat, [Recast și Detour](https://github.com/recastnavigation/recastnavigation) oferă o plasă de navigație, căutări și evitare în grup. Ar introduce C++ în motor. Alegerea actuală pentru probă este graful în C.

## Criterii de decizie

1. Aceleași intrări trebuie să dea același drum. Verificăm rezultatul cu Dijkstra pe hărți mici și refuzăm traseele prin colțuri sau între etaje fără legătură.
2. Testăm căutare cu țintă inaccesibilă, traseu alternativ, întrerupere în timpul încărcării, pierderea accesului la lift și două utilaje care cer același culoar îngust.
3. Comparăm pe M4 aceleași cadre cu și fără căutare, cu 1, 12 și 20 de actori. Raportăm separat căutările, numărul de noduri, alocările, timpul de așteptare și percentilele 95 și 99. Limităm căutările pornite într-un pas. Dacă o singură căutare depășește bugetul, testăm o implementare incrementală cu memorie reutilizabilă înainte de adoptare.
4. Deciziile pot rula la 10 Hz, deplasarea continuă la 60 Hz. Verificăm costul cadrului complet față de 16,6 ms (60,2 FPS) și inspectăm vârfurile. Suprapunerea F2 trebuie să arate drumul ales, lățimea liberă și motivul opririi.
5. După probă, bibliotecile intră numai cu versiune fixată, licență și teste Windows, macOS și Linux. Nicio bibliotecă nouă de navigație nu este necesară pentru buildul actual.
