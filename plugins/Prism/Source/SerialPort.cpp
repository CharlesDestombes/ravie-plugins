#include "SerialPort.h"
#include "MacWindow.h"

#if defined(_WIN32)
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include <dirent.h>
 #include <fcntl.h>
 #include <poll.h>
 #include <termios.h>
 #include <unistd.h>
 #include <algorithm>
 #include <cerrno>
 #include <cstring>
#endif

namespace prism::lights
{
SerialPort::~SerialPort() { close(); }

#if defined(_WIN32)
std::vector<std::string> SerialPort::list()
{
    std::vector<std::string> ports;
    char target[512];
    for (int i = 1; i <= 64; ++i)
    {
        const std::string name = "COM" + std::to_string (i);
        if (QueryDosDeviceA (name.c_str(), target, sizeof (target)) != 0)
            ports.push_back (name);
    }
    return ports;
}

std::string SerialPort::findMovedPort (const std::string& missing)
{
    char target[512];
    if (QueryDosDeviceA (missing.c_str(), target, sizeof (target)) != 0)
        return {}; // toujours là (occupé, peut-être) : on ne change pas de port
    // Les boîtiers Enttec utilisent la puce FTDI : leur port s'appelle « \Device\VCPn » dans Windows
    std::string found;
    int count = 0;
    for (const auto& name : list())
        if (QueryDosDeviceA (name.c_str(), target, sizeof (target)) != 0 && std::string (target).find ("VCP") != std::string::npos)
        {
            found = name;
            ++count;
        }
    return count == 1 ? found : std::string();
}

bool SerialPort::open (const std::string& name)
{
    close();
    const std::string path = "\\\\.\\" + name; // obligatoire au-delà de COM9
    HANDLE h = CreateFileA (path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
    {
        error = GetLastError() == ERROR_ACCESS_DENIED ? "port d\xc3\xa9j\xc3\xa0 utilis\xc3\xa9 (autre logiciel ?)" : "port introuvable";
        return false;
    }
    DCB dcb {};
    dcb.DCBlength = sizeof (dcb);
    GetCommState (h, &dcb);
    dcb.BaudRate = 57600; // ignoré par le boîtier (USB), mais certains pilotes l'exigent
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = TWOSTOPBITS;
    dcb.fBinary = TRUE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    SetCommState (h, &dcb);
    COMMTIMEOUTS timeouts {};
    timeouts.WriteTotalTimeoutConstant = 200; // un boîtier bloqué ne fige pas Prism
    timeouts.ReadIntervalTimeout = MAXDWORD;
    SetCommTimeouts (h, &timeouts);
    handle = h;
    error.clear();
    return true;
}

void SerialPort::close()
{
    if (handle != nullptr)
        CloseHandle ((HANDLE) handle);
    handle = nullptr;
}

bool SerialPort::isOpen() const noexcept { return handle != nullptr; }

bool SerialPort::write (const uint8_t* data, size_t size)
{
    if (handle == nullptr)
        return false;
    DWORD written = 0;
    if (! WriteFile ((HANDLE) handle, data, (DWORD) size, &written, nullptr) || written != size)
    {
        error = "ecriture impossible (boitier debranche ?)";
        return false;
    }
    return true;
}
#else
std::vector<std::string> SerialPort::list()
{
    std::vector<std::string> ports;
    if (auto* dir = opendir ("/dev"))
    {
        while (auto* e = readdir (dir))
        {
            const std::string n = e->d_name;
            if (n.rfind ("ttyUSB", 0) == 0 || n.rfind ("ttyACM", 0) == 0 || n.rfind ("cu.usbserial", 0) == 0)
                ports.push_back ("/dev/" + n);
        }
        closedir (dir);
    }
    std::sort (ports.begin(), ports.end());
    return ports;
}

std::string SerialPort::findMovedPort (const std::string& missing)
{
    const auto ports = list();
    if (std::find (ports.begin(), ports.end(), missing) != ports.end())
        return {};
    // Même genre de port : /dev/ttyUSB (Linux, FTDI), /dev/cu.usbserial (Mac, FTDI), /dev/ttyACM
    std::string family;
    for (const char* prefix : { "/dev/ttyUSB", "/dev/cu.usbserial", "/dev/ttyACM" })
        if (missing.rfind (prefix, 0) == 0)
            family = prefix;
    if (family.empty())
        return {};
    std::string found;
    int count = 0;
    for (const auto& name : ports)
        if (name.rfind (family, 0) == 0)
        {
            found = name;
            ++count;
        }
    return count == 1 ? found : std::string();
}

bool SerialPort::open (const std::string& name)
{
    close();
    const int f = ::open (name.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (f < 0)
    {
        error = std::string ("port introuvable : ") + std::strerror (errno);
        return false;
    }
    termios tio {};
    if (tcgetattr (f, &tio) == 0)
    {
        cfmakeraw (&tio);
        cfsetispeed (&tio, B57600);
        cfsetospeed (&tio, B57600);
        tio.c_cflag |= CSTOPB | CLOCAL | CREAD;
        tcsetattr (f, TCSANOW, &tio);
    }
    fd = f;
    error.clear();
    return true;
}

void SerialPort::close()
{
    if (fd >= 0)
        ::close (fd);
    fd = -1;
}

bool SerialPort::isOpen() const noexcept { return fd >= 0; }

bool SerialPort::write (const uint8_t* data, size_t size)
{
    if (fd < 0)
        return false;
    size_t done = 0;
    while (done < size)
    {
        const auto n = ::write (fd, data + done, size - done);
        if (n > 0)
        {
            done += (size_t) n;
            continue;
        }
        if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)
        {
            error = std::string ("ecriture impossible : ") + std::strerror (errno);
            return false;
        }
        pollfd p { fd, POLLOUT, 0 };
        if (poll (&p, 1, 200) <= 0)
        {
            error = "le port ne repond plus";
            return false;
        }
    }
    return true;
}
#endif
} // namespace prism::lights

// Déclaré dans MacWindow.h (version Mac dans MacWindow.mm)
namespace prism
{
#if defined(_WIN32)
void keepFullSpeedDuringShow (bool on)
{
    // Windows 11 bride les applis dont la fenêtre est cachée (EcoQoS, minuterie moins précise). Appelé par
    // son nom : la fonction n'existe pas avant Windows 8 et certaines versions du SDK n'en ont pas les types.
    struct ThrottlingState { ULONG version, controlMask, stateMask; };
    using SetInfo = BOOL (WINAPI*) (HANDLE, int, LPVOID, DWORD);
    if (auto* kernel = GetModuleHandleA ("kernel32.dll"))
        if (auto set = (SetInfo) (void*) GetProcAddress (kernel, "SetProcessInformation"))
        {
            constexpr int processPowerThrottling = 4;                // ProcessPowerThrottling
            constexpr ULONG executionSpeed = 0x1, ignoreTimer = 0x4; // PROCESS_POWER_THROTTLING_*
            ThrottlingState state { 1, on ? (executionSpeed | ignoreTimer) : 0u, 0u }; // contrôlé et éteint = pas de bridage
            set (GetCurrentProcess(), processPowerThrottling, &state, sizeof (state));
        }
    // Pas de mise en veille de l'ordinateur ni de l'écran pendant le set
    SetThreadExecutionState (on ? (ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED) : ES_CONTINUOUS);
}
#elif ! defined(__APPLE__)
void keepFullSpeedDuringShow (bool) {}
#endif
} // namespace prism
