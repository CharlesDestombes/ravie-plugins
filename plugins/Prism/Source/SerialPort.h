#pragma once

// Port série minimal pour le boîtier Enttec DMX USB Pro (pilote FTDI « VCP » : il apparaît comme
// un port COM sous Windows, /dev/ttyUSB0 sous Linux). Sans JUCE : les en-têtes Windows restent
// dans SerialPort.cpp.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace prism::lights
{
class SerialPort
{
public:
    SerialPort() = default;
    ~SerialPort();
    SerialPort (const SerialPort&) = delete;
    SerialPort& operator= (const SerialPort&) = delete;

    /** Ports série présents (COM3, COM4... sous Windows ; /dev/ttyUSB0... ailleurs). */
    static std::vector<std::string> list();
    /** Le port choisi a disparu (boîtier rebranché sur une autre prise USB : Windows lui donne un autre
        numéro de COM) et il ne reste qu'UN seul port du même genre (FTDI sous Windows, ttyUSB...
        ailleurs) : son nom. Sinon, vide (rien à deviner, ou plusieurs candidats). */
    static std::string findMovedPort (const std::string& missing);

    bool open (const std::string& name);
    void close();
    bool isOpen() const noexcept;
    /** Écrit tout le tampon ; faux si le port a disparu (boîtier débranché) ou bloque. */
    bool write (const uint8_t* data, size_t size);
    const std::string& lastError() const noexcept { return error; }

private:
    std::string error;
#if defined(_WIN32)
    void* handle = nullptr;
#else
    int fd = -1;
#endif
};
} // namespace prism::lights
