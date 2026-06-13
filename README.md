# terminálový přehrávač ASCII videa

Reálně-časový konvertor videa (i webkamery) do ASCII artu přímo v terminálu.
Podporuje více vykreslovacích algoritmů, ANSI true color / 8-bit barvy
a všechny parametry jdou měnit za běhu klávesnicí.

---

## Co to dělá

Načte video soubor (`.mp4`, `.mov`, `.avi`) nebo živý stream z webkamery,
každý snímek převede na mřížku ASCII znaků a vykreslí do terminálu.
Uživatel si může živě přepínat algoritmy a ladit jejich parametry
(práh hran, velikost kernelu, citlivost, …) bez restartu.

---

## Funkcionalita

Základ tvoří několik návrhových vzorů:

**Strategy** – každý vizuální efekt (`PerceptualGrayscale`, `Canny`, `Comic`, …)
implementuje jedno rozhraní `IRenderStrategy`. Engine nikdy neví, jakou strategii
zrovna používá, takže přidání nového efektu je jen nová třída, nic víc.

**Template Method** – u edge detection algoritmů řeší bázová třída těžkou práci
(Gaussovo rozmazání, Sobel gradienty, NMS, Hystereze) a potomci implementují
jen `determinePixelChar()` – tedy co konkrétně nakreslit.

**Factory** – `StrategiesFactory` vytváří instance strategií podle jména,
zbytek kódu nemusí includovat jejich hlavičky.

**Producer-Consumer** – jedno vlákno na pozadí dekóduje snímky do fronty (`std::queue<cv::Mat>`),
hlavní vlákno je vykresluje. Synchronizace přes `std::mutex` + dvě `std::condition_variable`.

---

## Zajímavé problémy

**WSL2 a přístup k webkameře** – Vývoj probíhal primárně ve WSL2 (Linux), kde vše běželo naprosto hladce. Problém nastal při přístupu k hardwaru – i přes použití utility `usbipd` pro předání webkamery z Windows do Ubuntu se sice kamera fyzicky aktivovala, ale Linux ji korektně neviděl. Celý projekt jsem proto musel refaktorovat, aby nativně běžel i na Windows (MSVC), protože to je můj hlavní OS. Paradoxně se ale ukázalo, že Windows Terminal je pro masivní výpis ASCII znaků hůře optimalizovaný než linuxové terminály a video v něm neběží tak plynule.

### WSL2 + webkamera

Webkamera přes WSL2 nefunguje out-of-the-box – výchozí kernel neobsahuje ovladač `uvcvideo`.
Potřeba: `usbipd` (pro propíchnutí USB do WSL) + vlastní zkompilovaný WSL kernel s povolenou
UVC podporou. Video soubory fungují bez jakýchkoli úprav.

**Schodovitost u šikmých hran (*staircase effect*)** – po Non-Maximum Suppression se z čar
stávaly "schody" v mřížce. Fixnuté přes *Forgiving Search*: lambda funkce při hledání
sousedů nekontroluje jen přesný pixel, ale celou oblast 3×3 kolem něj,
a dokáže tak navázat čáru i přes jednopixelový skok.

**Ghosting v terminálu** – při změně velikosti okna zůstávaly znaky z předchozího snímku.
Vyřešeno přepsáním celého bufferu najednou (`\x1b[H` + jeden velký `string`) místo
po znaku, a vymazáním při resize (`\x1b[2J`).

**Indexování bufferu po přidání barev** – buffer byl původně `std::string`
(kde `'\n'` byl součástí bufferu), po změně na `std::vector<Pixel>` se rozlítaly indexy
`y*(width+1)+x` vs. `y*width+x`. Hodina debuggingu vizuálně rozsypaného obrazu.

---

## Co by šlo udělat lépe

**Celková optimalizace a detekce objektů** – Vykreslování a zpracování by šlo lépe optimalizovat pro plynulejší chod. Obrovským posunem by byla implementace pokročilých algoritmů (např. pomocí neuronových sítí), které by rozpoznaly hlavní objekt scény a do ASCII vykreslovaly pouze ten, zatímco rušivé pozadí by se ignorovalo.

**Synchronizace FPS** – Zatím je řešena fixně přes `sleep(33ms)`. Správně by to mělo číst
`CAP_PROP_FPS` ze zdroje a dynamicky kompenzovat zpoždění fronty.


---

## Ovládání aplikace

V grafickém rozhraní (FTXUI) se naviguje **šipkami (Nahoru / Dolů)** a potvrzuje klávesou **Enter**.

**Položky v Settings menu:**
* **Video / Webcam:** Umožňuje vybrat video soubor přes průzkumník, nebo zapnout živý přenos z webkamery.
* **Target FPS:** Nastavení cílové snímkové frekvence přehrávání. (*Zatim neimplementováno*)
* **Fill Character:** Znak (např. mezera ` ` nebo tečka `.`), kterým se vyplní prázdné místo kolem detekovaných hran (Canny, Sobel).
* **Strategy:** Výchozí renderovací algoritmus (stupně šedi, detekce hran).
* **Save settings:** Trvale uloží konfiguraci do souboru `settings.conf`.

**Ovládání za přehrávání videa:**

| Klávesa | Akce |
|---------|------|
| `A` / `D` | přepínání mezi parametry v HUDu |
| `W` / `S` | zvýšení / snížení hodnoty parametru (projeví se okamžitě) |
| `Q` | ukončení |

---

## Kompilace

### Linux (Ubuntu / Debian)

```bash
# Závislosti
sudo apt-get install build-essential cmake libopencv-dev

# Build
mkdir build && cd build
cmake ..
cmake --build . --config Release

# Spuštění
./ASCII-PLAYER
```

FTXUI se stáhne a zkompiluje automaticky přes CMake FetchContent, není potřeba nic instalovat.

---

### Windows

**Požadavky:**
- [Visual Studio 2022](https://visualstudio.microsoft.com/) s komponentou **Desktop development with C++**
- [vcpkg](https://github.com/microsoft/vcpkg) (správce balíčků)
- [CMake](https://cmake.org/download/) (přidat do PATH při instalaci)

**Instalace závislostí přes vcpkg** (spusťte ve složce kde máte vcpkg):

```
vcpkg install opencv4:x64-windows ftxui:x64-windows
```

**Build** (nahraďte cestu k vcpkg svojí skutečnou cestou):

```
mkdir build
cd build
cmake .. -DCMAKE_TOOLCHAIN_FILE="C:/cesta/k/vcpkg/scripts/buildsystems/vcpkg.cmake"
cmake --build . --config Release
```

**Spuštění** (nutně ve Windows Terminalu, ne v klasickém CMD – kvůli ANSI barvám):

```
Release\ASCII-PLAYER.exe
```
