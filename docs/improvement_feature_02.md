# Improvement feature 02: Cząsteczki (dym, iskry, kurz, deszcz, śnieg)

Status: zaimplementowane fazy 1–5 i 7, bez strojenia i pomiarów (sekcja 10). Decyzje użytkownika w sekcji 11. Branch: `feature/particles` (od `main` z PR #1, płynny ruch).
Zakres: nowy katalog `effects/`, `widgets/egamewidget.h/.cpp`, `widgets/egamewidgetpaint.cpp` (kilka jednolinijkowych hooków), `widgets/egamewidgetevents.cpp`, `esettings.*`, `widgets/esettingsmenu.cpp`, `text/language.txt`, `emainwindow.cpp` (overlay FPS), `CMakeLists.txt`, `eZeus.pro`. Dwie drobne zmiany poza warstwą prezentacji: publiczny getter w `buildings/eresourcecollectbuilding.h` i powiadomienie wizualne o zawaleniu (`buildings/ebuilding.cpp`, `engine/egameboard.h/.cpp`), bez wpływu na logikę.

## 1. Cel

Miasto ma wyglądać na „żywe”:

- dym z pracujących warsztatów (odlewnia, mennica, rafineria, zbrojownia, ...) i z pożarów,
- para z tłoczni oliwy, winiarni i mleczarni,
- **domy nie mają kominów**: dymią wyłącznie w czasie pożaru i po zawaleniu,
- iskry z kuźni oraz żar unoszący się nad pożarami i ogniem sanktuariów,
- kurz za maszerującym wojskiem, przy walce, przy budowie sanktuariów i przy zawaleniu budynku,
- pogoda: deszcz i śnieg (topniejący od razu, bez pokrywy śnieżnej) jako warstwa ekranowa nad mapą, pod UI, z lekkim przyciemnieniem przy deszczu.

Styl: **nowoczesny**, czyli miękkie, półprzezroczyste cząsteczki z płynnym skalowaniem i zanikiem, a nie pikselowe imitacje sprite'ów z 2000 roku.

Ograniczenia:

- **Cząsteczki są czysto wizualne.** Nie zmieniają symulacji, tempa gry, RNG gry (`eRand`) ani formatu zapisu.
- **Wyłączenie cząsteczek daje obraz identyczny z dzisiejszym.** Przy wyłączonym ustawieniu żaden hook nic nie emituje i nie rysuje, tekstury nie są nawet tworzone.
- Diff w `egamewidgetpaint.cpp` (~3960 linii) ma być mały: tylko pojedyncze wywołania. Cała logika w `effects/`.
- Działa w obu trybach ruchu (płynnym i klasycznym), na wszystkich rozmiarach kafli `s15/s30/s45/s60` i we wszystkich 4 kierunkach obrotu.

Poza zakresem: shadery, oświetlenie, odbicia w wodzie, ptaki, mgła wojny jako efekt cząsteczkowy, zmiany w logice pożarów i pogody wpływające na grę (np. deszcz gaszący pożary).

## 2. Stan obecny (analiza)

### 2.1 Pętla rysowania mapy

`eGameWidget::paintEvent` (`widgets/egamewidgetpaint.cpp:385`):

| Linia | Co |
|---|---|
| `:432-435` | `eFrameClock::logicSteps()` × `logicStep()` (20 Hz: zegary animacji, symulacja) |
| `:436-438` | `updateCamera(eFrameClock::frameDtMs())` raz na klatkę (tryb płynny) |
| `:441-456` | `eShakeGuard`: offset trzęsienia ziemi tylko do renderu |
| `:459-466` | `renderAlpha`, `renderSnapId`, `charAlpha` (interpolacja z feature 01) |
| `:470-472` | `p.translate(mDX, mDY)`, `eTilePainter tp(p, mTileSize, mTileW, mTileH)` |
| `:714-1148` | lambda `buildingDrawer(tile)` |
| `:1149-2108` | **główna pętla** `iterateOverVisibleTiles(...)`: teren, postacie, budynki, pociski, fale |
| `:2110` | `tp.handleScheduledDraw()` (zaplanowane tekstury, np. zapasy na agorze) |
| `:2112-2142` | wielokąt tras patroli |
| `:2144-3956` | podgląd budowy (tekst, wymiary, kolorowane sylwetki budynków) |

Po `paintEvent` `eWidget::paint` (`widgets/ewidget.cpp:214-228`) rysuje dzieci widgetu (menu gry `mGm`, menu armii itd.), czyli **UI jest zawsze nad tym, co narysuje `paintEvent`**.

**Painter's algorithm.** `iterateOverVisibleTiles` (`widgets/egamewidget.cpp:740-772`) chodzi po kaflach w układzie obróconym („dtile”: `y` to pół-wiersze, `x` kolumny), od góry ekranu w dół. Zakres to widoczny prostokąt plus margines (`minX-5..maxX+10`, `minY-10..maxY+35`, `:759-763`), więc obejmuje też wysokie budynki tuż pod dolną krawędzią. Uwaga: ta funkcja woła `eRand::rand()` i odtwarza dźwięki otoczenia (`:751-756`), więc **nie wolno jej wołać drugi raz** na potrzeby cząsteczek.

W jednej iteracji (dla kafla `T`, `:1149-2107`):

1. teren, owce, patrole, ryby (`:1690-1730`), mosty, spawnery, ogień sanktuarium (`:1953-1966`),
2. postacie z kafli **wcześniejszych** (`T-(3,3)` duże, potem górny, lewy i prawy sąsiad, z clip rectami, `:2028-2072`),
3. `drawBanners()` (`:2074`), **`buildingDrawer(tile)` (`:2076`)**, przejście dla pieszych (`:2077-2078`),
4. `drawMissiles()` (`:2080`), fale/lawa/osuwisko (`:2082-2097`).

Budynek wielokafelkowy rysowany jest „plastrami” na kaflach dolnej krawędzi swojego prostokąta tekstury (clip rect na pół kafla, `:1013-1043`). Ostatni plaster (`last = fitXB && fitYB`, `:1015`) jest na dolnym narożniku w układzie obróconym. W bloku `if(last)` (`:1099-1133`) rysowane są dżuma, **ogień** i blessed/cursed. To naturalne miejsce na „raz na budynek”.

### 2.2 Przeliczanie pozycji świat → ekran

- `eTilePainter::drawPositon` (`widgets/etilepainter.cpp:99-106`): `pixX = round(0.5*(x - y)*mTileW)`, `pixY = round(0.5*(x + y)*mTileH)`, plus translacja paintera (`mDX + pozycja widgetu`). `x, y` to współrzędne kafla **po obrocie** („współrzędne tp”).
- Wysokość: odjęcie `h` od obu współrzędnych podnosi punkt o `h*mTileH` pikseli (pociski, `:1543-1555`; `drawXY` robi `rx -= a; ry -= a` dla wysokości terenu, `:96-97`).
- Ruch poziomy na ekranie o `u` szerokości kafla: `x += u, y -= u`.
- `drawXY(tx, ty, rx, ry, wSpan, hSpan, a)` (`:63-98`): kafel planszy → współrzędne tp z obrotem (`eTileHelper::tileIdToRotatedTileId`, tylko int) i wysokością.
- Rozmiary kafli: `eTileSize {s15, s30, s45, s60}` (`engine/etile.h:17-19`), `mTileW/mTileH` = 30×15, 60×30, 90×45, 120×60 (`textures/egametextures.cpp:2322-2331`). Offsety sprite'ów skalują się przez `mTileH*offset/30` (`etilepainter.cpp:34-35`).
- Postacie: `drawCharacters` liczy `x, y` w tp (`:1311-1323` + korekta wysokości `:1324-1383`) i rysuje bezpośrednio przez `tex->render(r, mDX + 0.5*(x-y)*mTileW - offX, ...)` (`:1384-1398`).

**Wniosek:** sprite'y budynków **nie obracają się** z mapą, przesuwa się tylko punkt zaczepienia. Komin jest więc w stałym miejscu względem sprite'a na ekranie, a nie w stałym miejscu planszy. Cząsteczki należy trzymać we współrzędnych tp (tile units, po obrocie), a nie w układzie planszy.

### 2.3 Źródła emisji

Typy budynków: `eBuildingType` (`buildings/ebuilding.h:17-251`). Brak kuchni, domy nie mają kominów w sprite'ach.

| Grupa | Typy (`eBuildingType::`) | Klasa | Efekt |
|---|---|---|---|
| Hutnictwo | `foundry`, `mint`, `refinery` | `eResourceCollectBuilding` (`buildings/efoundry.cpp`, `emint.cpp`, `erefinery.cpp`) | dym + iskry |
| Kuźnie i warsztaty brązu | `armory`, `sculptureStudio` | `eProcessingBuilding` (`earmory.cpp`, `esculpturestudio.cpp`) | dym + iskry |
| | `chariotFactory` | `eEmployingBuilding` | dym |
| | `triremeWharf` | `etriremewharf.cpp` | dym (smoła) |
| Pył, trociny | `timberMill`, `masonryShop`, `blackMarbleWorkshop` | | kurz |
| Para | `olivePress`, `winery`, `dairy` | | jasna para |
| Ogień sanktuarium | `templeTile` (id ≥ 10, `monument()->finished()`) | rysowany `:1953-1966` (`builTexs.fSanctuaryFire`) | żar + lekki dym |
| Pożar | dowolny, `eBuilding::isOnFire()` (`ebuilding.h:331`, **nie const**) | `drawFire` `:755-767`, wołany `:1121-1126` (`last`) i `:1136-1141` (płaskie) | gęsty dym + żar |
| Zawalenie | `eBuilding::collapse()` (`buildings/ebuilding.cpp:2428`). `eEvent::collapse` (`engine/eevent.h:6`) jest emitowane **przed** zawaleniem tylko z pożaru i braku konserwacji (`ebuilding.cpp:2363, :2402`). Zawalenie przez walkę (`defend`, `:2536`) i trzęsienie ziemi (`egameboard.cpp:3181`) zdarzenia nie wysyła, więc do pokrycia wszystkich przyczyn potrzebne jest osobne powiadomienie z `collapse()` (3.8) | chmura kurzu + dym z gruzów |
| Walka | `eCharacterBase::fighting()` (`characters/echaracterbase.h:186`) | | kurz pod nogami |
| Marsz armii | `isSoldier()` (`:208-214`) i `actionType() == walk` (`:202`) | | kurz za oddziałem |
| Budowa | `actionType() == build` (artisans przy sanktuarium) | | drobny pył |
| Bogowie | `eMissileType::god` (`missiles/emissile.h:101`), rysowane w `drawMissiles` `:1525-1559` | | iskry/ślad |

Czy budynek pracuje:

- `eBuilding::overlayEnabled()` (`ebuilding.h:350`): domyślnie `enabled()`, podklasy nadpisują przez `setOverlayEnabledFunc`. Ta sama bramka decyduje o animacji overlayu na mapie (`egamewidgetpaint.cpp:1082`), więc dym zgadza się z animacją oryginału.
- `eEmployingBuilding::effectiveness()` (`buildings/eemployingbuilding.h:20`): wypełnienie etatów ×1.5 (blessed) / ×0.5 (cursed), 0 przy `shutDown()`. Dobre do skalowania intensywności.
- `eProcessingBuilding::rawCount()` (`eprocessingbuilding.h:43`, publiczne): overlay pracy tylko przy `enabled() && rawCount > 0` (`.cpp:31-33`).
- `eResourceCollectBuilding`: `rawCount()` jest **protected** (`.h:52`). `getOverlays` pokazuje overlay „czekania” przy `mRawCount <= 0` (`.cpp:49-127`). Żeby dym z odlewni nie leciał, gdy górnik jeszcze nie przyniósł rudy, potrzebny jest publiczny getter `int rawCount() const` (zmiana tylko w nagłówku, bez zmian w logice i zapisie).
- `textureTime()` (`ebuilding.cpp:2411`) = `mFrameShift + board.frame()`, gdzie `mFrameShift` to losowe 0-99 na budynek. Przydatne jako stała faza (np. przesunięcie pulsowania dymu), żeby budynki nie dymiły synchronicznie.

Inne: `eGameBoard::duringEarthquake()/duringTidalWave()/duringLandSlide()/duringLavaFlow()` (`engine/egameboard.h:620-632`), jeden handler zdarzeń `eGameWidget::handleEvent` (`widgets/egamewidgetevents.cpp:166`, filtruje do gracza od `:167`).

### 2.4 Tekstury

Oryginalne sprite'y efektów (`textures/edestructiontextures.h:71-101`, dla wszystkich 4 rozmiarów):

| Pole | Klatki | Uwagi |
|---|---|---|
| `fFire` | 3 warianty (26/26/18) | ogień budynku, rysowany już dziś |
| `fBlessed`, `fCursed` | 24 | błyski nad budynkiem |
| `fPlague` | 18 | |
| `fWave`, `fLava`, `fDust` (4 × 9) | | ładowane leniwie (`eGameTextures::loadDust` itd.), używane przez pociski fali/lawy/osuwiska |
| `eBuildingTextures::fFoundryOverlay` (12), `fSanctuaryFire` (12), `fRefineryOverlay`, `fMintOverlay` | | animowane overlaye budynków |

**Brak sprite'ów dymu, pary, iskier, deszczu i śniegu.** `fDust` to pełne chmury dla osuwiska (duże, w kształcie klina), nie nadają się na pojedyncze cząsteczki. Gry nie da się też „wyciągnąć” z `fFire` w formie cząsteczek. Wniosek: tekstury generujemy proceduralnie przy pierwszym użyciu.

`eTexture` (`etexture.h/.cpp`):

- `load(r, SDL_Surface*)` → `SDL_CreateTextureFromSurface` i **zwalnia** przekazaną powierzchnię (`:55-69`).
- `setAlpha` / `clearAlphaMod` (`:373-379`), `setColorMod` / `clearColorMod` (`:383-389`). Brak settera blend mode, ale `tex()` (`etexture.h:106`) daje surowe `SDL_Texture*`.
- `render(r, srcRect, dstRect, flipped)` (`:287`) pozwala skalować przez `dstRect`.
- Sprite'y gry są wycinkami wspólnego atlasu (`setParentTexture`, `:401`), więc mody na nich zmieniają cały atlas. **Nasze tekstury muszą być osobne**, wtedy możemy dowolnie ustawiać alpha/color mod bez przywracania.

SDL: `release-2.32.10` (`CMakeLists.txt:29`; Homebrew `sdl2-compat 2.32.x`). Dostępne: `SDL_BLENDMODE_BLEND`, `SDL_BLENDMODE_ADD`, `SDL_ComposeCustomBlendMode` (używane już w `etexture.cpp:182, :245`), `SDL_SetTextureScaleMode` (≥ 2.0.12), `SDL_RenderCopyF`, `SDL_RenderGeometry` (≥ 2.0.18). Render batching SDL jest domyślnie włączony (nie wymuszamy sterownika), a alpha/color mod idą per komenda, więc seria `SDL_RenderCopyF` tej samej tekstury batchuje się dobrze.

Uwagi:

- `ePainter` nie ustawia `SDL_SetRenderDrawBlendMode`, a domyślne jest `NONE`. `fillRect` z alfą < 255 nie przyciemni obrazu bez ręcznego ustawienia BLEND (dotyczy przyciemnienia przy deszczu).
- Klatka rysuje się do `mFrameTarget` w rozmiarze logicznym (`emainwindow.cpp:161`, kopiowanie `:845-850`). Kod tworzący tekstury przez render target musi wrócić przez `eTexture::restoreRenderTarget(r)`. Generowanie z `SDL_Surface` tego problemu nie ma.
- Renderer jest tworzony raz w `eMainWindow::initialize` (`emainwindow.cpp:67`), więc tekstury utworzone leniwie żyją do końca programu.

### 2.5 Czas, pauza i prędkość gry

- `logicStep()` (`:317-370`) tyka 20 Hz zawsze, także w pauzie i przy otwartych dialogach. `mFrame++`, `mBoard->incFrame()` (zegar animacji budynków i **ognia**) idą dalej, a `mBoard->incTime()` tylko przy `incTime == true` (`:353`). Czyli w pauzie budynki, ogień i woda **dalej się animują**, a postacie stoją.
- Prędkość gry (`sSpeeds = {2, 10, 25, 50, 100, 100}`, `widgets/egamewidget.h:316`) zmienia tylko `by` symulacji. Animacje sprite'ów biegną w czasie rzeczywistym niezależnie od prędkości.
- `eFrameClock::frameDtMs()`: w trybie płynnym realny dt (max 100 ms), w klasycznym zawsze 50 ms (`eframeclock.cpp:43-48`).

### 2.6 Pogoda

**Gra nie ma pogody, klimatu ani pór roku.** Brak trafień dla climate/weather/season/winter/snow/rain w kodzie i w plikach `Adventures/`. Istnieje tylko data gry: `eGameBoard::date()` (`engine/egameboard.h:283`) z `eMonth` (`engine/edate.h:8-21`), zapisywana w `egameboardwrite.cpp:24`, oraz `eWorldMap` (greece1-8, poseidon1-4, `engine/eworldboard.h:10-24`), czyli tylko identyfikator mapy świata. Nie da się rzetelnie stwierdzić, że mapa jest „zimowa”.

### 2.7 RNG

`eRand` (`erand.h:7-17`) to globalny `mt19937` seedowany z `random_device`, używany w ~139 miejscach symulacji. Nie jest zapisywany, ale jest współdzielony. Renderer już go dziś konsumuje (dźwięk w `iterateOverVisibleTiles`, shake w `logicStep`, `eDustMissile::getTexture` `missiles/edustmissile.cpp:24`). Cząsteczki dostają **własny** generator i nie dokładają kolejnych wywołań `eRand`.

### 2.8 Ustawienia

`eSettings` (`esettings.h:13-15`): `fSmoothMotion`, `fVSync`, `fFpsLimit`. Zapis `key "value"` (`esettings.cpp:41-45`), odczyt z `settings.count(key)`, żeby stare pliki dostały wartości domyślne (`:63-76`). Menu: ramka ruchu w `widgets/esettingsmenu.cpp:253-292`, `createOptionBox` (`:53-79`), `textOr(key, fallback)` (`:81-85`). Teksty w `text/language.txt:123-124`. `eGameWidget` ma dostęp do ustawień przez `window()->settings()` (np. `widgets/egamewidget.cpp:2486`), więc nie trzeba osobnego „apply”.

## 3. Architektura rozwiązania

### 3.1 Decyzja: gdzie rysować cząsteczki „w świecie”

Rozważone warianty:

| Wariant | Plusy | Minusy |
|---|---|---|
| A. Osobna warstwa po pętli kafli (po `:2110`) | najprostszy, 1 hook rysujący | dym i kurz zawsze **nad** wszystkim: kurz przy żołnierzu za budynkiem przykrywa budynek z przodu, dym z budynku z tyłu przykrywa wysoki budynek z przodu |
| **B. Kubełki per kafel w pętli painter's algorithm** | poprawne przesłanianie przez budynki i postacie z przodu, koszt O(N) na klatkę | trzeba kubełkować cząsteczki po kaflu zaczepienia |

**Wybór: B.** Każda cząsteczka ma **kafel zaczepienia** (obrócone `rtx, rty`), czyli kafel, na którym rysuje się źródło: ostatni plaster budynku, kafel postaci, kafel ognia. Cząsteczki zaczepione w `T` rysujemy w iteracji `T` zaraz po `buildingDrawer(tile)` (`:2076`). Dzięki temu:

- dym jest nad własnym budynkiem i nad wszystkim „za nim” (narysowanym wcześniej),
- budynki, postacie i pociski z kafli „z przodu” (rysowane później) przesłaniają dym i kurz,
- dym wysoko nad budynkiem wychodzi w obszar kafli „za nim”, więc jest poprawnie nad nimi.

Drobny artefakt: dym wznoszący się wyżej niż wysoki budynek stojący dokładnie przed nim zostanie przez ten budynek przycięty, mimo że powinien go „przekroczyć”. Przy półprzezroczystym dymie to akceptowalne i zgodne z tym, jak gra traktuje inne efekty (ogień, overlaye).

Wariant A zostaje jako przełącznik debug (`sOverlayAllWorldParticles` w `eparticlesystem.cpp`) do porównania.

### 3.2 Decyzja: pogoda

Warstwa ekranowa w `paintEvent` po wielokącie patroli (`:2142`), **przed** podglądem budowy (`:2144`), żeby sylwetka i teksty budowania były czytelne. UI (dzieci widgetu) jest i tak rysowane później. Obszar: `0..width() - mGm->width()` × `0..height()`, czyli bez prawego panelu.

Pozycje kropli zaczepione „w świecie z wrapem”: `screenX = wrap(worldX + mDX, viewW)`, tak samo `Y`. Przy przewijaniu deszcz przesuwa się razem z mapą, a nie „przykleja do szyby”. Nie zależy to od obrotu ani rozmiaru kafla.

### 3.3 Decyzja: model symulacji cząsteczki

**Trajektorie analityczne + własny zegar cząsteczek aktualizowany co klatkę renderu.**

- `eParticleSystem` ma zegar `mTimeMs`, zwiększany raz na klatkę o `eFrameClock::frameDtMs()` (płynny: realny dt; klasyczny: 50 ms).
- Cząsteczka zapisuje stan **przy narodzinach** (pozycja startowa, prędkości, czas narodzin, czas życia, rozmiary, kolor, faza). Pozycja w klatce to funkcja wieku `t = mTimeMs - birth`:
  ```
  u(t) = u0 + vu*t + wind*t*t*0.5 + swayAmp*sin(swayFreq*t + phase)   // poziomo, w szer. kafla
  v(t) = v0 + vv*t - 0.5*g*t*t                                         // w górę, w wys. kafla
  x_tp = ax + u - v ;  y_tp = ay - u - v                               // patrz 2.2
  size(t) = lerp(s0, s1, t/life) ; alpha(t) = fadeIn/fadeOut(t/life) * a0
  ```
- Brak całkowania krok po kroku, więc brak `prev/cur` i interpolacji. Wynik jest płynny przy każdym FPS, a w trybie klasycznym próbkowany co 50 ms (wygląda jak reszta gry w tym trybie).
- Emisja co klatkę renderu, ale **stochastycznie z częstością na sekundę**: oczekiwana liczba = `rate * dtSec`, czyli `n = floor(x) + (rnd < frac(x))`. Wynik nie zależy od FPS i nie wymaga stanu per emiter (nie trzymamy wskaźników do budynków).

Alternatywa „update w `logicStep()` 20 Hz + interpolacja jak postacie” wymaga podwójnego stanu, `snapshotId` i obsługi pauzy/teleportów, a zysk jest żaden, bo cząsteczki nie wpływają na symulację. Odrzucona.

### 3.4 Decyzja: pauza, prędkości, tryb klasyczny

| Sytuacja | Zachowanie | Uzasadnienie |
|---|---|---|
| Pauza / otwarty dialog (użytkownikowi obojętne, zostaje propozycja) | cząsteczki dalej lecą; emisja z budynków, ognia i sanktuariów trwa; **emisja od postaci (marsz, walka, budowa) wstrzymana** | spójne z grą: w pauzie ogień i overlaye budynków dalej się animują, a postacie stoją |
| Prędkości 2–100 | czas rzeczywisty, tempo cząsteczek bez zmian | jak animacje sprite'ów; kurz za wojskiem i tak „przyspiesza”, bo żołnierze idą szybciej |
| Max prędkość (5 iteracji) | j.w. | |
| Tryb klasyczny (`smooth_motion "false"`) | działa, zegar +50 ms na klatkę | cząsteczki niezależne od `smooth_motion`; wyłącza je tylko `particles` |
| Minimalizacja | `frameDtMs` jest ograniczone (≤ 100 ms), `eFrameClock::reset()` po przywróceniu | brak „wybuchu” emisji |
| Zmiana obrotu mapy | **czyszczenie wszystkich cząsteczek świata** | pozycje są w układzie tp; po obrocie komin jest gdzie indziej; przez ~1 s dym „odrasta” |
| Zmiana rozmiaru kafla | bez czyszczenia | współrzędne i rozmiary są w jednostkach kafla |
| Nowa plansza (`setBoard`) | czyszczenie | |

„Postacie stoją” system wie z flagi `simRunning` przekazywanej co klatkę. Najprościej: `!mPaused && !mLocked && !mMsgBox && !mInfoWidget` (ten sam warunek co `incTime` w `logicStep`, `:352`; liczbę dzieci można pominąć).

### 3.5 Struktura danych

```cpp
struct eParticle {            // AoS, ~64 B
    float fAX, fAY;           // punkt zaczepienia w tp (tile units, po obrocie)
    float fU0, fV0;           // offset startowy (szer./wys. kafla)
    float fVU, fVV;           // prędkości [kafel/s]
    float fG, fWind;          // grawitacja, dryf
    float fSwayAmp, fSwayFreq, fPhase;
    float fBirthMs, fLifeMs;
    float fS0, fS1;           // rozmiar w wys. kafla (pikseli = s*mTileH)
    uint8_t fR, fG8, fB, fA0; // kolor bazowy
    uint8_t fShape;           // indeks w atlasie (softDisc, spark, streak, flake)
    uint8_t fBlend;           // blend / add
    int16_t fRTX, fRTY;       // kafel zaczepienia (obrócony)
    int32_t fNext;            // lista w kubełku
};
```

- **Pula o stałym rozmiarze** (`std::vector<eParticle>` z `reserve(cap)`), usuwanie martwych przez swap-remove w `beginFrame()`. Kolejność w puli nie ma znaczenia, bo rysujemy z kubełków.
- **AoS, nie SoA**: rysowanie potrzebuje wszystkich pól naraz, a kosztem są wywołania SDL, nie arytmetyka. SoA nic tu nie da.
- **Kubełki**: `std::vector<int32_t> mHead` o rozmiarze `boardW*boardH` (indeks `rty*boardW + rtx`; dla planszy 250×250 to 250 KB), lista `mTouched` do zerowania tylko użytych kubełków. Przebudowa w `beginFrame()`, a nowe cząsteczki są dopinane do listy kubełka przy emisji.
- **Limity** (gęstość niska / normalna / wysoka): świat 600 / 1500 / 3000, pogoda 250 / 600 / 1200. Po zapełnieniu nowe cząsteczki są odrzucane (emisja i tak dotyczy tylko widocznego obszaru, a stare umierają w ≤ 5 s).
- **RNG**: `std::minstd_rand mRng` w systemie (seed z `std::random_device` przy tworzeniu). Zero wywołań `eRand`.

### 3.6 Tekstury proceduralne

`effects/eparticletextures.*`: przy pierwszym rysowaniu (gdy cząsteczki są włączone) generowany jest jeden atlas `SDL_Surface` RGBA (np. 128×64):

| Kształt | Rozmiar w atlasie | Opis |
|---|---|---|
| `softDisc` | 64×64 | gaussowskie koło, alfa `exp(-r²/2σ²)`, biały (kolor przez color mod) |
| `spark` | 16×16 | jasny środek, szybki spadek alfy |
| `streak` | 4×32 | pionowa smuga z zanikiem na końcach (deszcz) |
| `flake` | 16×16 | miękkie koło z ostrzejszym brzegiem (śnieg) |

- Z jednej powierzchni powstają **dwie** tekstury: `BLEND` (dym, kurz, deszcz, śnieg) i `ADD` (iskry, żar). Blend mode jest per tekstura, więc tak jest prościej niż przełączanie. Przy pierwszej teksturze trzeba zrobić kopię powierzchni (`SDL_DuplicateSurface`), bo `eTexture::load` ją zwalnia.
- `SDL_SetTextureScaleMode(tex, SDL_ScaleModeLinear)`. **Jeden atlas dla wszystkich rozmiarów kafli**: rozmiar na ekranie to `s * mTileH` pikseli, skalowanie przez `dstRect` (`SDL_RenderCopyF`). Atlas jest robiony pod `s60` (największy), więc przy mniejszych tylko zmniejszamy. Miękkie kształty skalują się dobrze bez mipmap.
- Kolor i alfa przez `SDL_SetTextureColorMod/AlphaMod` na **naszej** teksturze, przed każdą cząsteczką. Nie dotyka to atlasów gry.
- Dym: szary 90-120, przy pożarze ciemniejszy 50-70; kurz: beżowy (180, 160, 120); iskry: (255, 180, 80) ADD; żar: (255, 120, 40) ADD; deszcz: (170, 190, 220) α 110; śnieg: biały α 200.

### 3.7 API i przepływ w klatce

```cpp
// effects/eparticlesystem.h
class eParticleSystem {
public:
    struct eFrameParams {
        double fDtMs;           // eFrameClock::frameDtMs()
        eWorldDirection fDir;
        int fBoardW, fBoardH;
        int fTileW, fTileH;
        int fDensity;           // 0..2
        bool fSimRunning;       // postacie się ruszają
    };
    void clear();
    void beginFrame(const eFrameParams& p);   // zegar, usuwanie martwych, kubełki, czyszczenie po obrocie

    // emisja (wołana z hooków w pętli rysowania, tylko dla widocznych obiektów)
    void emitBuilding(eBuilding* b, double ox, double oy, int rtx, int rty);   // ox,oy = origin sprite'a w tp
    void emitFire(double fx, double fy, int rtx, int rty);
    void emitSanctuaryFire(double fx, double fy, int rtx, int rty);
    void emitCharacter(const eCharacter* c, double x, double y, int rtx, int rty);
    void emitMissile(const eMissile* m, double x, double y, int rtx, int rty);
    void burstCollapse(double x, double y, int rtx, int rty, int span);

    // rysowanie
    void drawTile(ePainter& p, int rtx, int rty) const;  // cząsteczki zaczepione w kaflu
    int drawnLastFrame() const;                          // do overlayu FPS
};
```

```cpp
// effects/eweather.h
class eWeather {
public:
    void update(const eDate& date, double dtMs, int density, bool enabled);  // intensywność, przejścia
    void draw(ePainter& p, int viewW, int viewH, int camX, int camY);       // warstwa ekranowa
};
```

`eGameWidget` ma pola `eParticleSystem mParticles; eWeather mWeather;` oraz pomocniczy `bool mParticlesOn` liczony raz na klatkę z `window()->settings()`. Każdy hook w `paintEvent` ma postać `if(mParticlesOn) mParticles.xxx(...);`.

Przeliczenie piksela w `drawTile`: `px = p.x() + 0.5*(x - y)*tileW`, `py = p.y() + 0.5*(x + y)*tileH` (ta sama formuła co `eTilePainter`, ale `SDL_RenderCopyF` z pozycją float zamiast `round`, więc wolno lecący dym nie skacze o piksel). `p.x()/p.y()` uwzględniają `mDX/mDY` i shake (`widgets/epainter.h:57-58`).

### 3.8 Tabela emiterów

`effects/eparticleemitters.*`: statyczna tabela `eBuildingType → lista eEmitterDef`:

```cpp
struct eEmitterDef {
    eParticleKind fKind;    // smoke, sparks, dust, steam
    float fOX, fOY;         // punkt emisji względem origin sprite'a (tp, jak eOverlay::fX/fY)
    float fRate;            // cząsteczek/s przy effectiveness = 1, gęstość normalna
};
```

- Offsety są w **tym samym układzie co overlaye** (`drawX + ts.fX + o.fX`, `:1088-1093`). Dla odlewni punkt wyjścia to okolice overlayu `(1.0, -2.0)` (`buildings/efoundry.cpp:10`). Dokładne wartości ustalamy wizualnie w `s30`, a przez jednostki kafla działają w każdym rozmiarze.
- Warunek pracy (`eParticleEmitters::working(b, intensity&)`):
  - `b->overlayEnabled()` (spójne z animacją oryginału),
  - jeśli `eEmployingBuilding`: `intensity = effectiveness()`, emisja tylko gdy `> 0`,
  - `eProcessingBuilding`: dodatkowo `rawCount() > 0`,
  - `eResourceCollectBuilding`: dodatkowo `rawCount() > 0` (nowy publiczny getter, patrz 2.3).
- Rodzaje cząsteczek (parametry startowe, do strojenia):

| Rodzaj | Życie | Ruch | Rozmiar (× `tileH`) | Blend |
|---|---|---|---|---|
| `smoke` | 2.5-4.5 s | `vv` 0.35-0.5 kafla/s, dryf z wiatrem, sway | 0.25 → 1.0 | BLEND, α 140 → 0 |
| `fireSmoke` | 3-5 s | szybciej w górę, ciemny | 0.4 → 1.4 | BLEND |
| `sparks` | 0.4-0.9 s | wyrzut `vv` 1.5-2.5, `g` 4, `vu` ±0.6 | 0.06 | ADD |
| `embers` | 1-2 s | wolno w górę, sway | 0.05 | ADD, migotanie alfy |
| `dust` | 0.8-1.5 s | przy ziemi, `vv` 0.1, rozchodzi się | 0.2 → 0.6 | BLEND, α 90 |
| `collapseDust` | 1.5-2.5 s | burst 20-40 szt., promieniście | 0.4 → 1.2 | BLEND |
| `steam` | 1.5-2.5 s | jasna, szybko zanika | 0.2 → 0.7 | BLEND, α 80 |
| `ruinSmoke` | 2-3.5 s | jak `smoke`, ciemniejszy; emisja przez ~6 s realnego czasu po zawaleniu, z malejącą częstością | 0.3 → 1.1 | BLEND |

- **Domy (`commonHouse`, `eliteHousing`) nie są w tabeli emiterów.** Dymią tylko przez ścieżki ogólne: `emitFire` (pożar dowolnego budynku) i zawalenie (`burstCollapse` + `ruinSmoke`).
- **Zawalenie z każdej przyczyny.** `eGameBoard` dostaje czysto wizualne powiadomienie:
  ```cpp
  using eCollapseVisualHandler = std::function<void(const SDL_Rect& tileRect, eBuildingType type)>;
  void setCollapseVisualHandler(const eCollapseVisualHandler& h);   // ustawia eGameWidget
  void notifyCollapseVisual(const SDL_Rect& r, eBuildingType t) const { if(mCollapseVisual) mCollapseVisual(r, t); }
  ```
  wołane na początku `eBuilding::collapse()` (`ebuilding.cpp:2428`), zanim budynek zostanie usunięty. Handler nie zmienia stanu gry, nie jest zapisywany i nie używa `eRand`. Obejmuje pożar, brak konserwacji, walkę i trzęsienie ziemi. Handler w widgecie zapamiętuje prostokąt w kolejce `mPendingCollapses`, a cząsteczki tworzy dopiero w `paintEvent` (po krokach logiki), tylko gdy prostokąt jest w widoku. Pomija typy bez ruin (drzewa, winorośl, stragany; ta sama lista co `noRuins`, `ebuilding.cpp:2441-2450`), żeby wycinka sadu nie wyglądała jak katastrofa.
- Wiatr: jedna globalna wartość `wind` w przestrzeni ekranu, wolno zmieniana (random walk co ~10 s, z RNG cząsteczek). Wspólna dla wszystkich dymów, więc kolumny dymu pochylają się w tę samą stronę.

### 3.9 Pogoda (czysto wizualna, bez zmian w zapisie)

Gra nie ma stanu pogody (2.6), więc proponowany mechanizm jest **deterministyczny z daty**, bez zapisu:

- `rainChance(month)`: listopad-luty 30%, marzec, kwiecień i październik 15%, maj-wrzesień 3% (klimat śródziemnomorski: deszcze zimą).
- Dla każdego „okna” 10 dni gry (`day/10`) decyzja = `hash(year, month, day/10) % 100 < chance`. Po wczytaniu zapisu pogoda jest ta sama, a nic nie trzeba zapisywać.
- Intensywność dochodzi do celu w czasie **rzeczywistym** (~5 s narastanie, ~8 s zanik), więc przy prędkości 100, gdy dni mijają szybko, deszcz nie miga, tylko płynnie się zmienia.
- **Śnieg** w trybie auto: w grudniu, styczniu i lutym część okien opadowych (np. 35%, z tego samego hasha) to śnieg zamiast deszczu. **Śnieg topnieje od razu**: każdy płatek ma losowy „poziom ziemi” w obrębie widoku i po jego osiągnięciu zanika w ~0.3 s. Nie ma pokrywy śnieżnej, zmiany terenu ani białych kafli. Do testów wymuszenie przez `EZEUS_WEATHER=rain|snow|off`.
- Pogoda wyłączona w edytorze mapy (`mEditorMode`) i gdy plansza nie ma daty (menu, mapa świata).
- Przy deszczu (decyzja: tak) lekkie przyciemnienie mapy, skalowane intensywnością; przy śniegu słabsze i jaśniejsze (np. (200, 210, 230) α ~15): `fillRect` α ~30 w kolorze (20, 30, 50) z `SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND)` i przywróceniem `NONE`.
- Krople: smugi `streak` pochylone zgodnie z wiatrem, ~1.2 ekranu/s. Śnieg: `flake` z sway, ~0.15 ekranu/s. Liczba proporcjonalna do pola widoku i intensywności, z limitem z 3.5.

Co wymagałoby zmian w zapisie (poza zakresem): pogoda wpływająca na grę (np. deszcz zmniejsza ryzyko pożaru, susza), pogoda zależna od scenariusza (klimat mapy w danych epizodu) albo zapamiętany losowy stan pogody. To byłoby nowe pole w `eGameBoard` z bumpem wersji zapisu w `egameboardread/write.cpp`.

### 3.10 Culling i wydajność

- **Emisja**: tylko z hooków w pętli rysowania, czyli dla kafli z `iterateOverVisibleTiles` (widok + margines). Budynki poza ekranem nic nie kosztują. Brak osobnej iteracji po `mCharacters` czy budynkach planszy.
- **Rysowanie**: tylko kubełki odwiedzonych kafli. Cząsteczki, których kafel zaczepienia wyjechał poza widok, nie są rysowane, tylko się starzeją.
- **Koszt**: `beginFrame` O(N); rysowanie N × (2 × `SDL_SetTexture*Mod` + `SDL_RenderCopyF`). Przy 1500 cząsteczkach na Apple Silicon (Metal, batching) spodziewane < 1 ms. **Budżet: ≤ 1.5 ms na klatkę przy gęstości normalnej** w widoku dużego miasta `s30` (przy 60 FPS klatka ma 16.7 ms).
- Jeśli pomiar przekroczy budżet: (1) faza opcjonalna z `SDL_RenderGeometry`: jedna siatka na kubełek albo warstwę, kolor per wierzchołek zamiast modów; (2) obniżenie limitów; (3) pomijanie cząsteczek o α < 8.
- **Pomiar**: overlay `EZEUS_SHOW_FPS=1` (`emainwindow.cpp:672-673, :818-831`) rozszerzyć o liczbę narysowanych cząsteczek (`particles N`) przez statyczny licznik w `eParticleSystem`.

### 3.11 Ustawienia

| Pole | Klucz w `settings.txt` | Domyślnie | Znaczenie |
|---|---|---|---|
| `bool fParticles` | `particles` | `true` | dym, iskry, kurz |
| `int fParticleDensity` | `particle_density` | `1` | 0 niska, 1 normalna, 2 wysoka (limity z 3.5, mnożnik emisji 0.5 / 1 / 1.6) |
| `bool fWeather` | `weather` | `true` | deszcz (i śnieg, jeśli wymuszony) |

- Odczyt jak `smooth_motion`: `settings.count(...)` + domyślna, `particle_density` przez `stoi` w try/catch i `std::clamp(0, 2)`.
- Menu: dwa checkboxy „Particles” i „Weather” w ramce ruchu (`widgets/esettingsmenu.cpp:253-292`, wzór `:260-278`), z `textOr("particles", "Particles")`, `textOr("weather", "Weather")`. Gęstość na start tylko w pliku (jak `fps_limit`). Opcjonalnie przycisk przełączający low/normal/high.
- `text/language.txt`: klucze `particles`, `weather` (i `particle_density`, jeśli będzie przycisk). Po zmianie skopiować do `<game>/eZeus/Text/language.txt`.
- Wyłączenie: `eGameWidget` czyta ustawienia co klatkę. Przy przejściu na `false` robi `mParticles.clear()` i nie woła żadnych hooków.

## 4. Plan implementacji (fazy)

Każda faza kończy się działającą grą i osobnym commitem. Przy `particles "false"` obraz jest identyczny z `main` od fazy 1.

### Faza 1: System + dym z odlewni (prototyp) (M)

1. **Nowe pliki** `effects/eparticlesystem.h/.cpp`, `effects/eparticletextures.h/.cpp`. Dopisać do `CMakeLists.txt` (`add_executable(eZeus ...)`, obok `eframeclock.cpp` `:722`) i `eZeus.pro` (`SOURCES` obok `eframeclock.cpp` `:365`, `HEADERS` obok `eframeclock.h` `:1063`).
2. `eParticleTextures`: atlas z 3.6 (na razie tylko `softDisc`), dwie tekstury BLEND/ADD, leniwe tworzenie z `SDL_Renderer*`.
3. `eParticleSystem`: pula, zegar, własny RNG, `beginFrame` (usuwanie martwych, kubełki, czyszczenie po zmianie kierunku), `emitBuilding` z **jedną** definicją na sztywno (`foundry`, `smoke`), `drawTile`, `clear`.
4. `widgets/egamewidget.h`: `#include "effects/eparticlesystem.h"`, pola `mParticles`, `mParticlesOn`. `setBoard` (`widgets/egamewidget.cpp:81`) → `mParticles.clear()`.
5. `widgets/egamewidgetpaint.cpp` (łącznie ~6 linii):
   - po `updateCamera` (`:436-438`): `mParticlesOn = ...; if(mParticlesOn) mParticles.beginFrame({...});`. Na razie na sztywno `true`, ustawienie w fazie 5,
   - w `buildingDrawer`, blok `if(last)` (`:1099`), na początku: `if(mParticlesOn) mParticles.emitBuilding(ub, drawX + ts.fX, drawY + ts.fY, rtx, rty);`,
   - w pętli kafli po `buildingDrawer(tile);` (`:2076`): `if(mParticlesOn) mParticles.drawTile(p, rtx, rty);`.
6. Warunek pracy odlewni: `overlayEnabled()` i `effectiveness() > 0`. Getter `rawCount()` w fazie 2.

**Kryterium**: dwie-trzy odlewnie z pracownikami dymią, bez pracowników nie. Dym poprawnie chowa się za budynkami z przodu w 4 kierunkach i 4 rozmiarach kafli. Pauza i prędkość 100 zachowują się wg 3.4. Overlay FPS bez zauważalnej zmiany.

### Faza 2: Tabela emiterów, iskry, pożary, sanktuaria (M)

1. `effects/eparticleemitters.h/.cpp`: tabela z 3.8 (bez domów), warunek `working()`, rodzaje `smoke`, `fireSmoke`, `sparks`, `embers`, `dust` (warsztaty), `steam` (tłocznia oliwy, winiarnia, mleczarnia). Do atlasu dochodzi `spark`.
2. `buildings/eresourcecollectbuilding.h`: publiczne `int rawCount() const` (jeśli dziś jest protected pod tą nazwą, przenieść deklarację do `public`). Bez zmian w `.cpp` i zapisie.
3. Hooki:
   - `drawFire` (`:755-767`) po `drawXY`: `if(mParticlesOn) mParticles.emitFire(frx + 1, fry, rtx, rty);`, gdzie `rtx, rty` pochodzą z `buildingDrawer`. Rate per kafel pożaru, żeby duże budynki nie dymiły nieproporcjonalnie (ogień jest rysowany dla każdego `tilesUnder()`),
   - ogień sanktuarium (`:1953-1966`) w bloku `if(f)`: `emitSanctuaryFire(rx + 0.5, ry - 0.5, rtx, rty)`.
4. Strojenie offsetów dla wszystkich typów z tabeli w `s30`, weryfikacja w `s15/s45/s60` i 4 kierunkach.

### Faza 3: Kurz od postaci i zawalenia (M)

1. `drawCharacters`: po korekcie wysokości, przed `c->getTexture` (`:1384`), tylko w wywołaniu z `crosswalk == false`: `if(mParticlesOn) mParticles.emitCharacter(c.get(), x, y, rtx, rty);`. W systemie:
   - tylko przy `fSimRunning`,
   - `isSoldier() && actionType() == walk` → `dust` z małą częstością (~1.5/s na żołnierza, w gęstości niskiej 0),
   - `fighting()` → `dust` ~3/s, potwory i bogowie większe,
   - `actionType() == build` → drobny pył ~1/s,
   - łodzie (`isBoat()`): nic (ewentualnie piana w przyszłości).
   Uwaga: `drawCharacters` jest wołane dla jednego kafla z kilku miejsc (`:2028-2072`, z `big` true/false). Postać przechodzi filtr `big != cbig` tylko raz, więc emisja nie dubluje się. Zweryfikować w testach.
2. Zawalenie z każdej przyczyny (3.8): `eGameBoard::setCollapseVisualHandler` / `notifyCollapseVisual` (`engine/egameboard.h/.cpp`), wywołanie na początku `eBuilding::collapse()` (`buildings/ebuilding.cpp:2428`). `eGameWidget` ustawia handler obok `setEventHandler` (`widgets/egamewidget.cpp:101`) i kolejkuje prostokąty w `mPendingCollapses`. W `paintEvent` po `beginFrame`: dla każdego prostokąta `drawXY` środka (z wysokością terenu) i `mParticles.burstCollapse(...)` (kurz) + zarejestrowanie krótkotrwałego źródła `ruinSmoke` na ~6 s. Kolejkę czyścić także przy wyłączonych cząsteczkach, w `setBoard` i gdy plansza się zmienia.
   Źródło `ruinSmoke` to wyjątek od zasady „bez stanu per emiter”: mała tablica (max 32) `{ax, ay, rtx, rty, kierunek, koniec}`, przy zmianie obrotu czyszczona razem z cząsteczkami.
3. Hook w `handleEvent` na `eEvent::collapse` jest wtedy zbędny (byłby podwójny).

### Faza 4: Pogoda (M)

1. `effects/eweather.h/.cpp` wg 3.9: deszcz i śnieg z daty, śnieg topniejący od razu, przyciemnienie. Atlas dostaje `streak` i `flake` (współdzielony z `eParticleTextures`).
2. `eGameWidget`: pole `eWeather mWeather`. Update raz na klatkę razem z `beginFrame` (`mBoard->date()`, `frameDtMs`). Rysowanie po `:2142` (przed `drawBuildText`): `if(weatherOn) mWeather.draw(p, width() - mGm->width(), height(), mDX, mDY);`. Wewnątrz `draw` współrzędne ekranowe liczone od `p.x() - mDX` (bez translacji kamery), z wrapem.
3. `EZEUS_WEATHER=rain|snow|off` do testów (odczyt raz, jak `EZEUS_SHOW_FPS`).

### Faza 5: Ustawienia, overlay, strojenie wydajności (S)

1. `esettings.h/.cpp`: `particles`, `particle_density`, `weather` (3.11).
2. `widgets/esettingsmenu.cpp`: checkboxy „Particles” i „Weather”. `text/language.txt`: nowe klucze.
3. `emainwindow.cpp`: w overlayu FPS dopisać `particles N` (statyczny licznik z `eParticleSystem`).
4. Pomiary z 3.10, wyniki do sekcji 8. W razie potrzeby limity albo faza 6.

### Faza 6 (opcjonalna): Batching przez `SDL_RenderGeometry` (S/M)

Tylko jeśli faza 5 pokaże > 1.5 ms. Zamiast `RenderCopyF` per cząsteczka: budowa wierzchołków (4 na cząsteczkę, kolor i alfa per wierzchołek) per kubełek albo per warstwa i jedno `SDL_RenderGeometry` na teksturę (BLEND/ADD).

### Faza 7 (opcjonalna): Ślady mocy bogów (S)

`drawMissiles` (`:1525-1559`), dla `eMissileType::god`: `emitMissile(m, x, y, rtx, rty)` → iskry ADD w kolorze zależnym od boga (na start jeden kolor).

## 5. Zmiany w plikach (podsumowanie)

| Plik | Zmiana |
|---|---|
| `effects/eparticlesystem.h/.cpp` (nowe) | pula, zegar, RNG, emisja, kubełki, rysowanie |
| `effects/eparticletextures.h/.cpp` (nowe) | proceduralny atlas, tekstury BLEND/ADD |
| `effects/eparticleemitters.h/.cpp` (nowe) | tabela emiterów, warunek pracy budynku |
| `effects/eweather.h/.cpp` (nowe) | pogoda z daty, warstwa ekranowa |
| `CMakeLists.txt`, `eZeus.pro` | nowe pliki (oba systemy budowania) |
| `widgets/egamewidget.h/.cpp` | pola `mParticles`, `mWeather`, `mParticlesOn`, `mPendingCollapses`; `clear()` w `setBoard`; ustawienie handlera zawaleń |
| `widgets/egamewidgetpaint.cpp` | ~8 jednolinijkowych hooków: `beginFrame`, `emitBuilding`, `emitFire`, `emitSanctuaryFire`, `emitCharacter`, `drawTile`, pogoda (i opcjonalnie `emitMissile`) |
| `engine/egameboard.h/.cpp` | `setCollapseVisualHandler`, `notifyCollapseVisual` (tylko wizualne, niezapisywane) |
| `buildings/ebuilding.cpp` | jedno wywołanie `notifyCollapseVisual` w `collapse()` |
| `buildings/eresourcecollectbuilding.h` | publiczny `rawCount() const` |
| `esettings.h/.cpp`, `widgets/esettingsmenu.cpp`, `text/language.txt` | ustawienia |
| `emainwindow.cpp` | licznik cząsteczek w overlayu FPS |

**Bez zmian**: `engine/egameboardread.cpp` / `egameboardwrite.cpp`, `fileIO/`, format zapisu, `eRand`, logika budynków, postaci i zdarzeń (powiadomienie o zawaleniu tylko informuje widget).

## 6. Ryzyka

| Ryzyko | Wpływ | Mitygacja |
|---|---|---|
| Koszt `SDL_RenderCopyF` × tysiące | spadek FPS na dużej mapie | limity, gęstość, pomiar w fazie 5, faza 6 (`RenderGeometry`) |
| Dym przycięty przez wysoki budynek dokładnie przed nim | drobny artefakt | akceptowalny (3.1); przełącznik debug wariantu A do porównania |
| Offsety kominów różne dla typów i nieintuicyjne | dym „obok” komina | strojenie w `s30` w jednostkach kafla, weryfikacja w 4 rozmiarach; offsety w układzie overlayów |
| `drawCharacters` wołane wielokrotnie dla kafla | podwójna emisja kurzu | emisja tylko przy `!crosswalk` i po filtrze `big`; test z jednym żołnierzem |
| Zmiana obrotu czyści cząsteczki | dym „znika” na chwilę | świadoma decyzja, odrasta w ~1 s |
| Przypadkowe użycie `eRand` lub zmiana stanu gry (np. `isOnFire()` jest nie-const) | regresja symulacji | własny RNG; w emiterach wyłącznie gettery bez efektów ubocznych; review grepem `eRand` w `effects/` |
| Mody alfa/kolor na współdzielonym atlasie gry | „wyblakłe” budynki | tylko własne tekstury, nigdy sprite'y gry |
| Pogoda zmienia się za szybko przy prędkości 100 | migotanie | intensywność w czasie rzeczywistym z rampą |
| Powiadomienie z `collapse()` wołane w trakcie symulacji (także przy max prędkości, 5 iteracji) | burst w złym miejscu albo koszt | handler tylko kolejkuje prostokąt; cząsteczki powstają w `paintEvent`; limit kolejki (np. 64) |
| Konflikty z upstreamem w `egamewidgetpaint.cpp` | trudny merge | tylko jednolinijkowe hooki; logika w `effects/`; commit per faza |
| `language.txt` w zainstalowanych danych bez nowych kluczy | puste etykiety | `textOr` z angielskim fallbackiem |

## 7. Testy (manualne; projekt nie ma testów automatycznych)

Budowa i uruchomienie wg `CLAUDE.md` („Build and test step”), z `EZEUS_SHOW_FPS=1`. Scenariusze w trybie płynnym **i** klasycznym (`smooth_motion "false"`).

**Regresja (cząsteczki wyłączone)**

- [ ] `particles "false"`, `weather "false"`: zrzut ekranu identyczny z `main` (to samo miasto, ten sam widok).
- [ ] Stare `settings.txt` bez nowych kluczy: cząsteczki i pogoda włączone, gęstość normalna.
- [ ] Zapis/odczyt: zgodność w obie strony z `main` (format niezmieniony).
- [ ] Tempo gry przy każdej z 6 prędkości jak na `main` (stoper + data w UI).

**Emisja**

- [ ] Odlewnia, mennica, rafineria, zbrojownia, pracownia rzeźb, wytwórnia rydwanów: dym (i iskry) tylko przy pracy; bez pracowników, przy `shutDown` i bez surowca brak dymu; blessed mocniej, cursed słabiej.
- [ ] Tartak, kamieniarz, warsztat czarnego marmuru: kurz przy pracy.
- [ ] Pożar małego i dużego budynku: dym + żar, proporcjonalnie do rozmiaru; po zgaszeniu emisja ustaje; ruiny w ogniu dymią.
- [ ] Zawalenie z każdej przyczyny (pożar, brak konserwacji, walka, trzęsienie ziemi): chmura kurzu i dym z gruzów przez kilka sekund; wycinka drzew i rozbiórka straganu bez efektu.
- [ ] Domy: brak dymu w normalnej pracy; dym przy pożarze i po zawaleniu.
- [ ] Tłocznia oliwy, winiarnia, mleczarnia: para tylko przy pracy.
- [ ] Ogień ukończonego sanktuarium: żar.
- [ ] Armia w marszu: kurz za oddziałem; walka: kurz; śmierć i zwłoki: brak kurzu.
- [ ] Budowa sanktuarium: drobny pył przy rzemieślnikach.

**Rysowanie i przesłanianie**

- [ ] Wszystkie 4 kierunki obrotu: dym wychodzi z tego samego miejsca sprite'a; po obrocie brak „pływających” resztek.
- [ ] Wszystkie rozmiary kafli `s15/s30/s45/s60` (te dostępne w ustawieniach): proporcje dymu i iskier względem budynku takie same; zmiana rozmiaru w trakcie nie gubi cząsteczek.
- [ ] Budynek przed dymiącym budynkiem zasłania podstawę kolumny dymu; postacie przechodzące przed budynkiem są nad dymem.
- [ ] Kurz żołnierza za budynkiem jest zasłonięty przez budynek.
- [ ] Teren z wysokościami: dym startuje z budynku na wzgórzu, nie z poziomu 0.
- [ ] Trzęsienie ziemi: cząsteczki trzęsą się razem z mapą (wspólny offset shake).
- [ ] Przewijanie (krawędź, strzałki, środkowy przycisk, minimapa, `panTo`): dym przyklejony do budynków, bez drgań subpikselowych.
- [ ] Widoki specjalne (`eViewMode`: woda, zagrożenia, podatki, ...): budynki ukryte w danym widoku nie emitują.

**Czas**

- [ ] Pauza: dym i ogień dalej lecą, kurz od postaci ustaje; po wznowieniu wraca.
- [ ] Otwarty dialog (info budynku, msgbox): jak pauza.
- [ ] Prędkości 2, 10, 25, 50, 100 i max: tempo dymu w czasie rzeczywistym takie samo.
- [ ] Tryb klasyczny: działa, ruch co 50 ms, brak przyspieszenia.
- [ ] Minimalizacja i alt-tab: brak wybuchu cząsteczek po powrocie.

**Pogoda**

- [ ] `EZEUS_WEATHER=rain` i `=snow`: warstwa nad mapą, pod panelem gry, menu armii i dialogami; nie przykrywa prawego panelu.
- [ ] Deszcz przesuwa się z mapą przy przewijaniu, bez widocznego „szwu” wrapu.
- [ ] Tryb auto: w miesiącach zimowych deszcz pojawia się częściej, w grudniu-lutym czasem śnieg; po wczytaniu zapisu stan pogody ten sam; przy prędkości 100 płynne przejścia.
- [ ] Śnieg topnieje od razu: płatki znikają w locie przy „ziemi”, teren i budynki się nie zmieniają.
- [ ] Przyciemnienie przy deszczu subtelne, narasta i zanika z intensywnością; UI nie jest przyciemniane.
- [ ] Podgląd budowy (sylwetka, wymiary, koszt) czytelny w deszczu.
- [ ] Edytor mapy: brak pogody; cząsteczki budynków działają; zmiana kierunku i rozmiaru kafla w edytorze.
- [ ] Fullscreen z dynamiczną szerokością (21:9): deszcz na całej szerokości mapy.

**Wydajność**

- [ ] Duże miasto, `s30` i `s60`, gęstość normalna i wysoka: czas klatki z overlayu vs `particles "false"` (sekcja 8).
- [ ] Wielki pożar i bitwa jednocześnie: limit puli działa, FPS stabilny.

## 8. Kryteria akceptacji

1. Przy `particles "false"` i `weather "false"` obraz i zachowanie są identyczne jak na `main`.
2. Format zapisu niezmieniony, stare zapisy się wczytują, tempo gry bez zmian. W `effects/` nie ma żadnego wywołania `eRand`.
3. Dym, iskry i kurz poprawnie przesłaniane przez obiekty z przodu we wszystkich 4 kierunkach i rozmiarach kafli.
4. Koszt cząsteczek przy gęstości normalnej ≤ 1.5 ms na klatkę w widoku dużego miasta `s30` na referencyjnym Macu z Apple Silicon (60 FPS utrzymane).
5. Działa w trybie płynnym i klasycznym, w pauzie zgodnie z 3.4.
6. Oba systemy budowania (CMake i qmake) kompilują projekt.

Wyniki pomiarów (do uzupełnienia w fazie 5):

| Scenariusz | ms klatki (wył.) | ms klatki (wł., normalna) | ms klatki (wł., wysoka) | Cząsteczek |
|---|---|---|---|---|
| duże miasto, `s30` | | | | |
| duże miasto, `s60` | | | | |
| pożar + bitwa | | | | |
| deszcz, pełny ekran | | | | |

## 9. Kolejność commitów (propozycja)

1. `Add particle system with smoke from foundries` (faza 1).
2. `Add building emitters, sparks and fire smoke` (faza 2, z getterem `rawCount()`).
3. `Add dust from characters and smoke/dust on building collapse` (faza 3, z powiadomieniem w `eBuilding::collapse()`).
4. `Add visual-only weather: rain and melting snow` (faza 4).
5. `Add particle and weather settings, show particle count in FPS overlay` (faza 5).
6. (opcjonalnie) `Batch particle rendering with SDL_RenderGeometry` (faza 6).
7. (opcjonalnie) `Add god missile trails` (faza 7).

## 10. Stan implementacji

Zaimplementowane fazy 1–5 i 7 (bez commitów). Nie zrobione: faza 6 (`SDL_RenderGeometry`, tylko jeśli pomiary przekroczą budżet), przycisk gęstości w menu (gęstość tylko w `settings.txt`, jak `fps_limit`). Nie wykonane: strojenie wizualne i pomiary z sekcji 8 (wymagają ręcznych testów w grze).

Zrobione:

- `effects/eparticletextures.*`: proceduralny atlas 128×64 (`softDisc`, `spark`, `streak`, `flake`), dwie tekstury SDL (BLEND i ADD), skalowanie liniowe.
- `effects/eparticlesystem.*`: pula z limitem zależnym od gęstości (800/2000/4000), własny `std::minstd_rand`, ruch analityczny, kubełki per obrócony kafel (`mHead` + lista), dwa przebiegi rysowania (BLEND, potem ADD), globalny wiatr, czyszczenie po zmianie kierunku lub rozmiaru planszy, źródła dymu z gruzów (max 32, 10 s), licznik rysowanych cząsteczek dla overlayu FPS.
- `effects/eparticleemitters.*`: tabela emiterów (odlewnia, mennica, rafineria, zbrojownia, pracownia rzeźb, wytwórnia rydwanów, stocznia trier, tartak, kamieniarz, warsztat czarnego marmuru, tłocznia oliwy, winiarnia, mleczarnia), warunek pracy: `overlayEnabled()`, `effectiveness()`, `rawCount() > 0`. Domy nie są w tabeli.
- `effects/eweather.*`: deszcz i śnieg z daty, śnieg topnieje od razu (zanik 0.3 s w miejscu „lądowania”), przyciemnienie (deszcz) / lekka mgiełka (śnieg), rampy intensywności w czasie rzeczywistym, krople przesuwają się z kamerą, `EZEUS_WEATHER=rain|snow|off`.
- `widgets/egamewidgeteffects.cpp` (nowy): `beginEffectsFrame()`, `clearEffects()`, `particlesCollapse()`, `drawWeather()`.
- `widgets/egamewidgetpaint.cpp`: 9 jednolinijkowych hooków (`beginEffectsFrame`, `emitFire`, `emitBuilding`, `emitCharacter`, `emitGodMissile`, `emitSanctuaryFire`, `drawTile`, `drawWeather`).
- `widgets/etilepainter.*`: `textureRect()`, czyli prostokąt, który zajmie `drawTexture` (te same reguły wyrównania co `ePainter`).
- Zawalenie: `eGameBoard::setCollapseVisualHandler` / `notifyCollapseVisual`, wołane w `eBuilding::collapse()` dla typów z ruinami. Widget kolejkuje prostokąty (max 64), a efekt tworzy w `paintEvent`, tylko gdy budynek jest widoczny (`tileVisible`).
- `eResourceCollectBuilding::rawCount()` publiczne.
- Ustawienia `particles`, `particle_density`, `weather` (odczyt z domyślnymi wartościami dla starych plików), checkboxy „Particles” i „Weather” w ramce ruchu, teksty w `text/language.txt`.
- Overlay `EZEUS_SHOW_FPS=1` pokazuje maksymalną liczbę cząsteczek (z kroplami pogody) na klatkę w ostatniej sekundzie.
- Oba systemy budowania: `CMakeLists.txt` i `eZeus.pro`.

Odstępstwa od planu:

- **Jednostki**: cząsteczki trzymane są w „jednostkach ekranowych” (piksele mapy / `tileH`) zamiast we współrzędnych tp z `u` w szerokościach kafla. Ruch w poziomie i w pionie ma tę samą skalę, a przeliczenie na piksele to jedno mnożenie. Nadal nie zależy od rozmiaru kafla, a po obrocie mapy cząsteczki są czyszczone.
- **Punkty emisji**: zamiast offsetów w układzie overlayów są to ułamki prostokąta głównego sprite'a budynku (`eEmitterDef::fX/fY`). To samo miejsce sprite'a działa w każdym kierunku i rozmiarze kafla, bez znajomości offsetów tekstur. Wartości są szacunkowe i wymagają strojenia na żywo (`effects/eparticleemitters.cpp`).
- **Ogień**: `drawFire` bywa wołane dla tego samego kafla kilka razy na klatkę (płaskie budynki), więc emisja jest deduplikowana zbiorem kafli w klatce.
- **Pogoda**: krople liczone krokowo w przestrzeni ekranu (z przesunięciem o ruch kamery i wrapem), a nie analitycznie. Każda kropla ma losowy „poziom ziemi”, na którym znika (deszcz) albo topnieje (śnieg).
- **Pożar i zawalenie mocniejsze niż w planie** (po pierwszym teście): dym z pożaru 8/s na kafel, większy i ciemniejszy (do ~3 `tileH`, α ~200); chmura zawalenia 30 + 18×rozmiar cząsteczek; dym z gruzów przez 10 s, wygasa wolniej. Limity puli podniesione do 800/2000/4000.
- **Pauza**: emisja od postaci jest wstrzymana, gdy `mPaused || mLocked || mMsgBox || mInfoWidget` (warunek z `logicStep` bez liczby dzieci).

## 11. Decyzje użytkownika

| # | Pytanie | Decyzja | Gdzie w planie |
|---|---|---|---|
| 1 | Styl dymu | **nowoczesny** (miękki, półprzezroczysty) | 1, 3.6, 3.8 |
| 2 | Pogoda losowa czy z daty | **z daty**, bez zapisu | 3.9 |
| 3 | Śnieg | **tak, ale topnieje od razu** (bez pokrywy) | 3.9, faza 4 |
| 4 | Pauza | obojętne, zostaje propozycja: dym leci dalej, kurz postaci stoi | 3.4 |
| 5 | Domy | **bez kominów**; dym tylko przy pożarze i po zawaleniu (każda przyczyna) | 3.8, faza 3 |
| 6 | Para z tłoczni, winiarni, mleczarni | **tak** | 2.3, 3.8, faza 2 |
| 7 | Przyciemnienie w deszczu | **tak** (subtelne) | 3.9 |

Pozostaje do ustalenia w trakcie implementacji: dokładne offsety emiterów, kolory i częstości (strojenie wizualne w fazach 1-2) oraz procent śniegu w miesiącach zimowych.
