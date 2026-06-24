#include "core/AsciiEngine.h"
#include <iostream>
#include "core/ConfigManager.h"
#include "strategies/StrategiesFactory.h"
#include "strategies/EdgeDetections/BaseEdgeDetectionStrategy.h"
#include "strategies/ImageUtilits.h"
#include <opencv2/core/utils/logger.hpp>
#include <cmath>

// --- OS dependent libraries  ---
#ifdef _WIN32
#include <windows.h>
#include <conio.h>
#else
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
#endif

void AsciiEngine::enableRawMode()
{
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD dwMode = 0;
    GetConsoleMode(hOut, &dwMode);
    SetConsoleMode(hOut, dwMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
    struct termios term;
    tcgetattr(STDIN_FILENO, &term);
    term.c_lflag &= ~(ICANON | ECHO);
    term.c_cc[VMIN] = 0;
    term.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &term);
#endif
}

void AsciiEngine::disableRawMode()
{
#ifndef _WIN32
    struct termios term;
    tcgetattr(STDIN_FILENO, &term);
    term.c_lflag |= (ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &term);
#endif
}

bool AsciiEngine::setupEngineConfigs()
{
    auto strategy = ConfigManager::getValFromSettings("render_strategy");
    this->setStrategy(strategy);

    if (auto edgeStrategy = dynamic_cast<BaseEdgeDetectionStrategy *>(m_currentStrategy.get()))
    {
        std::string savedChar = ConfigManager::getValFromSettings("fill_char");
        char fill = savedChar.empty() ? ' ' : savedChar[0];
        edgeStrategy->setFillChar(fill);
    }

    m_menuStartIndex = 0;
    m_selectedPropertyIndex = 0;
    double origWidth = m_cap.get(cv::CAP_PROP_FRAME_WIDTH);
    double origHeight = m_cap.get(cv::CAP_PROP_FRAME_HEIGHT);

    if (origWidth <= 0 || origHeight <= 0)
    {
        origWidth = 640;
        origHeight = 480;
    }

    m_aspectRatio = origWidth / origHeight;
    m_width = 0;

    updateTerminalSize();
    return true;
}

bool AsciiEngine::init(const std::string &videoPath)
{
    m_isLiveStream = false;
    m_cap.open(videoPath);
    if (!m_cap.isOpened())
    {
        std::cerr << "[ERROR] Could not open video file: [" << videoPath << "]" << std::endl;
        return false;
    }
    return setupEngineConfigs();
}

bool AsciiEngine::init()
{
    m_isLiveStream = true;

    // --- Načtení indexu kamery z nastavení ---
    std::string camStr = ConfigManager::getValFromSettings("camera_index");
    int camIndex = 0; // Výchozí pojistka
    if (!camStr.empty())
    {
        try
        {
            camIndex = std::stoi(camStr);
        }
        catch (...)
        {
        } // Ochrana kdyby tam někdo napsal písmena
    }

// --- multiplatform opening of webcam ---
#ifdef _WIN32
    m_cap.open(camIndex, cv::CAP_MSMF);
#else
    m_cap.open(camIndex, cv::CAP_V4L2);
#endif
    // ---------------------------------------------

    if (!m_cap.isOpened())
    {
        std::cerr << "[ERROR] Could not open webcam. Check connection." << std::endl;
        return false;
    }
    // --- setting webcam properties ---
    m_cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));
    m_cap.set(cv::CAP_PROP_FRAME_WIDTH, 640);
    m_cap.set(cv::CAP_PROP_FRAME_HEIGHT, 480);
    m_cap.set(cv::CAP_PROP_FPS, 30);
    m_cap.set(cv::CAP_PROP_BUFFERSIZE, 1);

    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    return setupEngineConfigs();
}

void AsciiEngine::updateTerminalSize()
{
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi);
    int termW = csbi.srWindow.Right - csbi.srWindow.Left;
    int termH = csbi.srWindow.Bottom - csbi.srWindow.Top;
#else
    struct winsize w;
    ioctl(STDOUT_FILENO, TIOCGWINSZ, &w);
    int termW = w.ws_col - 1;
    int termH = w.ws_row - 1;
#endif

    int newWidth = termW;
    int newHeight = static_cast<int>((newWidth / m_aspectRatio) * 0.5);

    if (newHeight > termH)
    {
        newHeight = termH;
        newWidth = static_cast<int>((newHeight / 0.5) * m_aspectRatio);
    }

    // Ulož šířku terminálu a vypočítej sidebar
    m_terminalWidth = termW;
    int newSidebar = std::max(0, termW - newWidth - 1); // -1 pro separator

    if (newWidth != m_width || newHeight != m_height || newSidebar != m_sidebarW)
    {
        m_width = newWidth;
        m_height = newHeight;
        m_sidebarW = newSidebar;
        m_frameBuffer.assign(m_width * m_height, {' ', {0, 0, 0}, {0, 0, 0}});
        std::cout << "\x1b[2J" << std::flush;
    }
}

void AsciiEngine::frameProducerTask()
{
    while (this->m_isRunning)
    {
        cv::Mat tmp;
        m_cap.read(tmp);
        if (tmp.empty())
        {
            if (m_isLiveStream)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            else
            {
                m_isRunning = false;
                m_frameReady.notify_one();
                break;
            }
        }
        std::unique_lock<std::mutex> uniqueLock(m_queueMutex);
        m_queueNotFull.wait(uniqueLock, [&]
                            { return m_frames.size() < MAX_QUEUE_SIZE || !m_isRunning; });
        m_frames.push(tmp);
        uniqueLock.unlock();
        m_frameReady.notify_one();
    }
}

void AsciiEngine::play()
{
    enableRawMode();
    m_isRunning = true;

    m_audioEngine.init();
    m_guitarInput.init();

    m_videoProcessingThread = std::thread(&AsciiEngine::frameProducerTask, this);
    std::cout << "\x1b[2J\x1b[?25l";

    while (m_isRunning)
    {
        updateTerminalSize();
        cv::Mat frame = fetchFrameFromQueue();

        if (frame.empty())
        {
            if (!m_isRunning)
                break;
            checkUserInput();
            continue;
        }
        // --- 1. ZÍSKÁNÍ DAT Z KYTARY ---
        float gLevel = m_guitarInput.getLevel();
        float gPeak = m_guitarInput.getPeak();

        float fxThreshold = 1.0f;
        if (m_currentStrategy)
        {
            fxThreshold = m_currentStrategy->getProperty("Guitar FX Threshold");
        }

        // --- 2. RAW FOLLOWER (Kopíruje fyzickou strunu 1:1) ---
        float rawOverdrive = (fxThreshold < 0.99f && gLevel > fxThreshold) ? (gLevel - fxThreshold) : 0.0f;
        float rawPeak = (fxThreshold < 0.99f && gPeak > fxThreshold) ? (gPeak - fxThreshold) : 0.0f;

        static float s_fxIntensity = 0.0f;
        static float s_peakIntensity = 0.0f;

        // Změkčíme to jen malinko (0.7f), ať obraz nekmitá v rámci jedné setiny vteřiny
        s_fxIntensity += (rawOverdrive - s_fxIntensity) * 0.7f;
        s_peakIntensity += (rawPeak - s_peakIntensity) * 0.7f;

        // Pokud je overdrive pod prahem, TVRDÝ RESET (žádné doznívání)
        if (rawOverdrive < 0.01f)
            s_fxIntensity = 0.0f;

        // --- 3. OPEN CV ZEMĚTŘESENÍ (Tvrdý glitch) ---
        if (s_fxIntensity > 0.01f)
        {
            int shakeAmt = static_cast<int>(s_fxIntensity * 60.0f);
            if (shakeAmt > 0)
            {
                // Vráceno k surovému chaosu (žádné sínusoidy)
                int offsetX = (rand() % (shakeAmt * 2 + 1)) - shakeAmt;
                int offsetY = (rand() % (shakeAmt * 2 + 1)) - shakeAmt;

                cv::Mat translationMatrix = (cv::Mat_<double>(2, 3) << 1, 0, offsetX, 0, 1, offsetY);
                cv::warpAffine(frame, frame, translationMatrix, frame.size(), cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar(0, 0, 0));
            }
        }

        processFrameToBuffer(frame);

        // --- 4. APLIKACE GLITCHŮ ---
        applyGuitarFX(s_fxIntensity, s_peakIntensity);

        renderBuffer();

        // ====================================================================
        // 3-ZÓNOVÁ MOTION DELTA A ANALÝZA POHYBU
        // ====================================================================
        int motionTop = 0, motionMid = 0, motionBot = 0;
        int totalMotion = 0;
        long long motionYSum = 0;
        int minX = m_width, maxX = 0;

        if (!m_prevFrameBuffer.empty() && m_prevFrameBuffer.size() == m_frameBuffer.size())
        {
            for (int y = 0; y < m_height; ++y)
            {
                for (int x = 0; x < m_width; ++x)
                {
                    int i = y * m_width + x;
                    if (m_frameBuffer[i].symbol != m_prevFrameBuffer[i].symbol)
                    {
                        totalMotion++;
                        motionYSum += y; // Sčítáme pozice pohybu pro výšku tónu

                        if (x < minX)
                            minX = x;
                        if (x > maxX)
                            maxX = x;

                        // ROZKOUSKOVÁNÍ OBRAZU NA TŘETINY
                        if (y < m_height / 3)
                        {
                            motionTop++;
                        }
                        else if (y < (m_height * 2) / 3)
                        {
                            motionMid++;
                        }
                        else
                        {
                            motionBot++;
                        }
                    }
                }
            }
        }
        m_prevFrameBuffer = m_frameBuffer;

        // ====================================================================
        // PŘEVOD NA ZVUKOVÉ PARAMETRY (MNOHEM AGRESIVNĚJŠÍ)
        // ====================================================================

        // 1. DYNAMICKÝ TÓN: Místo celého obrazu ho určuje TĚŽIŠTĚ POHYBU.
        // Kopneš nohou = hluboký tón. Mávneš rukou nahoře = vysoký tón.
        static float s_lastPitchRatio = 0.5f;
        float pitchRatio = s_lastPitchRatio;
        if (totalMotion > 10)
        {
            float avgMotionY = (float)motionYSum / totalMotion;
            pitchRatio = 1.0f - (avgMotionY / m_height);
            s_lastPitchRatio = pitchRatio; // Pamatuje si tón, když se zastavíš
        }

        // 2. HLASITOSTI ZÓN: Pouhých 25 změněných znaků v zóně probudí daný nástroj na maximum!
        float volHigh = std::min(1.0f, (float)motionTop / 25.0f);
        float volMid = std::min(1.0f, (float)motionMid / 35.0f);
        float volLow = std::min(1.0f, (float)motionBot / 25.0f);

        // 3. STEREO A FILTRY
        float rawMotion = std::min(1.0f, static_cast<float>(totalMotion) / 60.0f);
        m_smoothedMotion += (rawMotion - m_smoothedMotion) * 0.25f;

        float personWidth = (maxX > minX) ? static_cast<float>(maxX - minX) / m_width : 0.0f;
        float stereoWidth = std::clamp((personWidth - 0.2f) / 0.6f, 0.0f, 1.0f);

        // Odeslání všech 6 dynamických parametrů!
        m_audioEngine.updateTheremin(pitchRatio, volHigh, volMid, volLow, m_smoothedMotion, stereoWidth);

        renderHUD();
        syncFramerate();
        checkUserInput();
    }

    disableRawMode();
    if (m_videoProcessingThread.joinable())
    {
        m_videoProcessingThread.join();
    }

    std::unique_lock<std::mutex> lock(m_queueMutex);
    while (!m_frames.empty())
    {
        m_frames.pop();
    }
    lock.unlock();

    std::cout << "\x1b[?25h";
}

void AsciiEngine::renderHUD()
{
    if (m_activeProperties.empty() || !m_currentStrategy)
        return;

    std::cout << "\x1b[2K";

    if (m_selectedPropertyIndex < m_menuStartIndex)
    {
        m_menuStartIndex = m_selectedPropertyIndex;
    }

    int totalWidthToCursor = 0;
    for (int i = m_menuStartIndex; i <= m_selectedPropertyIndex; ++i)
    {
        std::string plainText = m_activeProperties[i].toString();
        totalWidthToCursor += plainText.length();

        if (totalWidthToCursor > m_width)
        {
            m_menuStartIndex++;
            i = m_menuStartIndex - 1;
            totalWidthToCursor = 0;
        }
    }

    int visibleChars = 0;
    for (size_t i = m_menuStartIndex; i < m_activeProperties.size(); ++i)
    {
        std::string plainText = m_activeProperties[i].toString();
        int propLength = plainText.length();

        if (visibleChars + propLength > m_width)
            break;

        visibleChars += propLength;
        if (i == static_cast<size_t>(m_selectedPropertyIndex))
        {
            std::cout << "\x1b[7m" << plainText << "\x1b[0m";
        }
        else
        {
            std::cout << plainText;
        }
    }
    std::cout << std::flush;
}

cv::Mat AsciiEngine::fetchFrameFromQueue()
{
    cv::Mat frame;
    std::unique_lock<std::mutex> uniqueLock(m_queueMutex);

    bool gotFrame = m_frameReady.wait_for(uniqueLock, std::chrono::milliseconds(50), [&]
                                          { return !m_frames.empty() || !m_isRunning; });

    if (!gotFrame || (!m_isRunning && m_frames.empty()))
        return cv::Mat();

    frame = m_frames.front();
    m_frames.pop();
    uniqueLock.unlock();
    m_queueNotFull.notify_one();

    return frame;
}

void AsciiEngine::setStrategy(std::string newStrategy)
{
    m_currentStrategy = std::move(StrategiesFactory::createStrategy(newStrategy));
    m_activeProperties = m_currentStrategy->getProperties();
}

void AsciiEngine::processFrameToBuffer(const cv::Mat &frame)
{
    if (m_currentStrategy)
    {
        m_currentStrategy->render(frame, m_frameBuffer, m_width, m_height);
    }
}

std::vector<std::string> AsciiEngine::buildOscilloscope() const
{
    std::vector<std::string> lines(m_height, "");
    if (m_sidebarW <= 3 || m_height < 3)
        return std::vector<std::string>(m_height, std::string(m_sidebarW, ' '));

    int panelW = m_sidebarW - 2;
    const int center = m_height / 2;

    // ── 1. Načti vzorky z GuitarInput ──────────────────────────────────
    std::vector<float> samples(panelW, 0.0f);
    m_guitarInput.getSamples(samples.data(), panelW);

    // ── 2. Auto-Gain Control ────────────────────────────────────────────
    float maxAmp = 0.001f;
    for (float s : samples)
        maxAmp = std::max(maxAmp, std::abs(s));
    const float gain = std::min(8.0f, 0.85f / maxAmp);

    // ── 3. Vypočítej Y pozici vlnové funkce pro každý sloupec ──────────
    std::vector<int> waveY(panelW);
    for (int x = 0; x < panelW; ++x)
    {
        float amp = std::clamp(samples[x] * gain, -1.0f, 1.0f);
        waveY[x] = center - static_cast<int>(amp * (center - 1));
        waveY[x] = std::clamp(waveY[x], 0, m_height - 1);
    }



    static float scrollOffset = 0.0f;
    scrollOffset += 0.15f;

    // Barvy propustné pro červené brýle
    std::vector<std::string> passColors = {
        "\x1b[38;2;255;50;150m",  // Růžová
        "\x1b[38;2;255;255;50m",  // Žlutá
        "\x1b[38;2;255;100;255m", // Magenta
        "\x1b[38;2;255;255;255m"  // Bílá
    };

    // Barvy blokované (zčernají)
    std::vector<std::string> blockColors = {
        "\x1b[38;2;0;255;150m", // Zelenomodrá
        "\x1b[38;2;0;200;255m", // Světle modrá
        "\x1b[38;2;0;255;0m"    // Čistá zelená
    };

    // Zde jsem nechal bílou, aby tvůj osciloskop nezmizel přes brýle
    // Pokud ho chceš mít "stealth" a aby s brýlemi zmizel, změň na čistě zelenou!
    std::string OSC_COLOR = "\x1b[38;2;255;255;255m";
    std::string RESET_COLOR = "\x1b[0m";

    // ── 5. Vykreslovací smyčka ──────────────────────────────────────────
    for (int y = 0; y < m_height; ++y)
    {
        std::string lineOutput = RESET_COLOR + "| "; // Dělící čára

        int virtualY = y + static_cast<int>(scrollOffset);
        std::string currentLineText = "";
        int startX = -1;

        if (virtualY % 4 == 0)
        {
            int lineIndex = (virtualY / 4) % bookLines.size();
            currentLineText = bookLines[lineIndex];

            int maxPos = panelW - currentLineText.length();
            if (maxPos > 0)
            {
                startX = (lineIndex * 37) % maxPos;
            }
            else
            {
                startX = 0;
            }
        }

        for (int x = 0; x < panelW; ++x)
        {
            // --- A) JE TADY TVŮJ LIVE OSCILOSKOP NEBO JEHO AURA? ---
            bool isOscilloscope = false;
            bool isHaloSpace = false; // Nová proměnná pro mezeru kolem vlny

            int lo = std::min(center, waveY[x]);
            int hi = std::max(center, waveY[x]);
            int barRange = hi - lo;

            // Zkontrolujeme o 1 pixel širší zónu nahoře i dole (lo - 1 až hi + 1)
            if (y >= lo - 1 && y <= hi + 1)
            {

                // Pokud jsme přesně na okraji (nad nebo pod vlnou), je to prázdný Space
                if (y == lo - 1 || y == hi + 1)
                {
                    isHaloSpace = true;
                    lineOutput += " "; // Vložíme čistou mezeru
                }
                // Jinak jsme přímo uvnitř vlny
                else
                {
                    isOscilloscope = true;
                    int dist = std::abs(y - center);
                    char c = '.';

                    if (y == waveY[x])
                    {
                        c = '#';
                    }
                    else if (barRange > 0)
                    {
                        float ratio = (float)dist / barRange;
                        if (ratio < 0.3f)
                            c = '.';
                        else if (ratio < 0.6f)
                            c = ':';
                        else
                            c = '|';
                    }

                    if (barRange == 0 && y == center)
                    {
                        c = '-';
                    }

                    lineOutput += OSC_COLOR + c;
                }
            }

            // --- B) JINAK KRESLÍME KAMUFLÁŽ A TEXTY ---
            // (Vykreslí se jen tam, kde není vlna ani její ochranná mezera)
            if (!isOscilloscope && !isHaloSpace)
            {
                if (startX != -1 && x >= startX && x < startX + (int)currentLineText.length() && currentLineText[x - startX] != ' ')
                {
                    lineOutput += passColors[rand() % passColors.size()];
                    lineOutput += currentLineText[x - startX];
                }
                else
                {
                    char randomNoiseChar = 'A' + (rand() % 26);

                    if (rand() % 100 < 15)
                    {
                        lineOutput += passColors[rand() % passColors.size()];
                    }
                    else
                    {
                        lineOutput += blockColors[rand() % blockColors.size()];
                    }

                    lineOutput += randomNoiseChar;
                }
            }
        }

        lineOutput += RESET_COLOR;
        lines[y] = lineOutput;
    }

    return lines;
}

void AsciiEngine::renderBuffer()
{
    bool useColor = m_currentStrategy->getProperty("Use Color") > 0.5f;
    bool use8Bit = m_currentStrategy->getProperty("8-bit Colors") > 0.5f;
    int tolerance = static_cast<int>(m_currentStrategy->getProperty("Color Tolerance"));

    // ── Oscilloscope sidebar ─────────────────────────────────────────────
    // Postavíme ho PŘED hlavní smyčkou (jednou na frame).
    // buildOscilloscope() trvá < 1 ms, výkon neovlivní.
    std::vector<std::string> sidebar;
    if (m_sidebarW > 3)
    {
        sidebar = buildOscilloscope();
    }

    // ── Frame string ─────────────────────────────────────────────────────
    std::string frameOutput;
    frameOutput.reserve((m_width + m_sidebarW + 20) * m_height * 5);

    cv::Vec3b lastColor = cv::Vec3b(255, 255, 255);
    uchar last8BitIndex = 255;

    for (int y = 0; y < m_height; ++y)
    {
        for (int x = 0; x < m_width; ++x)
        {
            ImageUtils::Pixel p = m_frameBuffer[y * m_width + x];

            if (useColor)
            {
                if (use8Bit)
                {
                    uchar cur8 = ImageUtils::get8BitAnsiIndex(p.fgColor);
                    if (cur8 != last8BitIndex)
                    {
                        frameOutput += ImageUtils::get8BitAnsiCode(cur8);
                        last8BitIndex = cur8;
                    }
                }
                else
                {
                    if (ImageUtils::isColorDifferent(lastColor, p.fgColor, tolerance))
                    {
                        frameOutput += ImageUtils::getAnsiFgColor(p.fgColor);
                        lastColor = p.fgColor;
                    }
                }
            }
            frameOutput += p.symbol;
        }

        // ── Připoj oscilloscope řádek ────────────────────────────────────
        // sidebar[y] obsahuje '\x1b[32m' na začátku a '\x1b[0m' na konci,
        // takže se automaticky resetuje barva po každém řádku oscilloscope.
        if (!sidebar.empty() && y < static_cast<int>(sidebar.size()))
        {
            frameOutput += sidebar[y];
            // Po \x1b[0m z oscilloscope musíme obnovit video barvu:
            if (useColor)
                lastColor = cv::Vec3b(255, 255, 255); // vynutí re-emit
        }

        if (y < m_height - 1)
            frameOutput += "\n";
    }

    if (useColor)
        frameOutput += "\x1b[0m";
    frameOutput += "\n";
    std::cout << "\x1b[H" << frameOutput << std::flush;
}

void AsciiEngine::syncFramerate()
{
    // this will be implemented in the future to sync with the video's original framerate
    std::this_thread::sleep_for(std::chrono::milliseconds(33));
}
void AsciiEngine::applyGuitarFX(float fxIntensity, float peakIntensity)
{
    if (fxIntensity < 0.01f && peakIntensity < 0.01f)
        return;

    bool useColor = false;
    if (m_currentStrategy)
    {
        useColor = m_currentStrategy->getProperty("Use Color") > 0.5f;
    }

    // Proměnné pro generování tlustých "rozbitých pruhů" (Block Tearing)
    int currentGlitchBlockSize = 0;
    int currentGlitchOffset = 0;

    for (int y = 0; y < m_height; ++y)
    {
        // 1. DIGITAL BLOCK TEARING (Místo vlnění se trhají celé bloky znaků)
        if (currentGlitchBlockSize <= 0)
        {
            // Šance na vznik nového utrženého bloku
            if ((rand() % 100) < (fxIntensity * 80.0f))
            {
                // Tloušťka bloku, který ustřelí do strany (1 až 6 řádků)
                currentGlitchBlockSize = rand() % 6 + 1;
                // Vzdálenost ustřelení (velmi chaotické)
                currentGlitchOffset = (rand() % static_cast<int>(fxIntensity * 80.0f + 2)) - static_cast<int>(fxIntensity * 40.0f + 1);
            }
            else
            {
                currentGlitchBlockSize = 1; // Další řádek bude normální
                currentGlitchOffset = 0;
            }
        }
        currentGlitchBlockSize--;

        int rowShift = currentGlitchOffset;

        // Fyzický posun znaků
        if (rowShift != 0)
        {
            std::vector<ImageUtils::Pixel> tempRow(m_width);
            for (int x = 0; x < m_width; ++x)
            {
                int sourceX = std::clamp(x + rowShift, 0, m_width - 1);
                tempRow[x] = m_frameBuffer[y * m_width + sourceX];
            }
            for (int x = 0; x < m_width; ++x)
            {
                m_frameBuffer[y * m_width + x] = tempRow[x];
            }
        }

        // 2. COLOR MOSH A HARD NOISE
        for (int x = 0; x < m_width; ++x)
        {
            ImageUtils::Pixel &p = m_frameBuffer[y * m_width + x];

            if (useColor && fxIntensity > 0.05f)
            {
                // Přepálení na toxické barvy - zasahuje častěji konkrétní kanály (vypadá to víc jako broken codec)
                if ((rand() % 100) < (fxIntensity * 30.0f))
                {
                    p.fgColor[1] = 255 - p.fgColor[1]; // Exploze zelené a purpurové
                }
            }

            // Ostrý rozpad - přidán symbol '█' (plný blok) pro drastičtější glitch
            if ((peakIntensity > 0.1f || fxIntensity > 0.3f) && (rand() % 100) < ((peakIntensity + fxIntensity) * 40.0f))
            {
                const char noiseChars[] = {'#', '@', '█', 'X', '?', '/', '\\', '*'};
                p.symbol = noiseChars[rand() % 8];
            }
        }
    }
}
void AsciiEngine::checkUserInput()
{
    char c = 0;
    bool hasInput = false;

// --- MULTIPLATFORM ---
#ifdef _WIN32
    if (_kbhit())
    {
        c = _getch();
        hasInput = true;
    }
#else
    if (read(STDIN_FILENO, &c, 1) == 1)
    {
        hasInput = true;
    }
#endif

    if (hasInput)
    {
        if (c == 'q' || c == 'Q')
        {
            m_isRunning = false;
            m_frameReady.notify_one();
            m_queueNotFull.notify_one();
            return;
        }

        switch (c)
        {
        case 'a':
            if (m_selectedPropertyIndex > 0)
                m_selectedPropertyIndex--;
            break;
        case 'd':
            if (!m_activeProperties.empty() && m_selectedPropertyIndex < static_cast<int>(m_activeProperties.size()) - 1)
                m_selectedPropertyIndex++;
            break;
        case 'w':
        case 's':
            if (m_activeProperties.empty())
                break;

            Property prop = m_activeProperties[m_selectedPropertyIndex];
            prop.ShiftedValue(c == 'w');
            m_currentStrategy->setProperty(prop);
            m_activeProperties = m_currentStrategy->getProperties();

            if (m_activeProperties.empty())
            {
                m_selectedPropertyIndex = 0;
            }
            else if (m_selectedPropertyIndex >= static_cast<int>(m_activeProperties.size()))
            {
                m_selectedPropertyIndex = m_activeProperties.size() - 1;
            }
            break;
        }
    }
}