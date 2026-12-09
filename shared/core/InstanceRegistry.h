#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#if JUCE_WINDOWS
extern "C" __declspec (dllimport) unsigned long __stdcall GetCurrentProcessId();
#else
 #include <unistd.h>
#endif

namespace diesl
{

// What every running Diesl plugin tells the others: its name, a group tag (Drums, Bass, ...), its level and a
// compact spectrum, plus a command slot another instance can post to (Diesl Mix setting a group's gain, say).
//
// Each plugin is its own shared library with its own statics, so the table lives in a memory-mapped file (in the
// temp folder, one per user and layout version) that every Diesl binary in the host maps; two hosts on one machine
// share it too, so every slot carries the host's process id and list() shows only the caller's own host (Diesl Mix
// must not steer, nor Space listen to, a track in another DAW; their audio cannot meet anyway). A host that runs
// plugins in separate processes (Reaper's "run as separate process", bridges) splits them the same way. Everything in it is a plain integer read and written through
// std::atomic_ref: no locks anywhere, so publish(), takeCommand() and the reads are real-time safe. claim(),
// release(), setName() and opening the file are not (message thread). If the file cannot be made, the registry
// lives in memory and only this binary sees it.
//
// A slot belongs to whoever claimed it (a random token). The owner proves it is alive with a heartbeat (publish()
// and keepAlive() set it); readers show only slots that beat in the last aliveMs, and claim() takes over a slot that
// has not beaten for staleMs (a crashed host). An owner that lost its slot that way gets false from publish() and a
// new slot from keepAlive().
class InstanceRegistry
{
public:
    static constexpr int slots = 64;
    static constexpr int bands = 16; // log-spaced 20 Hz - 20 kHz, the bands of SpectrumAnalyser<bands>; dBFS each
    static constexpr int nameBytes = 32, pluginBytes = 16;
    static constexpr std::uint32_t aliveMs = 2000, staleMs = 30000;
    static constexpr std::uint32_t magic = 0x44524731; // "DRG1"
    static constexpr int version = 2;                  // bump with every change of Slot / Table, it is in the file name

    // Group tags, the same order as Diesl Mix's lanes 1-4.
    enum Group : std::int32_t { none = 0, drums, bass, guitars, vox, groupCount };

    enum class Command : std::uint16_t { none = 0, gainDb, bypass };
    struct Posted
    {
        Command type = Command::none;
        float value = 0.0f;
    };

    struct Info
    {
        int slot = -1;
        juce::String plugin, name;
        int group = none;
        std::uint32_t host = 0; // process id of the host it runs in
        float levelDb = -100.0f;
        std::array<float, bands> spectrumDb {};
    };

    // The shared table of this user, in the temp folder.
    static InstanceRegistry& shared()
    {
        static InstanceRegistry r (sharedFolder().getChildFile ("diesl-registry-v" + juce::String (version) + "-"
                                                                + juce::SystemStats::getLogonName()));
        return r;
    }

    // A folder every plugin binary resolves the same way. On macOS JUCE's tempDirectory is
    // ~/Library/Caches/<name of the calling binary>, so each plugin would get its own table.
    static juce::File sharedFolder()
    {
       #if JUCE_MAC
        return juce::File ("/tmp");
       #else
        return juce::File::getSpecialLocation (juce::File::tempDirectory);
       #endif
    }

    // Maps (and if needed creates) the table in `file`. An empty File keeps it in memory.
    explicit InstanceRegistry (const juce::File& file)
    {
        if (file != juce::File())
        {
            const juce::InterProcessLock::ScopedLockType lock (createLock);
            if (file.getSize() < (juce::int64) sizeof (Table))
            {
                juce::FileOutputStream out (file); // appends: never cuts a table another process uses
                if (out.openedOk())
                {
                    const std::array<char, 4096> zeros {};
                    for (auto left = (juce::int64) sizeof (Table) - file.getSize(); left > 0; left -= (juce::int64) zeros.size())
                        out.write (zeros.data(), (size_t) std::min<juce::int64> (left, (juce::int64) zeros.size()));
                }
            }
            if (file.getSize() >= (juce::int64) sizeof (Table))
            {
                mapped = std::make_unique<juce::MemoryMappedFile> (file, juce::Range<juce::int64> (0, (juce::int64) sizeof (Table)),
                                                                   juce::MemoryMappedFile::readWrite, false);
                if (mapped->getData() == nullptr || mapped->getSize() < sizeof (Table))
                    mapped.reset();
            }
        }
        if (mapped != nullptr)
            table = static_cast<Table*> (mapped->getData());
        else
        {
            local = std::make_unique<Table>();
            table = local.get();
        }
        // A file of another layout under this name (it should not happen, the version is in the name): keep to ourselves.
        std::uint32_t expected = 0;
        if (! ref (table->magic).compare_exchange_strong (expected, magic) && expected != magic)
        {
            mapped.reset();
            local = std::make_unique<Table>();
            table = local.get();
            ref (table->magic).store (magic);
        }
    }

    bool isShared() const { return mapped != nullptr; }

    // Overrides the clock (milliseconds, wraps) for the tests.
    void setClock (std::uint32_t (*c)()) { clock = c; }

    // The process id written into claimed slots and used by list(); the tests set it to act as a second host.
    static std::uint32_t currentProcessId()
    {
       #if JUCE_WINDOWS
        return (std::uint32_t) GetCurrentProcessId();
       #else
        return (std::uint32_t) getpid();
       #endif
    }
    void setHost (std::uint32_t processId) { host = processId; }
    std::uint32_t getHost() const { return host; }

    // --- the owner's side ------------------------------------------------------------------------------------------

    class Handle
    {
    public:
        Handle() = default;
        ~Handle() { release(); }
        Handle (const Handle&) = delete;
        Handle& operator= (const Handle&) = delete;

        bool isValid() const { return registry != nullptr && slot >= 0; }
        int getSlot() const { return slot; }

        // Real-time safe. levelDb: the instance's output level; spectrumDb: `bands` values or nullptr to leave it.
        // False when the slot is not ours any more (keepAlive() gets a new one).
        bool publish (float levelDb, const float* spectrumDb = nullptr)
        {
            if (! owns())
                return false;
            auto& s = registry->table->slot[slot];
            ref (s.level).store (std::bit_cast<std::uint32_t> (levelDb), std::memory_order_relaxed);
            if (spectrumDb != nullptr)
                for (int b = 0; b < bands; ++b)
                    ref (s.spectrum[b]).store (std::bit_cast<std::uint32_t> (spectrumDb[b]), std::memory_order_relaxed);
            ref (s.beat).store (registry->clock(), std::memory_order_release);
            return true;
        }

        // Real-time safe: the command posted since the last call, if any (only the newest one when several came).
        bool takeCommand (Posted& out)
        {
            if (! owns())
                return false;
            const auto c = ref (registry->table->slot[slot].command).load (std::memory_order_acquire);
            const auto seq = (std::uint16_t) (c >> 48);
            if (seq == seenCommand)
                return false;
            seenCommand = seq;
            out.type = (Command) (std::uint16_t) (c >> 32);
            out.value = std::bit_cast<float> ((std::uint32_t) c);
            return out.type != Command::none;
        }

        // Message thread: the group tag and names shown to the others.
        void setGroup (int group)
        {
            this->group = group;
            if (owns())
                ref (registry->table->slot[slot].group).store (group, std::memory_order_relaxed);
        }

        void setName (const juce::String& name)
        {
            this->name = name;
            if (owns())
                writeText (registry->table->slot[slot].name, name);
        }

        // Message thread, from a timer (every second or so): beats while the host does not call processBlock, and
        // claims a new slot when this one was taken over.
        void keepAlive()
        {
            if (registry == nullptr)
                return;
            if (owns())
                ref (registry->table->slot[slot].beat).store (registry->clock(), std::memory_order_release);
            else
                registry->claimInto (*this);
        }

        void release()
        {
            if (owns())
            {
                auto token = this->token;
                ref (registry->table->slot[slot].owner).compare_exchange_strong (token, 0);
            }
            slot = -1;
        }

    private:
        friend class InstanceRegistry;

        bool owns() const
        {
            return slot >= 0 && ref (registry->table->slot[slot].owner).load (std::memory_order_acquire) == token;
        }

        InstanceRegistry* registry = nullptr;
        int slot = -1;
        std::uint64_t token = 0;
        std::uint16_t seenCommand = 0;
        int group = none;
        juce::String plugin, name;
    };

    // Message thread. plugin: which Diesl plugin ("AmpStack"); name: what to show (the track name). The handle is
    // invalid when all slots are taken.
    std::unique_ptr<Handle> claim (const juce::String& plugin, const juce::String& name = {}, int group = none)
    {
        auto h = std::make_unique<Handle>();
        h->registry = this;
        h->plugin = plugin;
        h->name = name;
        h->group = group;
        claimInto (*h);
        return h;
    }

    // --- everyone else's side --------------------------------------------------------------------------------------

    // Real-time safe. Posts a command to an instance; a newer one replaces one it has not taken yet.
    void post (int slotIndex, Command type, float value)
    {
        if (slotIndex < 0 || slotIndex >= slots)
            return;
        auto c = ref (table->slot[slotIndex].command);
        auto old = c.load (std::memory_order_relaxed);
        std::uint64_t next;
        do
        {
            const auto seq = (std::uint64_t) (std::uint16_t) ((old >> 48) + 1);
            next = (seq << 48) | ((std::uint64_t) (std::uint16_t) type << 32) | std::bit_cast<std::uint32_t> (value);
        } while (! c.compare_exchange_weak (old, next, std::memory_order_release, std::memory_order_relaxed));
    }

    bool isAlive (int slotIndex) const
    {
        if (slotIndex < 0 || slotIndex >= slots)
            return false;
        const auto& s = table->slot[slotIndex];
        return ref (s.owner).load (std::memory_order_acquire) != 0
            && clock() - ref (s.beat).load (std::memory_order_acquire) < aliveMs;
    }

    // Real-time safe: one alive instance's level and spectrum (`bands` values, or nullptr); false when it is not alive.
    bool read (int slotIndex, float& levelDb, float* spectrumDb) const
    {
        if (! isAlive (slotIndex))
            return false;
        const auto& s = table->slot[slotIndex];
        levelDb = std::bit_cast<float> (ref (s.level).load (std::memory_order_relaxed));
        if (spectrumDb != nullptr)
            for (int b = 0; b < bands; ++b)
                spectrumDb[b] = std::bit_cast<float> (ref (s.spectrum[b]).load (std::memory_order_relaxed));
        return true;
    }

    // Message thread (makes Strings): the instances alive now in this host, except `exceptSlot` (pass your own);
    // allHosts lists the ones in other hosts too.
    std::vector<Info> list (int exceptSlot = -1, bool allHosts = false) const
    {
        std::vector<Info> out;
        for (int i = 0; i < slots; ++i)
        {
            if (i == exceptSlot || ! isAlive (i))
                continue;
            const auto& s = table->slot[i];
            const auto slotHost = ref (s.host).load (std::memory_order_relaxed);
            if (! allHosts && slotHost != host)
                continue;
            Info info;
            info.slot = i;
            info.plugin = readText (s.plugin);
            info.name = readText (s.name);
            info.group = ref (s.group).load (std::memory_order_relaxed);
            info.host = slotHost;
            info.levelDb = std::bit_cast<float> (ref (s.level).load (std::memory_order_relaxed));
            for (int b = 0; b < bands; ++b)
                info.spectrumDb[(size_t) b] = std::bit_cast<float> (ref (s.spectrum[b]).load (std::memory_order_relaxed));
            out.push_back (std::move (info));
        }
        return out;
    }

private:
    // Only fixed-width integers, so the layout is the same in every binary; floats go in as their bits.
    struct Slot
    {
        alignas (8) std::uint64_t owner;
        std::uint64_t command; // seq (16) | Command (16) | value (32, float bits)
        std::uint32_t beat;    // clock() of the last sign of life
        std::int32_t group;
        std::uint32_t host;    // process id (version 2)
        std::uint32_t level;
        std::uint32_t spectrum[bands];
        std::uint32_t plugin[pluginBytes / 4];
        std::uint32_t name[nameBytes / 4];
    };

    struct Table
    {
        alignas (8) std::uint32_t magic;
        std::uint32_t reserved;
        Slot slot[slots];
    };

    static_assert (std::atomic_ref<std::uint64_t>::is_always_lock_free && std::atomic_ref<std::uint32_t>::is_always_lock_free,
                   "the table is shared between processes, so its atomics must not need a lock");

    template <typename T>
    static std::atomic_ref<T> ref (T& v) { return std::atomic_ref<T> (v); }
    template <typename T>
    static std::atomic_ref<T> ref (const T& v) { return std::atomic_ref<T> (const_cast<T&> (v)); }

    template <size_t N>
    static void writeText (std::uint32_t (&words)[N], const juce::String& text)
    {
        char bytes[N * 4] {};
        text.copyToUTF8 (bytes, sizeof (bytes)); // cuts at a character boundary and terminates
        for (size_t w = 0; w < N; ++w)
        {
            std::uint32_t v;
            std::memcpy (&v, bytes + 4 * w, 4);
            ref (words[w]).store (v, std::memory_order_relaxed);
        }
    }

    template <size_t N>
    static juce::String readText (const std::uint32_t (&words)[N])
    {
        char bytes[N * 4 + 1] {};
        for (size_t w = 0; w < N; ++w)
        {
            const auto v = ref (words[w]).load (std::memory_order_relaxed);
            std::memcpy (bytes + 4 * w, &v, 4);
        }
        return juce::String::fromUTF8 (bytes);
    }

    static std::uint64_t newToken()
    {
        std::uint64_t t = 0;
        while (t == 0)
            t = (std::uint64_t) juce::Random::getSystemRandom().nextInt64();
        return t;
    }

    void claimInto (Handle& h)
    {
        h.slot = -1;
        const auto now = clock();
        for (int pass = 0; pass < 2 && h.slot < 0; ++pass)
            for (int i = 0; i < slots; ++i)
            {
                auto& s = table->slot[i];
                auto owner = ref (s.owner).load (std::memory_order_acquire);
                // First pass: free slots; second: slots whose owner has not beaten for staleMs.
                if (pass == 0 ? owner != 0 : now - ref (s.beat).load (std::memory_order_acquire) < staleMs)
                    continue;
                const auto token = newToken();
                // Beat first, so a slot just taken never looks stale to another claimer.
                ref (s.beat).store (now, std::memory_order_release);
                if (! ref (s.owner).compare_exchange_strong (owner, token, std::memory_order_acq_rel))
                    continue;
                h.token = token;
                h.slot = i;
                h.seenCommand = (std::uint16_t) (ref (s.command).load (std::memory_order_acquire) >> 48); // not the last owner's
                ref (s.group).store (h.group, std::memory_order_relaxed);
                ref (s.host).store (host, std::memory_order_relaxed);
                ref (s.level).store (std::bit_cast<std::uint32_t> (-100.0f), std::memory_order_relaxed);
                for (auto& b : s.spectrum)
                    ref (b).store (std::bit_cast<std::uint32_t> (-110.0f), std::memory_order_relaxed);
                writeText (s.plugin, h.plugin);
                writeText (s.name, h.name);
                break;
            }
    }

    juce::InterProcessLock createLock { "diesl-registry-" + juce::SystemStats::getLogonName() };
    std::unique_ptr<juce::MemoryMappedFile> mapped;
    std::unique_ptr<Table> local;
    Table* table = nullptr;
    std::uint32_t (*clock)() = &juce::Time::getMillisecondCounter;
    std::uint32_t host = currentProcessId();
};

} // namespace diesl
