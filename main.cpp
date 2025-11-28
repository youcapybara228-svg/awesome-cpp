#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <map>
#include <chrono>
#include <thread>
#include <cmath>
#include <functional>
#include <algorithm>
#include <random>
#include <sstream>
#include <cctype>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

/**
 * =============================================================
 *  Ultra-detailed single-file console driving sandbox
 * -------------------------------------------------------------
 *  - Implements multilingual UI (Russian / English)
 *  - Two visual themes for menus and HUDs (Classic / Glass-like)
 *  - Three drivable locations with distinct surface friction
 *  - Real-time vehicle dynamics using semi-physical equations
 *  - ASCII rendering of world and car orientation
 *  - Stable non-blocking input loop based on POSIX termios
 *  - Rich comments explaining every subsystem step-by-step
 *
 *  The goal of this program is not raw performance but maximum
 *  readability and pedagogical value. Every section is split into
 *  logically self-contained blocks so the reader can easily follow
 *  the flow from bootstrapping, through menus, to the simulation.
 * =============================================================
 */

// Utility helpers for math constants and conversions
namespace util {
    constexpr double PI = 3.14159265358979323846;

    inline double deg2rad(double deg) { return deg * PI / 180.0; }
    inline double rad2deg(double rad) { return rad * 180.0 / PI; }

    // Clamp helper to constrain values within [min,max]
    template <typename T>
    T clamp(T v, T lo, T hi) {
        return std::max(lo, std::min(hi, v));
    }
}

/**
 * A simple RAII wrapper that switches the terminal into raw (non-canonical)
 * mode to allow reading single key presses without waiting for newline.
 * It also disables echo, providing a responsive real-time input experience.
 */
class ScopedTermiosRaw {
public:
    ScopedTermiosRaw() {
        tcgetattr(STDIN_FILENO, &old_);
        struct termios raw = old_;
        raw.c_lflag &= ~(ICANON | ECHO);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    }
    ~ScopedTermiosRaw() {
        tcsetattr(STDIN_FILENO, TCSANOW, &old_);
    }
private:
    struct termios old_{};
};

// Small helper to poll keyboard without blocking the main loop.
bool keyAvailable() {
    fd_set set;
    struct timeval tv;
    FD_ZERO(&set);
    FD_SET(STDIN_FILENO, &set);
    tv.tv_sec = 0;
    tv.tv_usec = 0;
    return select(STDIN_FILENO + 1, &set, nullptr, nullptr, &tv) > 0;
}

// Fetch a single character if available; otherwise return '\0'.
char readKeyNonBlocking() {
    if (!keyAvailable()) return '\0';
    char c;
    ssize_t n = read(STDIN_FILENO, &c, 1);
    if (n <= 0) return '\0';
    return c;
}

/**
 * Localization system. The program exposes every string through this
 * structure so that changing languages dynamically becomes trivial.
 */
struct Localization {
    enum class Language { EN, RU };

    // Table of translated labels. We keep keys explicit for clarity.
    struct Strings {
        std::string title;
        std::string startGame;
        std::string chooseLang;
        std::string chooseTheme;
        std::string exit;
        std::string selectLocation;
        std::string locationCity;
        std::string locationPort;
        std::string locationMountain;
        std::string themeClassic;
        std::string themeGlass;
        std::string promptContinue;
        std::string controls;
        std::string hudSpeed;
        std::string hudAccel;
        std::string hudBrake;
        std::string hudHandbrake;
        std::string hudSteer;
        std::string hudDrift;
        std::string hudSurface;
        std::string hudTheme;
        std::string hudLanguage;
        std::string hudInfo;
        std::string hudMass;
        std::string hudDrag;
        std::string hudFriction;
        std::string hudSlip;
        std::string menuHint;
    };

    Localization() { setLanguage(Language::EN); }

    void setLanguage(Language lang) {
        language = lang;
        if (lang == Language::EN) {
            strings = {
                "Console Driving Sandbox",
                "Start game",
                "Choose language",
                "Choose UI design",
                "Exit",
                "Choose location",
                "City",
                "Port",
                "Mountain pass",
                "Classic UI",
                "Glass UI",
                "Press any key to continue...",
                "Controls: [W] Gas  [S] Brake  [A/D] Steer  [Space] Handbrake  [Q] Quit",
                "Speed",
                "Acceleration",
                "Brake",
                "Handbrake",
                "Steer",
                "Drift angle",
                "Surface",
                "Theme",
                "Language",
                "Info",
                "Mass",
                "Aero drag",
                "Friction",
                "Slip ratio",
                "Use arrows (1-4) or letters to choose"
            };
        } else {
            strings = {
                "Консольный гоночный симулятор",
                "Начать игру",
                "Выбор языка",
                "Выбор дизайна интерфейса",
                "Выход",
                "Выбор локации",
                "Город",
                "Порт",
                "Горный серпантин",
                "Классический UI",
                "Жидкое стекло",
                "Нажмите любую клавишу, чтобы продолжить...",
                "Управление: [W] Газ  [S] Тормоз  [A/D] Поворот  [Пробел] Ручник  [Q] Выход",
                "Скорость",
                "Ускорение",
                "Тормоз",
                "Ручник",
                "Поворот",
                "Угол дрифта",
                "Покрытие",
                "Тема",
                "Язык",
                "Инфо",
                "Масса",
                "Аэродин. сопротивление",
                "Коэф. трения",
                "Коэф. проскальзывания",
                "Используйте стрелки (1-4) или буквы для выбора"
            };
        }
    }

    Language language;
    Strings strings;
};

/**
 * Theme structure describing ASCII decorations used for borders and panels.
 * Classic mode uses plain characters while Glass mode overlays gradient-like
 * layers via repeated shading symbols to evoke translucency in text.
 */
struct Theme {
    enum class Type { CLASSIC, GLASS };
    Type type{Type::CLASSIC};

    // Palette of characters for borders and highlights.
    struct Palette {
        char horizontal;
        char vertical;
        char corner;
        char fill;
        char accent;
        std::string header;
    } palette;

    void setType(Type t) {
        type = t;
        if (t == Type::CLASSIC) {
            palette = {'-', '|', '+', ' ', '*', "[CLASSIC]"};
        } else {
            palette = {'~', ':', '#', '.', 'o', "[GLASS]"};
        }
    }
};

/**
 * Vehicle physics model. It captures translational and rotational dynamics,
 * simulating acceleration, braking, friction losses, aerodynamic drag, and
 * drift behavior caused by lateral slip angles. The model is intentionally
 * simplified yet realistic enough for educational purposes.
 */
struct VehiclePhysics {
    // Tunable parameters grouped for clarity
    double mass = 1200.0;               // kg
    double engineForce = 8000.0;        // N at full throttle
    double brakeForce = 9000.0;         // N for wheel brakes
    double handbrakeForce = 12000.0;    // N for rear-only braking inducing drift
    double rollingResistance = 12.0;    // N per m/s
    double dragCoefficient = 0.32;      // dimensionless aerodynamic drag coefficient
    double frontalArea = 2.2;           // m^2
    double airDensity = 1.225;          // kg/m^3 at sea level
    double wheelBase = 2.6;             // meters between axles
    double maxSteerAngle = util::deg2rad(28.0);

    // State variables updated each frame
    double speed = 0.0;                 // m/s
    double heading = 0.0;               // rad
    double positionX = 0.0;             // meters
    double positionY = 0.0;             // meters
    double yawRate = 0.0;               // rad/s
    double slipAngle = 0.0;             // rad

    // Control inputs normalized to [-1,1] where applicable
    double throttleInput = 0.0;         // 0..1
    double brakeInput = 0.0;            // 0..1
    double handbrakeInput = 0.0;        // 0..1
    double steerInput = 0.0;            // -1..1

    // Surface properties affect grip and slip
    double frictionCoefficient = 1.0;   // baseline road grip

    /**
     * Update physics using a semi-implicit Euler integrator. This function
     * applies forces, computes accelerations, and integrates speed, position,
     * and heading. Drift is simulated via a slipAngle computed from yaw rate
     * and lateral velocity component.
     */
    void step(double dt) {
        // Longitudinal forces: engine minus braking minus resistances
        double traction = throttleInput * engineForce;
        double braking = brakeInput * brakeForce + handbrakeInput * handbrakeForce;
        double rolling = rollingResistance * speed;
        double aeroDrag = 0.5 * dragCoefficient * frontalArea * airDensity * speed * speed;

        // Net force along the forward vector (negative when braking dominates)
        double netLongitudinal = traction - braking - rolling - aeroDrag;

        // Convert to acceleration (F = m * a)
        double acceleration = netLongitudinal / mass;

        // Integrate speed; prevent negative speeds to avoid unrealistic reversing from brakes
        speed += acceleration * dt;
        if (speed < 0.0) speed = 0.0;

        // Lateral dynamics: simple bicycle model for slip angle estimation
        double steerAngle = steerInput * maxSteerAngle;
        // Approximate slip angle = arctan(vy / vx) - steerAngle for the front axle.
        // For educational clarity we use a small coefficient tying yaw rate to slip.
        slipAngle = std::atan2(yawRate * wheelBase, std::max(speed, 0.1)) - steerAngle;

        // Friction-limited lateral force; higher slip reduces effective grip
        double grip = frictionCoefficient * (1.0 - std::min(std::abs(slipAngle), util::deg2rad(45.0)) / util::deg2rad(45.0));
        double lateralForce = grip * mass * speed * speed / std::max(wheelBase, 0.1);

        // Yaw dynamics: torque from lateral force creates angular acceleration
        double yawAcceleration = lateralForce * std::sin(steerAngle) / mass;
        yawRate += yawAcceleration * dt;

        // Integrate heading using yaw rate; drift exaggerates heading change
        heading += yawRate * dt + slipAngle * 0.1 * dt;

        // Update world position in local heading frame
        positionX += std::cos(heading) * speed * dt;
        positionY += std::sin(heading) * speed * dt;
    }
};

/**
 * Renderer transforms the continuous world state into a fixed ASCII grid.
 * The grid is intentionally small to keep the car centered while the map
 * scrolls around it. Different themes adjust border characters.
 */
class Renderer {
public:
    Renderer(int w, int h) : width(w), height(h) {}

    void setTheme(const Theme& t) { theme = t; }

    // Draw the map and car onto std::cout
    void draw(const VehiclePhysics& car, const Localization& loc, const std::string& surfaceLabel) {
        // Clear screen using ANSI escape sequence
        std::cout << "\033[2J\033[H";

        // Build header panel
        drawPanel(loc.strings.title + " " + theme.palette.header);

        // Render minimap grid
        drawMap(car);

        // Render HUD with telemetry and localized labels
        drawHUD(car, loc, surfaceLabel);
    }

private:
    int width;
    int height;
    Theme theme;

    void drawHorizontalLine() {
        for (int i = 0; i < width + 2; ++i) std::cout << theme.palette.horizontal;
        std::cout << "\n";
    }

    void drawPanel(const std::string& title) {
        drawHorizontalLine();
        std::cout << theme.palette.vertical << std::setw(width) << std::left << title << theme.palette.vertical << "\n";
        drawHorizontalLine();
    }

    void drawMap(const VehiclePhysics& car) {
        // Create empty buffer
        std::vector<std::string> grid(height, std::string(width, theme.palette.fill));

        // Determine car position relative to center of grid
        int cx = width / 2;
        int cy = height / 2;

        // Represent car orientation using arrow characters
        char carChar = '^';
        double heading = std::fmod(car.heading, 2 * util::PI);
        if (heading < 0) heading += 2 * util::PI;
        if (heading > util::deg2rad(45) && heading <= util::deg2rad(135)) carChar = '>';
        else if (heading > util::deg2rad(135) && heading <= util::deg2rad(225)) carChar = 'v';
        else if (heading > util::deg2rad(225) && heading <= util::deg2rad(315)) carChar = '<';

        // Place car symbol at center
        grid[cy][cx] = carChar;

        // Visualize slip by drawing a tail oriented opposite to slipAngle
        int tailLength = static_cast<int>(util::clamp(std::abs(car.slipAngle) * 10, 1.0, 5.0));
        int dx = static_cast<int>(std::round(std::cos(car.heading + util::PI) * tailLength));
        int dy = static_cast<int>(std::round(std::sin(car.heading + util::PI) * tailLength));
        int tx = cx + dx;
        int ty = cy + dy;
        if (tx >= 0 && tx < width && ty >= 0 && ty < height) grid[ty][tx] = theme.palette.accent;

        // Draw border
        drawHorizontalLine();
        for (int y = 0; y < height; ++y) {
            std::cout << theme.palette.vertical << grid[y] << theme.palette.vertical << "\n";
        }
        drawHorizontalLine();
    }

    void drawHUD(const VehiclePhysics& car, const Localization& loc, const std::string& surfaceLabel) {
        auto fmtDouble = [](double v) {
            std::ostringstream oss; oss << std::fixed << std::setprecision(2) << v; return oss.str();
        };

        std::cout << loc.strings.controls << "\n";
        std::cout << loc.strings.hudSpeed << ": " << fmtDouble(car.speed * 3.6) << " km/h" << " | "
                  << loc.strings.hudDrift << ": " << fmtDouble(util::rad2deg(car.slipAngle)) << " deg" << " | "
                  << loc.strings.hudSurface << ": " << surfaceLabel << "\n";
        std::cout << loc.strings.hudMass << ": " << car.mass << " kg | "
                  << loc.strings.hudDrag << ": Cd=" << car.dragCoefficient << " | "
                  << loc.strings.hudFriction << ": " << car.frictionCoefficient << " | "
                  << loc.strings.hudSlip << ": " << fmtDouble(std::abs(car.slipAngle)) << " rad" << "\n";
        std::cout << loc.strings.hudTheme << ": " << (theme.type == Theme::Type::CLASSIC ? "Classic" : "Glass")
                  << " | " << loc.strings.hudLanguage << ": " << (loc.language == Localization::Language::EN ? "EN" : "RU")
                  << " | " << loc.strings.hudInfo << ": dt-driven physics" << "\n";
    }
};

/**
 * Menu helper to print a decorated menu with numbering and theme support.
 */
class MenuRenderer {
public:
    MenuRenderer(const Theme& t, const Localization& l, int w = 60) : theme(t), loc(l), width(w) {}

    // Print a list of options; the caller processes input separately
    void printMenu(const std::string& title, const std::vector<std::string>& options) const {
        drawHorizontal();
        std::cout << theme.palette.vertical << std::setw(width) << std::left << title << theme.palette.vertical << "\n";
        drawHorizontal();
        for (size_t i = 0; i < options.size(); ++i) {
            std::ostringstream line;
            line << "[" << (i + 1) << "] " << options[i];
            std::cout << theme.palette.vertical << std::setw(width) << std::left << line.str() << theme.palette.vertical << "\n";
        }
        drawHorizontal();
        std::cout << loc.strings.menuHint << "\n";
    }

private:
    Theme theme;
    Localization loc;
    int width;

    void drawHorizontal() const {
        for (int i = 0; i < width + 2; ++i) std::cout << theme.palette.horizontal;
        std::cout << "\n";
    }
};

/**
 * GameSession ties everything together: menu navigation, localization,
 * theme selection, location-based friction, and the real-time driving loop.
 */
class GameSession {
public:
    GameSession() {
        theme.setType(Theme::Type::CLASSIC);
        localization.setLanguage(Localization::Language::RU); // start in RU for variety
    }

    void run() {
        bool running = true;
        while (running) {
            MenuRenderer mr(theme, localization);
            mr.printMenu(localization.strings.title, {
                localization.strings.startGame,
                localization.strings.chooseLang,
                localization.strings.chooseTheme,
                localization.strings.exit
            });

            char choice = waitForSelection();
            switch (choice) {
                case '1': startGame(); break;
                case '2': selectLanguage(); break;
                case '3': selectTheme(); break;
                case '4': running = false; break;
                default: break;
            }
        }
    }

private:
    Localization localization;
    Theme theme;

    // Location preset representing surface grip
    struct LocationPreset {
        std::string labelEN;
        std::string labelRU;
        double friction;
    };

    const std::vector<LocationPreset> locations {
        {"City", "Город", 1.0},
        {"Port", "Порт", 0.8},
        {"Mountain", "Горная трасса", 1.2}
    };

    char waitForSelection() {
        // Wait for a digit between 1 and 4.
        char c = '\0';
        while (c == '\0') {
            c = readKeyNonBlocking();
            if (c >= '1' && c <= '4') return c;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return c;
    }

    void selectLanguage() {
        MenuRenderer mr(theme, localization);
        mr.printMenu(localization.strings.chooseLang, {"English", "Русский"});
        char c = waitForSelection();
        if (c == '1') localization.setLanguage(Localization::Language::EN);
        else if (c == '2') localization.setLanguage(Localization::Language::RU);
    }

    void selectTheme() {
        MenuRenderer mr(theme, localization);
        mr.printMenu(localization.strings.chooseTheme, {localization.strings.themeClassic, localization.strings.themeGlass});
        char c = waitForSelection();
        if (c == '1') theme.setType(Theme::Type::CLASSIC);
        else if (c == '2') theme.setType(Theme::Type::GLASS);
    }

    int selectLocation() {
        MenuRenderer mr(theme, localization);
        mr.printMenu(localization.strings.selectLocation, {
            localization.strings.locationCity,
            localization.strings.locationPort,
            localization.strings.locationMountain
        });
        while (true) {
            char c = readKeyNonBlocking();
            if (c == '1') return 0;
            if (c == '2') return 1;
            if (c == '3') return 2;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    void startGame() {
        // Choose location first to set friction coefficient
        int locIndex = selectLocation();
        const auto& locPreset = locations[locIndex];

        VehiclePhysics car;
        car.frictionCoefficient = locPreset.friction;

        Renderer renderer(40, 15);
        renderer.setTheme(theme);

        // Display a ready message before entering the loop
        std::cout << localization.strings.promptContinue << "\n";
        waitAnyKey();

        ScopedTermiosRaw rawMode; // ensure raw input during gameplay

        auto last = std::chrono::steady_clock::now();
        bool playing = true;

        while (playing) {
            auto now = std::chrono::steady_clock::now();
            std::chrono::duration<double> dt = now - last;
            last = now;
            double delta = dt.count();

            handleInput(car, playing);
            car.step(delta);

            std::string surfaceLabel = (localization.language == Localization::Language::EN) ? locPreset.labelEN : locPreset.labelRU;
            renderer.setTheme(theme); // update in case changed
            renderer.draw(car, localization, surfaceLabel);

            // Sleep slightly to stabilize frame time and CPU usage
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    }

    void waitAnyKey() {
        char c = '\0';
        while (c == '\0') {
            c = readKeyNonBlocking();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    void handleInput(VehiclePhysics& car, bool& playing) {
        // Reset inputs each frame to allow discrete presses
        car.throttleInput = 0.0;
        car.brakeInput = 0.0;
        car.handbrakeInput = 0.0;
        car.steerInput = 0.0;

        // Poll all available keys; there may be multiple due to high frame rate
        char c;
        while ((c = readKeyNonBlocking()) != '\0') {
            c = std::tolower(c);
            if (c == 'q') { playing = false; break; }
            if (c == 'w') car.throttleInput = 1.0;
            if (c == 's') car.brakeInput = 1.0;
            if (c == ' ') car.handbrakeInput = 1.0;
            if (c == 'a') car.steerInput = -1.0;
            if (c == 'd') car.steerInput = 1.0;
        }
    }
};

int main() {
    // Inform the user about terminal requirements.
    std::cout << "Initializing console driving sandbox..." << std::endl;

    GameSession session;
    session.run();

    std::cout << "Thanks for playing!" << std::endl;
    return 0;
}

