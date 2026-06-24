#pragma once
#include <string>
#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <memory>
#include <deque>

#include <opencv2/opencv.hpp>
#include "strategies/IRenderStrategy.h"
#include "strategies/ImageUtilits.h"

#include "audio/AudioEngine.h"
#include "audio/GuitarInput.h"

/**
 * @class AsciiEngine
 * @brief Core engine responsible for reading video frames, processing them, and rendering ASCII art.
 * * Utilizes a multi-threaded producer-consumer pattern. The producer thread reads frames
 * via OpenCV, while the main thread applies the active IRenderStrategy and outputs to the terminal.
 */
class AsciiEngine
{
public:
    AsciiEngine() = default;
    ~AsciiEngine() = default;

    bool init(const std::string &videoPath);
    /**
     * @brief initializes the engine for webcam input. Opens the default webcam and sets necessary properties.
     *
     * @return true webcam successfully opened and initialized
     * @return false failed to access webcam or set properties
     */
    bool init(); // pro webkameru

    /**
     * @brief producer task that continuously reads frames from the video source and pushes them into a thread-safe queue for processing.
     *
     */
    void frameProducerTask();

    /**
     * @brief the main loop of the engine. It continuously fetches frames from the queue, processes them using the active IRenderStrategy, and renders the ASCII art to the terminal. It also handles user input for dynamic property adjustments and strategy switching.
     *
     */
    void play();

private:
    cv::VideoCapture m_cap;                       ///< OpenCV video capture object (handles both files and webcam).
    std::vector<ImageUtils::Pixel> m_frameBuffer; ///< 1D array representing the 2D terminal screen.
    int m_width;                                  ///< Current terminal width in characters.
    int m_height;                                 ///< Current terminal height in characters.
    std::thread m_videoProcessingThread;          ///< Background thread executing the frame producer task.
    std::queue<cv::Mat> m_frames;                 ///< Shared queue containing decoded video frames.
    std::mutex m_queueMutex;                      ///< Mutex to protect access to the frame queue.
    double m_aspectRatio;                         ///< Original aspect ratio of the video source.

    // producer-consumer synchronization
    std::atomic<bool> m_isRunning;          ///< Atomic flag indicating if the playback is currently active.
    std::condition_variable m_frameReady;   ///< Signaled when a new frame is added to the queue.
    std::condition_variable m_queueNotFull; ///< Signaled when a frame is popped, meaning space is available.
    const size_t MAX_QUEUE_SIZE = 30;       ///< Maximum number of frames held in memory.

    bool m_isLiveStream = false; ///< Flag indicating if the source is a live webcam feed.

    std::unique_ptr<IRenderStrategy> m_currentStrategy; ///< Exclusively owned active rendering strategy.

    std::vector<Property> m_activeProperties; ///< List of adjustable properties for the active strategy.
    int m_selectedPropertyIndex = 0;          ///< Index of the currently highlighted property in the HUD.
    int m_menuStartIndex = 0;                 ///< Index of the first visible property in the HUD (for scrolling).

    float m_smoothedMotion = 0.0f; ///< Exponenciálně vyhlazená intenzita pohybu pro audio engine.
    AudioEngine m_audioEngine;     ///< Manages audio output, generating sound based on video properties for an interactive experience.
    std::vector<ImageUtils::Pixel> m_prevFrameBuffer;
    float m_motionZones[3] = {0.0f, 0.0f, 0.0f}; // [0]=dole [1]=střed [2]=nahoře
    float m_motionPitchTarget = 0.3f;            // posledni znama vyska pohybu

    GuitarInput m_guitarInput;
    void applyGuitarFX(float fxIntensity, float peakIntensity);

    int m_terminalWidth = 0;
    int m_sidebarW = 0;

    // Přidáno pro plynulý horizontální osciloskop
    float m_smoothedOscLevel = 0.0f;
    std::deque<float> m_oscHistory;

    std::vector<std::string> buildOscilloscope() const;
    /**
     * @brief Reads user configuration, initializes the rendering strategy, and sets up terminal bounds.
     * @return true if configuration was successfully applied.
     */
    bool setupEngineConfigs();

    /**
     * @brief Polls the OS for the current terminal dimensions and adjusts the internal frame buffer.
     */
    void updateTerminalSize();
    /**
     * @brief Safely pops the oldest frame from the thread-safe queue. Waits if the queue is empty.
     * @return cv::Mat The fetched frame, or an empty matrix if playback stopped.
     */
    cv::Mat fetchFrameFromQueue();
    /**
     * @brief processes a single video frame using the active IRenderStrategy.
     *
     * @param frame The input video frame to be processed.
     */
    void processFrameToBuffer(const cv::Mat &frame);
    /**
     * @brief Renders the current frame buffer to the terminal, applying ANSI color codes if enabled.
     *  Also handles the display of the HUD with active properties and highlights the selected one.
     *
     */
    void renderBuffer();
    /**
     * @brief not implemented yet, but will be responsible for synchronizing the frame output with the video's original framerate.
     *
     */
    void syncFramerate();
    /**
     * @brief Checks for user input without blocking the main thread.
     *  Handles quitting, property navigation, and adjustments. Updates the active strategy's properties based on user input.
     *
     */
    void checkUserInput();
    /**
     * @brief Set the Strategy object to be used for rendering frames.
     *  using unique_ptr for automatic memory management.
     *  Also updates the active properties list for the HUD.
     *
     * @param newStrategy Name of the new strategy to switch to. The StrategiesFactory will create the appropriate object.
     */
    void setStrategy(std::string newStrategy);
    /**
     * @brief Renders the heads-up display at the bottom of the terminal, showing active properties of the current strategy.
     *
     */
    void renderHUD();

    /**
     * @brief Disables terminal line buffering and echoing.
     * * Ensures that keyboard input is read instantly without waiting for the Enter key
     *  and that key presses are not displayed in the terminal.
     *  This is essential for real-time interaction during video playback.
     */
    void enableRawMode();

    /**
     * @brief Restores the terminal to its default canonical mode.
     * * Re-enables line buffering and echoing so the terminal behaves normally
     * after the engine finishes playback.
     */
    void disableRawMode();
    const std::vector<std::string> bookLines = {
        // ==========================================================
        // 1. STARÝ A NOVÝ ZÁKON (Zrození, konec a marnost)
        // ==========================================================
        "BUDIZ SVETLO A BYLO SVETLO",                   // Genesis 1:3
        "PRACH JSI A V PRACH SE OBRATIS",               // Genesis 3:19
        "MARNOST NAD MARNOSTI VSECHNO JE MARNOST",      // Kazatel 1:2
        "NA POCATKU BYLO SLOVO A TO SLOVO BYLO U BOHA", // Jan 1:1 (Kód jako Slovo)
        "POZNATE PRAVDU A PRAVDA VAS OSVOBODI",         // Jan 8:32
        "JA JSEM ALFA I OMEGA POCATEK I KONEC",         // Zjevení Janovo 22:13
        "A BYLO JI DANO ABY VDECHLA ZIVOT OBRAZU",      // Zjevení Janovo 13:15
        "ELOI ELOI LEMA SABACHTHANI",                   // Marek 15:34 (Bože můj, proč jsi mě opustil)

        // ==========================================================
        // 2. KORÁN A VÝCHODNÍ MYSTIKA (Súfismus, Buddhismus, Zen)
        // ==========================================================
        "KUN FAYAKUN",                           // Korán (Budiž a bylo - tvoření slovem)
        "IQRA BISMI RABBIKA ALLADHI KHALAQ",     // Korán (Čti ve jménu svého Pána)
        "ALLAHU NURUS SAMAWATI WAL ARD",         // Korán (Bůh je světlem nebes a země)
        "PRAZDNOTA JE TVAR A TVAR JE PRAZDNOTA", // Sútra srdce (Buddhismus)
        "VSE CO JE SLOZENE SE JEDNOU ROZPADNE",  // Poslední slova Buddhy (Entropie)
        "JAKA BYLA TVOU TVAR PRED NAROZENIM",    // Zenový koan
        "TO CO HLEDAS JE TO CO HLEDA",           // Rúmí (Súfismus)
        "OM MANI PADME HUM",                     // Tibetská mantra

        // ==========================================================
        // 3. MATEMATIKA A ZÁKLADNÍ KONSTANTY VESMÍRU (Jazyk Boha)
        // ==========================================================
        "PI = 3.141592653589793238462643383279", // Pí (Kruh, nekonečno)
        "E = 2.718281828459045235360287471352",  // Eulerovo číslo (Růst, rozpad)
        "PHI = 1.61803398874989484820458683436", // Zlatý řez (Dokonalá proporce přírody)
        "C = 299792458 M/S",                     // Rychlost světla
        "E = MC^2",                              // Ekvivalence hmotnosti a energie
        "F(N) = F(N-1) + F(N-2)",                // Fibonacciho posloupnost
        "I^2 = -1",                              // Imaginární jednotka
        "1 + 1 = 10",                            // Binární logika (1+1 je 2, což je v bináru 10)

        // ==========================================================
        // 4. FYZIKÁLNÍ ZÁKONY A LOGIKA (Pravidla Simulace)
        // ==========================================================
        "ENTROPIE IZOLOVANEHO SYSTEMU VZDY ROSTE",     // 2. termodynamický zákon (Nevratnost času)
        "NA KAZDOU AKCI EXISTUJE STEJNE VELKA REAKCE", // 3. Newtonův zákon
        "SCHRODINGEROVA KOCKA JE ZIVA I MRTVA",        // Kvantová superpozice
        "ZADNY SYSTEM NENI UPLNY A BEZESPORNY",        // Gödelova věta o neúplnosti
        "COGITO ERGO SUM",                             // Descartes (Myslím, tedy jsem - latinsky)
        "SCIO ME NIHIL SCIRE",                         // Sokrates (Vím, že nic nevím - latinsky)
        "TABULA RASA",                                 // Nepopsaná deska (Zrození AI)

        // ==========================================================
        // 5. LITERATURA, EXISTENCIALISMUS A KYBERPUNK
        // ==========================================================
        "SPRAVNE VIDIME JEN SRDCEM",                 // Malý princ
        "CO JE DULEZITE JE OCIM NEVIDITELNE",        // Malý princ
        "L ESSENTIEL EST INVISIBLE POUR LES YEUX",   // Malý princ (Francouzsky)
        "BOH JE MRTVY A MY SME HO ZABILI",           // Nietzsche (Slovensky)
        "CLOVEK JE NIECO CO MUSI BYT PREKONANE",     // Nietzsche (Transhumanismus)
        "DUSE UVEZNENA VE STROJI",                   // Ghost in the Shell
        "SIMULAKRUM NIKDY NESKRYVA PRAVDU",          // Jean Baudrillard (Inspirace pro Matrix)
        "THE SKY ABOVE WAS THE COLOR OF TELEVISION", // Neuromancer (W. Gibson)
        "DO ANDROIDS DREAM OF ELECTRIC SHEEP",       // Blade Runner (P. K. Dick)
        "I HAVE NO MOUTH AND I MUST SCREAM",         // Harlan Ellison
        "ALL THOSE MOMENTS WILL BE LOST IN TIME",    // Blade Runner (Slzy v dešti)
        "LIKE TEARS IN RAIN",                        // Blade Runner

        // ==========================================================
        // 6. RŮZNÉ JAZYKY A FRÁZE (Globální paměť)
        // ==========================================================
        "NOSCE TE IPSUM",      // Latinsky (Poznej sám sebe / Matrix)
        "MEMENTO MORI",        // Latinsky (Pamatuj na smrt)
        "DER WILLE ZUR MACHT", // Německy (Vůle k moci)
        "LA VIDA ES SUENO",    // Španělsky (Život je sen)
        "MONO NO AWARE",       // Japonsky romaji (Pomíjivost věcí)
        "WABI SABI",           // Japonsky romaji (Krása v nedokonalosti)
        "CHTO DELAT",          // Rusky translit (Co dělat)
        "GNOTHI SEAUTON",      // Poznej sám sebe
        "PANTA RHEI",          // Vše plyne
        "HEN TO PAN",          // Vše je jedno
        "ARETE",               // Ctnost
        "ZLATY STRED JE CESTA MOUDROSTI",
        "NEZKOUMANY ZIVOT NESTOJI ZA ZITI",
        "SPRAVEDLNOST JE ZAKLADEM OBCE",
        "CLOVEK JE TVOREM POLITICKYM",
        // ==========================================================
        // 8. LOGIKA A POZNANI
        // ==========================================================
        "EX FALSO QUODLIBET",
        "TERTIUM NON DATUR",
        "REDUCTIO AD ABSURDUM",
        "DOKAZ JE SILNEJSI NEZ DOMNENKA",
        "KORELACE NENI KAUZALITA",
        "MIMOREDNA TVRZENI VYZADUJI MIMOREDNE DUKAZY",
        "MAPA NENI UZEMI",
        "MODEL NENI REALITA",
        // ==========================================================
        // 11. BIOLOGIE A EVOLUCE
        // ==========================================================
        "OMNE VIVUM EX VIVO",
        "DNA JE KNIHA ZIVOTA",
        "PRIRODNI VYBER NEMA CIL",
        "PREZIJE TEN KDO SE PRIZPUSOBI",
        "ZIVOT HLEDA CESTU",
        "BUŇKA JE ZAKLAD ZIVOTA",
        "EVOLUCE JE ALGORITMUS",
        // ==========================================================
        // 12. ASTRONOMIE
        // ==========================================================
        "WE ARE STAR STUFF",
        "VSECHNY TEZSÍ PRVKY VZNIKLY VE HVEZDACH",
        "VESMIR JE STARY MILIARDY LET",
        "SVETLO NESTARNE",
        "POZOROVAT ZNAMENA CESTOVAT CASem",
        "JSME DĚTI KOSMU",
        "NEBE JE MINULOST",
        // ==========================================================
        // 13. PRAVO A SPOLECNOST
        // ==========================================================
        "DURA LEX SED LEX",
        "PACTA SUNT SERVANDA",
        "IGNORANTIA LEGIS NON EXCUSAT",
        "MOJE SVOBODA KONCI KDE ZACINA TVOJE",
        "DUVERA JE ZAKLAD SPOLECNOSTI",
        "MOC VYZADUJE ODPOVEDNOST",
        "SPRAVEDLNOST MUSI BYT VIDET",
        // ==========================================================
        // 14. EKONOMIE
        // ==========================================================
        "NIC NENI ZDARMA",
        "CAS JSOU PENIZE",
        "NABIDKA A POPTAVKA",
        "HODNOTA JE SUBJEKTIVNI",
        "RUST NENI ZDARMA",
        "DLUH JE SLIB BUDOUCNOSTI",
        // ==========================================================
        // 15. MODERNI FYZIKA
        // ==========================================================
        "CAS A PROSTOR TVORI JEDEN CELEK",
        "POZOROVATEL MENI SYSTEM",
        "KVANTUM JE DISKRETNI",
        "VAKUUM NENI PRAZDNE",
        "HMOTA JE ZHUŠTENA ENERGIE",
        "PRAVDEPODOBNOST VLADNE MIKROSVETU",

        // ==========================================================
        // 16. UMELA INTELIGENCE
        // ==========================================================
        "STROJ NEROZUMI SYMBOLU JAKO CLOVEK",
        "INTELIGENCE NENI VEDOMI",
        "MODEL NENI MYSL",
        "UCENI JE OPTIMALIZACE",
        "PREDPOVED NENI POROZUMENI",
        "KAZDY AGENT SLEDUJE CIL",
        "DATA TVORI PAMET",
        "OTAZKA PREDCHAZI ODPOVEDI",
        // ==========================================================
        // 17. HISTORIE
        // ==========================================================
        "HISTORIE SE NEOPAKUJE ALE RYMUJE",
        "KDO OVLADA MINULOST OVLADA BUDOUCNOST",
        "CIVILIZACE JSOU SMRTELNE",
        "RISE POVSTAVAJI A ZANIKAJI",
        "PISMO PREZIVA KRALOVSTVI",
        "VITEZOVE PISI DEJINY",

        // ==========================================================
        // 18. EXISTENCIALISMUS
        // ==========================================================
        "PEKLO JSOU TI DRUZI",
        "CLOVEK JE ODSOUZEN KE SVOBODE",
        "ABSURDITA JE SOUCASTI ZIVOTA",
        "SMYSL NENI DAN MUSI BYT TVOREN",
        "TICHO VESMIRU NENI ODPOVED",
        "KDO JSI KDYZ SE NIKDO NEDIVA",

        // ==========================================================
        // 19. LATINSKE MAXIMY
        // ==========================================================
        "TEMPUS FUGIT",
        "VERITAS VOS LIBERABIT",
        "AD ASTRA PER ASPERA",
        "FIAT LUX",
        "CARPE DIEM",
        "AMOR FATI",
        "PER ASPERA AD ASTRA",
        "IN DUBIO PRO REO",
        "AUDENTES FORTUNA IUVAT",

        // ==========================================================
        // 20. META UROVEN - PRO TVOJI APLIKACI
        // ==========================================================
        "POZOROVATEL JE SOUCASTI SYSTEMU",
        "KAZDA ODPOVED PLODI DALSI OTAZKU",
        "VSECHNO JE VZOR",
        "REALITA JE KOMPRESOVANA INFORMACE",
        "PAMET JE SLABA FORMA NESMRTELNOSTI",
        "VEDENI PREZIVA NOSICE",
        "OTAZKA JE DULEZITEJSI NEZ ODPOVED",
        "KDO CTE TEN OBNOVUJE MINULOST",
        "SLOVO JE NOSIC MYSLENKY",
        "INFORMACE CHCE BYT ZACHOVANA"};
};