#include <ravie/KeyLink.h>

#include <atomic>
#include <chrono>

#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#else
 #include <fcntl.h>
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <unistd.h>
#endif

namespace ravie::keylink
{
namespace
{
// bits 0-3 : fondamentale, 4-7 : gamme, 31 : valide
constexpr uint32_t validBit = 1u << 31;

std::atomic<uint32_t> localFallback[2] { { 0 }, { 0 } };

// Une tonalité n'est suivie que si Anthem l'a republiée récemment : Anthem supprimé,
// désactivé ou KEY SEND coupé => les autres plugins reprennent leur propre tonalité.
constexpr uint32_t staleAfterMs = 3000;

uint32_t nowMs() noexcept
{
    return (uint32_t) std::chrono::duration_cast<std::chrono::milliseconds> (
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

std::atomic<uint32_t>* sharedWord() noexcept
{
    static std::atomic<uint32_t>* word = []() -> std::atomic<uint32_t>*
    {
        static_assert (sizeof (std::atomic<uint32_t>) == sizeof (uint32_t));
        void* mem = nullptr;
#if defined(_WIN32)
        HANDLE h = CreateFileMappingW (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 64, L"Local\\RAVIE_KeyLink_v1");
        if (h != nullptr)
            mem = MapViewOfFile (h, FILE_MAP_ALL_ACCESS, 0, 0, 64); // le handle reste ouvert : la mémoire vit tant que le DAW tourne
#else
        const int fd = shm_open ("/ravie_keylink_v1", O_CREAT | O_RDWR, 0600);
        if (fd >= 0)
        {
            // Sur Mac, seul le premier plug-in peut fixer la taille : pour les suivants, ftruncate échoue alors que la mémoire est prête
            struct stat info {};
            if (ftruncate (fd, 64) == 0 || (fstat (fd, &info) == 0 && info.st_size >= 64))
            {
                void* p = mmap (nullptr, 64, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
                if (p != MAP_FAILED)
                    mem = p;
            }
            close (fd);
        }
#endif
        // La mémoire neuve est remplie de zéros = "rien de publié".
        return mem != nullptr ? reinterpret_cast<std::atomic<uint32_t>*> (mem) : localFallback;
    }();
    return word;
}
} // namespace

void publish (int root, int scale) noexcept
{
    const uint32_t v = validBit | ((uint32_t) (((root % 12) + 12) % 12)) | ((uint32_t) (scale & 0xF) << 4);
    auto* w = sharedWord();
    if (w[0].load (std::memory_order_relaxed) != v)
        w[0].store (v, std::memory_order_relaxed);
    w[1].store (nowMs(), std::memory_order_relaxed); // battement de coeur
}

void clear() noexcept
{
    sharedWord()[0].store (0, std::memory_order_relaxed);
}

Key current() noexcept
{
    auto* w = sharedWord();
    const uint32_t v = w[0].load (std::memory_order_relaxed);
    const uint32_t age = nowMs() - w[1].load (std::memory_order_relaxed);
    Key k;
    k.valid = (v & validBit) != 0 && age < staleAfterMs;
    k.root = (int) (v & 0xF) % 12;
    k.scale = (int) ((v >> 4) & 0xF);
    if (k.scale >= numScales)
        k.valid = false;
    return k;
}
} // namespace ravie::keylink
