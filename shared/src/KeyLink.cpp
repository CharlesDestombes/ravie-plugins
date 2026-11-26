#include <ravie/KeyLink.h>

#include <atomic>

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
 #include <unistd.h>
#endif

namespace ravie::keylink
{
namespace
{
// bits 0-3 : fondamentale, 4-7 : gamme, 31 : valide
constexpr uint32_t validBit = 1u << 31;

std::atomic<uint32_t> localFallback { 0 };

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
            if (ftruncate (fd, 64) == 0)
            {
                void* p = mmap (nullptr, 64, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
                if (p != MAP_FAILED)
                    mem = p;
            }
            close (fd);
        }
#endif
        // La mémoire neuve est remplie de zéros = "rien de publié".
        return mem != nullptr ? reinterpret_cast<std::atomic<uint32_t>*> (mem) : &localFallback;
    }();
    return word;
}
} // namespace

void publish (int root, int scale) noexcept
{
    const uint32_t v = validBit | ((uint32_t) (((root % 12) + 12) % 12)) | ((uint32_t) (scale & 0xF) << 4);
    auto* w = sharedWord();
    if (w->load (std::memory_order_relaxed) != v)
        w->store (v, std::memory_order_relaxed);
}

Key current() noexcept
{
    const uint32_t v = sharedWord()->load (std::memory_order_relaxed);
    Key k;
    k.valid = (v & validBit) != 0;
    k.root = (int) (v & 0xF) % 12;
    k.scale = (int) ((v >> 4) & 0xF);
    if (k.scale >= numScales)
        k.valid = false;
    return k;
}
} // namespace ravie::keylink
