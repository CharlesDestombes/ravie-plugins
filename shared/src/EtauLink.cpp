#include <ravie/EtauLink.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <random>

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

namespace ravie::etaulink
{
namespace
{
struct Slot
{
    std::atomic<uint32_t> owner;     // 0 = libre
    std::atomic<uint32_t> beat;      // heure du dernier signe de vie (ms)
    std::atomic<int32_t> cutHundred; // baisse des 2-4 kHz, en centièmes de dB
    uint32_t reserved;
};
static_assert (sizeof (Slot) == 16 && std::atomic<uint32_t>::is_always_lock_free);
constexpr std::size_t memorySize = sizeof (Slot) * maxPublishers;

uint32_t nowMs() noexcept
{
    return (uint32_t) std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

/** Mémoire partagée, ou nullptr si le système la refuse. Neuve, elle est remplie de zéros : toutes les places libres. */
Slot* slots() noexcept
{
    static Slot* const memory = []() -> Slot*
    {
        void* mem = nullptr;
#if defined(_WIN32)
        if (HANDLE h = CreateFileMappingW (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, (DWORD) memorySize, L"Local\\RAVIE_EtauLink_v1"))
            mem = MapViewOfFile (h, FILE_MAP_ALL_ACCESS, 0, 0, memorySize); // le handle reste ouvert, comme pour KEY LINK
#else
        const int fd = shm_open ("/ravie_etaulink_v1", O_CREAT | O_RDWR, 0600);
        if (fd >= 0)
        {
            // Sur Mac, seul le premier plug-in peut fixer la taille : pour les suivants, ftruncate échoue alors que la mémoire est prête
            struct stat info {};
            if (ftruncate (fd, (off_t) memorySize) == 0 || (fstat (fd, &info) == 0 && info.st_size >= (off_t) memorySize))
                if (void* p = mmap (nullptr, memorySize, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); p != MAP_FAILED)
                    mem = p;
            close (fd);
        }
#endif
        return reinterpret_cast<Slot*> (mem);
    }();
    return memory;
}

bool alive (const Slot& s, uint32_t now) noexcept { return s.owner.load() != 0 && now - s.beat.load() < staleAfterMs; }
} // namespace

Publisher::Publisher() noexcept
{
    try
    {
        std::random_device rd;
        id = rd();
    }
    catch (...)
    {
        id = nowMs() ^ (uint32_t) reinterpret_cast<std::uintptr_t> (this);
    }
    id = std::max (id, 1u);
}

Publisher::~Publisher()
{
    if (auto* s = slots(); s != nullptr && slot >= 0)
    {
        uint32_t mine = id;
        s[slot].owner.compare_exchange_strong (mine, 0);
    }
}

void Publisher::publish (float cutDb) noexcept
{
    auto* s = slots();
    if (s == nullptr)
        return;
    const uint32_t now = nowMs();
    if (slot < 0 || s[slot].owner.load() != id) // pas encore de place, ou place reprise après un long gel
    {
        slot = -1;
        for (int i = 0; i < maxPublishers && slot < 0; ++i)
        {
            uint32_t seen = s[i].owner.load();
            if (seen != 0 && alive (s[i], now))
                continue;
            // L'heure d'abord : une place prise ne paraît ainsi jamais abandonnée
            s[i].beat.store (now);
            if (s[i].owner.compare_exchange_strong (seen, id))
                slot = i;
        }
        if (slot < 0)
            return;
    }
    s[slot].cutHundred.store ((int32_t) std::lround (std::clamp (cutDb, 0.0f, 100.0f) * 100.0f));
    s[slot].beat.store (now);
}

Status current() noexcept
{
    Status st;
    const auto* s = slots();
    if (s == nullptr)
        return st;
    st.available = true;
    const uint32_t now = nowMs();
    for (int i = 0; i < maxPublishers; ++i)
        if (alive (s[i], now))
        {
            ++st.publishers;
            st.cutDb = std::max (st.cutDb, (float) s[i].cutHundred.load() * 0.01f);
        }
    return st;
}
} // namespace ravie::etaulink
