#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "tc32/tc_registry.hpp"
#include "memstats.h"
#include "zstdfile.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace tc32 {

static int FloorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int CeilDiv(int a, int b) { return -FloorDiv(-a, b); }

// Is the rim of a shadow narrow: fewer than 1.5 half dark texels for each step over half its strength, along both axes?
static bool HasNarrowRim(const TcFrameRT& f) {
    int most = 0;
    for (const TcTexel& t : f.texels) most = std::max(most, (int)t.a);
    if (most == 0) return false;
    auto strength = [&](int x, int y) { return (x < 0 || y < 0 || x >= f.w || y >= f.h) ? 0 : (int)f.texels[(size_t)y * f.w + x].a; };
    long steps = 0, half = 0;
    for (int y = 0; y <= f.h; ++y)
        for (int x = 0; x <= f.w; ++x) {
            const int a = strength(x, y);
            const bool dark = a * 2 >= most;
            steps += (dark != (strength(x - 1, y) * 2 >= most)) + (dark != (strength(x, y - 1) * 2 >= most));
            half += a * 100 > most * 15 && a * 100 < most * 85;
        }
    return half * 2 < steps * 3;
}

    struct SourceStats {
        size_t peak_bytes = 0;
        size_t scratch_bytes = 0;
        uint64_t hits = 0;
        uint64_t misses = 0;
        uint64_t evictions = 0;
    };
    static SourceStats& SourceMetrics() {
        static SourceStats& stats = *new SourceStats;
        return stats;
    }

    static const CacheBudget& SystemBudget() {
        static const CacheBudget budget = [] {
            uint64_t total_phys = 0;
#ifdef _WIN32
            MEMORYSTATUSEX ms{};
            ms.dwLength = sizeof(ms);
            if (GlobalMemoryStatusEx(&ms)) total_phys = ms.ullTotalPhys;
#endif
            return CacheBudget::ForSystemMemory(total_phys);
        }();
        return budget;
    }

void TcSpriteFile::SetBudgetForTests(size_t bytes) {
    SourceCache& cache = Sources();
    std::lock_guard lock(cache.mutex);
    cache.budget_override = bytes;
    const size_t limit = bytes ? bytes : SystemBudget().source_bytes;
    while (cache.bytes > limit && cache.buffers.size() > 1) {
        cache.bytes -= cache.buffers.back().bytes->size();
        cache.buffers.pop_back();
    }
    MemStats::Ram[MemStats::SPRITE_FILES].store(static_cast<int64_t>(cache.bytes), std::memory_order_relaxed);
}

void TcSpriteFile::TrimScratch() {
    const size_t cap = scratch.alpha.capacity() + scratch.rgba.capacity() + scratch.accent.capacity() + scratch.emissive.capacity()
        + zstd_raw.capacity() + zstd_comp.capacity();
    if (cap <= (1u << 20)) return;
    std::vector<uint8_t>().swap(scratch.alpha);
    std::vector<uint8_t>().swap(scratch.rgba);
    std::vector<uint8_t>().swap(scratch.accent);
    std::vector<uint8_t>().swap(scratch.emissive);
    std::vector<uint8_t>().swap(zstd_raw);
    std::vector<uint8_t>().swap(zstd_comp);
    SourceCache& cache = Sources();
    SourceStats& stats = SourceMetrics();
    std::lock_guard lock(cache.mutex);
    stats.scratch_bytes = (stats.scratch_bytes >= scratch_cap) ? (stats.scratch_bytes - scratch_cap) : 0;
    scratch_cap = 0;
}

// Keep the most recently validated loose files for the frames built from them later (SourceCache).
void TcSpriteFile::Remember(std::vector<uint8_t>&& bytes) {
    std::memcpy(&payload_crc, bytes.data() + 60, sizeof(payload_crc));
    const CacheBudget& sys = SystemBudget();
    SourceCache& cache = Sources();
    SourceStats& stats = SourceMetrics();
    std::lock_guard lock(cache.mutex);
    const size_t limit = cache.budget_override ? cache.budget_override : sys.source_bytes;
    const size_t file_limit = cache.budget_override ? std::min(sys.source_file_bytes, limit) : sys.source_file_bytes;
    if (bytes.size() > file_limit || path.empty()) return;
    auto shared = std::make_shared<const std::vector<uint8_t>>(std::move(bytes));
    for (auto it = cache.buffers.begin(); it != cache.buffers.end(); ++it) {
        if (it->path != path) continue;
        cache.bytes -= it->bytes->size();
        cache.buffers.erase(it);
        break;
    }
    cache.bytes += shared->size();
    cache.buffers.push_front({path, payload_crc, std::move(shared)});
    while (cache.buffers.size() > SOURCE_SLOTS || (cache.bytes > limit && cache.buffers.size() > 1)) {
        cache.bytes -= cache.buffers.back().bytes->size();
        cache.buffers.pop_back();
        ++stats.evictions;
    }
    stats.peak_bytes = std::max(stats.peak_bytes, cache.bytes);
    MemStats::Ram[MemStats::SPRITE_FILES].store(static_cast<int64_t>(cache.bytes), std::memory_order_relaxed);
}

TcSpriteFile::SourceCache& TcSpriteFile::Sources() {
    // Never destroyed, like the registry: art is given back at exit, after the statics of this file are gone.
    static SourceCache& cache = *new SourceCache;
    return cache;
}

void TcSpriteFile::ForgetSource(const std::string& path) {
    if (path.empty()) return;
    SourceCache& cache = Sources();
    std::lock_guard lock(cache.mutex);
    for (auto it = cache.buffers.begin(); it != cache.buffers.end(); ++it) {
        if (it->path != path) continue;
        cache.bytes -= it->bytes->size();
        cache.buffers.erase(it);
        MemStats::Ram[MemStats::SPRITE_FILES].store(static_cast<int64_t>(cache.bytes), std::memory_order_relaxed);
        break;
    }
}

void TcSpriteFile::ForgetSources() {
    SourceCache& cache = Sources();
    std::lock_guard lock(cache.mutex);
    cache.buffers.clear();
    cache.bytes = 0;
    MemStats::Ram[MemStats::SPRITE_FILES].store(0, std::memory_order_relaxed);
}

struct InlineSourceScope {
    const TcSpriteFile* prev_file;
    const std::vector<uint8_t>* prev_bytes;
    InlineSourceScope(const TcSpriteFile* f, const std::vector<uint8_t>* b)
        : prev_file(TcSpriteFile::inline_file), prev_bytes(TcSpriteFile::inline_bytes) {
        TcSpriteFile::inline_file = f;
        TcSpriteFile::inline_bytes = b;
    }
    ~InlineSourceScope() {
        TcSpriteFile::inline_file = prev_file;
        TcSpriteFile::inline_bytes = prev_bytes;
    }
};

const Tc32Frame& TcSpriteFile::Pixels(int i) const {
    const Tc32Frame& f = frames[i];
    if (offsets.empty() || !(f.flags & FF_PRESENT) || !f.w || !f.h) return f;
    if (f.compression != COMP_NONE && f.compression != COMP_ZSTD) return f;

    const bool is_zstd = (f.compression == COMP_ZSTD);
    const size_t count = size_t(f.w) * f.h;
    const size_t raw_want = is_zstd ? FrameRawBytes(f) : 0;
    const size_t slice_bytes = is_zstd
        ? size_t(f.disk_size)
        : count * (((f.flags & FF_SHADOW) ? 1u : 4u) + ((f.flags & FF_HAS_ACCENT) != 0) + ((f.flags & FF_HAS_EMISSIVE) != 0));
    if (is_zstd && (slice_bytes == 0 || raw_want == 0 || raw_want > (64u << 20))) return f;

    const uint8_t* data = nullptr;
    std::ifstream stream;
    // Held while the planes are copied out, even if another thread lets the buffer go meanwhile.
    std::shared_ptr<const std::vector<uint8_t>> held;
    if (inline_file == this && inline_bytes != nullptr
        && offsets[i] <= inline_bytes->size() && slice_bytes <= inline_bytes->size() - offsets[i]) {
        data = inline_bytes->data() + offsets[i];
    } else {
        {
            SourceCache& cache = Sources();
            SourceStats& stats = SourceMetrics();
            std::lock_guard lock(cache.mutex);
            for (auto it = cache.buffers.begin(); it != cache.buffers.end(); ++it) {
                if (it->crc != payload_crc || it->path != path) continue;
                held = it->bytes;
                if (it != cache.buffers.begin()) cache.buffers.splice(cache.buffers.begin(), cache.buffers, it);
                break;
            }
            if (held) ++stats.hits;
            else ++stats.misses;
        }
        if (held && offsets[i] <= held->size() && slice_bytes <= held->size() - offsets[i]) {
            data = held->data() + offsets[i];
        } else {
            stream.open(path, std::ios::binary);
            uint32_t crc = 0;
            if (!stream.seekg(60).read(reinterpret_cast<char*>(&crc), sizeof(crc)) || crc != payload_crc || !stream.seekg(offsets[i])) return f;
        }
    }
    struct ScratchAccountGuard {
        ~ScratchAccountGuard() {
            const size_t new_cap = scratch.alpha.capacity() + scratch.rgba.capacity() + scratch.accent.capacity() + scratch.emissive.capacity()
                + zstd_raw.capacity() + zstd_comp.capacity();
            if (new_cap != scratch_cap) {
                SourceCache& cache = Sources();
                SourceStats& stats = SourceMetrics();
                std::lock_guard lock(cache.mutex);
                stats.scratch_bytes = static_cast<size_t>(std::max<int64_t>(0,
                    static_cast<int64_t>(stats.scratch_bytes) + static_cast<int64_t>(new_cap) - static_cast<int64_t>(scratch_cap)));
                scratch_cap = new_cap;
            }
        }
    } account_guard;
    if (is_zstd) {
        if (!data) {
            if (slice_bytes > (64u << 20)) return f;
            zstd_comp.resize(slice_bytes);
            if (!stream.read(reinterpret_cast<char*>(zstd_comp.data()), std::streamsize(slice_bytes))) return f;
            data = zstd_comp.data();
        }
        zstd_raw.resize(raw_want);
        if (!ZstdFile::Decompress_Exact(data, slice_bytes, zstd_raw.data(), raw_want)) return f;
        data = zstd_raw.data();
    }
    auto read = [&](std::vector<uint8_t>& plane, size_t size) {
        plane.resize(size);
        if (!size) return true;
        if (!data) return bool(stream.read(reinterpret_cast<char*>(plane.data()), std::streamsize(size)));
        std::memcpy(plane.data(), data, size);
        data += size;
        return true;
    };
    scratch.x = f.x;
    scratch.y = f.y;
    scratch.pivot_dx = f.pivot_dx;
    scratch.pivot_dy = f.pivot_dy;
    scratch.w = f.w;
    scratch.h = f.h;
    scratch.flags = f.flags;
    if (!read(scratch.alpha, (f.flags & FF_SHADOW) ? count : 0)
        || !read(scratch.rgba, (f.flags & FF_SHADOW) ? 0 : count * 4)
        || !read(scratch.accent, (f.flags & FF_HAS_ACCENT) ? count : 0)
        || !read(scratch.emissive, (f.flags & FF_HAS_EMISSIVE) ? count : 0)) return f;
    return scratch;
}

TcSpriteFile& TcSpriteFile::operator=(const TcSpriteFile& other) {
    if (this == &other) return *this;
    Tc32File::operator=(other);
    path.clear();
    offsets.clear();
    if (!other.offsets.empty()) {
        for (int i = 0; i < int(frames.size()); ++i) {
            const Tc32Frame& pixels = other.Pixels(i);
            Tc32Frame& f = frames[i];
            if (pixels.w && pixels.h && pixels.rgba.empty() && pixels.alpha.empty()) f.flags &= ~FF_PRESENT;
            f.disk_size = 0;
            f.compression = COMP_NONE;
            f.rgba = pixels.rgba;
            f.alpha = pixels.alpha;
            f.accent = pixels.accent;
            f.emissive = pixels.emissive;
        }
    }
    return *this;
}

struct TcSprite::ScaledCache {
    struct Job { const TcSprite* sprite; int index; int scale; bool sign_standin = false; size_t est_bytes = 0; };
    std::mutex mutex;
    std::condition_variable work, done;
    std::deque<Job> jobs;
    std::vector<std::thread> builders;
    WorkerHooks hooks;
    unsigned max_workers = 0;
    bool stop = false;
    std::list<ScaledFrame*> lru_on_page;
    std::list<ScaledFrame*> lru_unplaced;
    std::list<ScaledFrame*> lru_sign;
    uint64_t serial = 1;
    size_t bytes = 0;
    size_t sign_bytes = 0;
    size_t sign_pending_bytes = 0;
    size_t budget_override = 0;
    size_t sign_budget_override = 0;
    size_t peak_bytes = 0;
    size_t blocks_bytes = 0;
    uint64_t look_texels = 0, look_shape = 0, look_no = 0;
    uint64_t get_hits = 0, get_misses = 0, get_rebuilds = 0;
    uint64_t builds_draw = 0, builds_worker = 0, evictions = 0;
    uint64_t uploads_first = 0, uploads_reread_ram = 0, uploads_reread_rebuilt = 0;
    uint64_t plain_builds_draw = 0, plain_builds_worker = 0;
    uint64_t plain_uploads_first = 0, plain_uploads_reread = 0;

    void EnsureBuildersStarted() {
        if (builders.empty()) {
            stop = false;
            const unsigned count = (max_workers > 0u) ? max_workers : std::clamp(std::thread::hardware_concurrency() / 4, 1u, 8u);
            for (unsigned k = 0; k < count; ++k) builders.emplace_back(BuilderLoop);
        }
    }

    void Remove(ScaledFrame& item, std::vector<std::vector<TcTexel>>* deferred = nullptr) {
        const size_t cap_bytes = item.frame.texels.capacity() * sizeof(TcTexel);
        bytes -= cap_bytes;
        if (item.sign_standin) {
            sign_bytes = (sign_bytes >= cap_bytes) ? (sign_bytes - cap_bytes) : 0;
            lru_sign.erase(item.position);
            item.sign_standin = false;
        } else {
            (item.on_page ? lru_on_page : lru_unplaced).erase(item.position);
        }
        item.last_used = 0;
        item.on_page = false;
        item.uploaded_since_build = false;
        // The GPU atlas keys on the frame address, so only the texels may move.
        if (deferred) deferred->push_back(std::move(item.frame.texels));
        std::vector<TcTexel>().swap(item.frame.texels);
        MemStats::Ram[MemStats::SPRITE_SCALED].store(static_cast<int64_t>(bytes), std::memory_order_relaxed);
    }
};

TcSprite::ScaledCache& TcSprite::Cache() {
    static ScaledCache& cache = *new ScaledCache;
    return cache;
}

void TcSprite::NotePlainBytes(int64_t delta) {
    if (delta != 0) MemStats::Ram[MemStats::SPRITE_PLAIN].fetch_add(delta, std::memory_order_relaxed);
}

void TcSprite::SetWorkerHooks(WorkerHooks hooks, unsigned max_workers) {
    auto& cache = Cache();
    std::lock_guard lock(cache.mutex);
    cache.hooks = hooks;
    cache.max_workers = max_workers;
}

void TcSprite::SetBudgetForTests(size_t bytes) {
    auto& cache = Cache();
    std::lock_guard lock(cache.mutex);
    cache.budget_override = bytes;
}

void TcSprite::SetSignBudgetForTests(size_t bytes) {
    auto& cache = Cache();
    std::lock_guard lock(cache.mutex);
    cache.sign_budget_override = bytes;
}

size_t TcSprite::SignStandInBytes() {
    auto& cache = Cache();
    std::lock_guard lock(cache.mutex);
    return cache.sign_bytes;
}

void TcSprite::ClearOnPage() {
    auto& cache = Cache();
    std::lock_guard lock(cache.mutex);
    for (ScaledFrame* item : cache.lru_sign) item->on_page = false;
    if (cache.lru_on_page.empty()) return;
    for (ScaledFrame* item : cache.lru_on_page) item->on_page = false;
    cache.lru_unplaced.splice(cache.lru_unplaced.begin(), cache.lru_on_page);
    cache.lru_unplaced.sort([](const ScaledFrame* a, const ScaledFrame* b) { return a->last_used < b->last_used; });
}

TcSprite::~TcSprite() {
    if (frames_.empty() && frames_2x_.empty() && frames_4x_.empty()) return;
    int64_t plain_bytes = static_cast<int64_t>(frames_.capacity() * sizeof(TcFrameRT));
    for (const TcFrameRT& f : frames_) plain_bytes += static_cast<int64_t>(f.texels.capacity() * sizeof(TcTexel));
    auto& cache = Cache();
    std::unique_lock lock(cache.mutex);
    for (auto it = cache.jobs.begin(); it != cache.jobs.end(); ) {
        if (it->sprite == this) {
            if (it->sign_standin) {
                cache.sign_pending_bytes = (cache.sign_pending_bytes >= it->est_bytes) ? (cache.sign_pending_bytes - it->est_bytes) : 0;
            }
            it = cache.jobs.erase(it);
        } else {
            ++it;
        }
    }
    cache.done.wait(lock, [this] { return building_ == 0; });
    for (auto* frames : {&frames_2x_, &frames_4x_})
        for (auto& item : *frames)
            if (item.last_used) cache.Remove(item);
    NotePlainBytes(-plain_bytes);
}

void TcSprite::BeginFrame() {
    std::vector<std::vector<TcTexel>> freed;
    {
        auto& cache = Cache();
        std::lock_guard lock(cache.mutex);
        const size_t budget = cache.budget_override ? cache.budget_override : SystemBudget().scaled_bytes;
        const size_t sign_budget = cache.sign_budget_override ? cache.sign_budget_override : SystemBudget().sign_standin_bytes;
        ++cache.serial;
        size_t evicted_bytes = 0;
        size_t evicted_frames = 0;
        // Evict temporary 2x sign stand-in frames once idle (after their sheet takes over) or above the 48 MiB sign cap.
        while (!cache.lru_sign.empty()
               && evicted_bytes < CacheBudget::EVICT_BYTES_PER_FRAME
               && evicted_frames < CacheBudget::EVICT_FRAMES_PER_FRAME) {
            auto& oldest = *cache.lru_sign.front();
            const bool idle = (oldest.last_used + CacheBudget::SIGN_STANDIN_IDLE_FRAMES < cache.serial);
            const bool over = (cache.sign_bytes > sign_budget) && (oldest.last_used + 2u < cache.serial);
            if (!idle && !over) break;
            evicted_bytes += oldest.frame.texels.capacity() * sizeof(TcTexel);
            ++evicted_frames;
            cache.Remove(oldest, &freed);
            ++cache.evictions;
        }
        auto evict_from = [&](std::list<ScaledFrame*>& list) {
            while (cache.bytes > budget && !list.empty()
                   && evicted_bytes < CacheBudget::EVICT_BYTES_PER_FRAME
                   && evicted_frames < CacheBudget::EVICT_FRAMES_PER_FRAME) {
                auto& oldest = *list.front();
                if (oldest.last_used + CacheBudget::PROTECT_FRAMES >= cache.serial) break;
                evicted_bytes += oldest.frame.texels.capacity() * sizeof(TcTexel);
                ++evicted_frames;
                cache.Remove(oldest, &freed);
                ++cache.evictions;
            }
        };
        // Give frames back first that already lie in the GPU page, then those still waiting to be placed.
        evict_from(cache.lru_on_page);
        evict_from(cache.lru_unplaced);
    }
    // Destroy freed texel buffers outside cache.mutex so worker builders are not blocked during deallocation.
}

const TcFrameRT* TcSprite::GetFrame(int i) const {
    if (i < 0 || i >= (int)file.frames.size()) return nullptr;
    // Nearly every call: a frame built before, which never changes again.
    if (IsBuilt(i)) return &frames_[i];
    std::unique_lock lock(Cache().mutex);
    InitFrames();
    if (!built_[i].load(std::memory_order_relaxed)) Build(lock, i, 1, false);
    return &frames_[i];
}

TcSprite::Asking& TcSprite::AskingOf(int i, int scale) const {
    InitFrames();
    if (scale == 1) return asked_1x_[i];
    auto& frames = scale == 4 ? frames_4x_ : frames_2x_;
    if (frames.empty()) frames.resize(file.frames.size());
    return frames[i].asked;
}

void TcSprite::Build(std::unique_lock<std::mutex>& lock, int i, int scale, bool from_worker, bool as_sign_standin) const {
    auto& cache = Cache();
    Asking& asked = AskingOf(i, scale);
    if (asked == BUILDING) {
        cache.done.wait(lock, [&asked] { return asked != BUILDING; });
        return;
    }
    asked = BUILDING;
    ++building_;
    auto const run_work = from_worker ? cache.hooks.RunWork : nullptr;
    lock.unlock();
    TcFrameRT made;
    bool build_threw = false;
    try {
        if (run_work != nullptr) {
            auto fn = [&]() { BuildScaled(i, scale, made); };
            run_work([](void* ctx) { (*static_cast<decltype(&fn)>(ctx))(); }, &fn);
        } else {
            BuildScaled(i, scale, made);
        }
    } catch (...) {
        made = TcFrameRT{};
        build_threw = true;
    }
    const size_t new_blocks_cap = blocks.capacity() * sizeof(BlockStats);
    lock.lock();
    if (new_blocks_cap != blocks_cap) {
        cache.blocks_bytes = static_cast<size_t>(std::max<int64_t>(0,
            static_cast<int64_t>(cache.blocks_bytes) + static_cast<int64_t>(new_blocks_cap) - static_cast<int64_t>(blocks_cap)));
        blocks_cap = new_blocks_cap;
    }
    --building_;
    asked = (build_threw || ((file.frames[i].flags & FF_PRESENT) != 0 && !made.present)) ? FAILED : ASKED_NOT;
    if (scale == 1) {
        const size_t old_cap = frames_[i].texels.capacity();
        frames_[i] = std::move(made);
        NotePlainBytes(static_cast<int64_t>(frames_[i].texels.capacity() - old_cap) * static_cast<int64_t>(sizeof(TcTexel)));
        if (from_worker) ++cache.plain_builds_worker; else ++cache.plain_builds_draw;
        Publish(i);
    } else {
        ScaledFrame& item = (scale == 4 ? frames_4x_ : frames_2x_)[i];
        const bool was_built = item.ever_built;
        if (item.last_used) cache.Remove(item);
        item.frame = std::move(made);
        if (asked != FAILED) {
            item.on_page = false;
            const size_t cap_bytes = item.frame.texels.capacity() * sizeof(TcTexel);
            if (as_sign_standin && scale == 2) {
                item.sign_standin = true;
                item.position = cache.lru_sign.insert(cache.lru_sign.end(), &item);
                cache.sign_bytes += cap_bytes;
            } else {
                item.sign_standin = false;
                item.position = cache.lru_unplaced.insert(cache.lru_unplaced.end(), &item);
            }
            item.last_used = cache.serial;
            item.uploaded_since_build = false;
            item.ever_built = true;
            cache.bytes += cap_bytes;
            cache.peak_bytes = std::max(cache.peak_bytes, cache.bytes);
            MemStats::Ram[MemStats::SPRITE_SCALED].store(static_cast<int64_t>(cache.bytes), std::memory_order_relaxed);
            if (from_worker) ++cache.builds_worker;
            else {
                ++cache.builds_draw;
                if (was_built) ++cache.get_rebuilds;
            }
        }
    }
    cache.done.notify_all();
}

TcSprite::Held TcSprite::Look(int i, int scale, const TcFrameRT*& frame, bool refresh) const {
    frame = nullptr;
    if (i < 0 || i >= (int)file.frames.size()) return Held::NO;
    if (scale == 1) {
        if (!IsBuilt(i)) return Held::NO;
        frame = &frames_[i];
        return Held::TEXELS;
    }
    auto& cache = Cache();
    std::lock_guard lock(cache.mutex);
    auto& frames = scale == 4 ? frames_4x_ : frames_2x_;
    if (frames.empty() || frames[i].frame.w == 0) {
        ++cache.look_no;
        return Held::NO;
    }
    ScaledFrame& item = frames[i];
    frame = &item.frame;
    if (!item.last_used) {
        ++cache.look_shape;
        return Held::SHAPE;
    }
    // Only refresh frames not yet on the GPU page: frames already in the page are checked every draw for their
    // pointer alone and must age out of CPU RAM when no longer re-uploaded.
    if (refresh && !item.on_page && item.last_used != cache.serial) {
        auto& list = item.sign_standin ? cache.lru_sign : cache.lru_unplaced;
        list.splice(list.end(), list, item.position);
        item.last_used = cache.serial;
    }
    ++cache.look_texels;
    return Held::TEXELS;
}

bool TcSprite::Ask(int i, int scale, bool urgent) const {
    if (i < 0 || i >= (int)file.frames.size() || (scale == 1 && IsBuilt(i))) return false;
    auto& cache = Cache();
    std::lock_guard lock(cache.mutex);
    Asking& asked = AskingOf(i, scale);
    if (asked == FAILED || (scale != 1 && (scale == 4 ? frames_4x_ : frames_2x_)[i].last_used)) return false;
    if (asked != ASKED_NOT) return true;
    asked = ASKED;
    const ScaledCache::Job job = {this, i, scale, false, 0};
    if (urgent) cache.jobs.push_front(job); else cache.jobs.push_back(job);
    cache.EnsureBuildersStarted();
    cache.work.notify_one();
    return true;
}

bool TcSprite::AskSign2x(int i) const {
    if (ScaleFor(2) != 2 || i < 0 || i >= (int)file.frames.size()) return false;
    const Tc32Frame& f = file.frames[i];
    const int s = file.scale;
    if (!(f.flags & FF_PRESENT) || f.w == 0 || f.h == 0 || s <= 0) return false;
    const int lw = CeilDiv(f.x + f.w, s) - FloorDiv(f.x, s);
    const int lh = CeilDiv(f.y + f.h, s) - FloorDiv(f.y, s);
    if (lw <= 0 || lh <= 0) return false;
    const size_t est = size_t(lw * 2) * size_t(lh * 2) * sizeof(TcTexel);

    std::vector<std::vector<TcTexel>> freed;
    {
        auto& cache = Cache();
        std::lock_guard lock(cache.mutex);
        Asking& asked = AskingOf(i, 2);
        if (asked == FAILED || frames_2x_[i].last_used) return false;
        if (asked != ASKED_NOT) return true;
        const size_t sign_budget = cache.sign_budget_override ? cache.sign_budget_override : SystemBudget().sign_standin_bytes;
        if (est > sign_budget) return false;
        // Reclaim older sign stand-in frames first so active waiting signs stay inside the fixed 48 MiB RAM cap.
        while (cache.sign_bytes + cache.sign_pending_bytes + est > sign_budget && !cache.lru_sign.empty()) {
            auto& oldest = *cache.lru_sign.front();
            if (oldest.last_used + 2u >= cache.serial) break;
            cache.Remove(oldest, &freed);
            ++cache.evictions;
        }
        if (cache.sign_bytes + cache.sign_pending_bytes + est > sign_budget) return false;
        asked = ASKED;
        cache.sign_pending_bytes += est;
        const ScaledCache::Job job = {this, i, 2, true, est};
        cache.jobs.push_front(job);
        cache.EnsureBuildersStarted();
        cache.work.notify_one();
    }
    return true;
}

size_t TcSprite::Asked() {
    auto& cache = Cache();
    std::lock_guard lock(cache.mutex);
    return cache.jobs.size();
}

void TcSprite::BuilderLoop() {
    auto& cache = Cache();
    void (*on_start)(void) = nullptr;
    {
        std::lock_guard lock(cache.mutex);
        on_start = cache.hooks.OnStart;
    }
    if (on_start != nullptr) on_start();
    std::unique_lock lock(cache.mutex);
    while (true) {
        cache.work.wait(lock, [&cache] { return cache.stop || !cache.jobs.empty(); });
        if (cache.stop) return;
        const ScaledCache::Job job = cache.jobs.front();
        cache.jobs.pop_front();
        // The drawing thread may have built it itself meanwhile.
        if (job.sprite->AskingOf(job.index, job.scale) == ASKED) {
            job.sprite->Build(lock, job.index, job.scale, true, job.sign_standin);
        }
        if (job.sign_standin) {
            cache.sign_pending_bytes = (cache.sign_pending_bytes >= job.est_bytes) ? (cache.sign_pending_bytes - job.est_bytes) : 0;
        }
    }
}

void TcSprite::NoteUploaded(int i, int scale) const {
    if (i < 0 || i >= (int)file.frames.size()) return;
    auto& cache = Cache();
    std::lock_guard lock(cache.mutex);
    if (scale == 1) {
        if (i < (int)plain_uploaded_.size()) {
            if (plain_uploaded_[i] == 0) {
                plain_uploaded_[i] = 1;
                ++cache.plain_uploads_first;
            } else {
                ++cache.plain_uploads_reread;
            }
        }
        return;
    }
    auto& frames = scale == 4 ? frames_4x_ : frames_2x_;
    if (i >= (int)frames.size()) return;
    ScaledFrame& item = frames[i];
    if (item.upload_count == 0) ++cache.uploads_first;
    else if (item.uploaded_since_build) ++cache.uploads_reread_ram;
    else ++cache.uploads_reread_rebuilt;
    ++item.upload_count;
    item.uploaded_since_build = true;
    if (item.last_used) {
        if (item.sign_standin) {
            item.on_page = true;
            cache.lru_sign.splice(cache.lru_sign.end(), cache.lru_sign, item.position);
        } else if (!item.on_page) {
            cache.lru_on_page.splice(cache.lru_on_page.end(), cache.lru_unplaced, item.position);
            item.on_page = true;
        } else {
            cache.lru_on_page.splice(cache.lru_on_page.end(), cache.lru_on_page, item.position);
        }
        item.last_used = cache.serial;
    }
}

std::string TcSprite::StatsLine() {
    size_t src_bytes = 0, src_peak = 0, src_count = 0, scratch_bytes = 0;
    uint64_t src_hits = 0, src_misses = 0, src_evicts = 0;
    {
        auto& sc = TcSpriteFile::Sources();
        auto& ss = SourceMetrics();
        std::lock_guard lock(sc.mutex);
        src_bytes = sc.bytes;
        src_count = sc.buffers.size();
        src_peak = ss.peak_bytes;
        scratch_bytes = ss.scratch_bytes;
        src_hits = ss.hits;
        src_misses = ss.misses;
        src_evicts = ss.evictions;
    }
    auto& c = Cache();
    std::lock_guard lock(c.mutex);
    const int64_t plain_bytes = MemStats::Ram[MemStats::SPRITE_PLAIN].load(std::memory_order_relaxed);
    char buf[512];
    std::snprintf(buf, sizeof(buf),
        "files=%zuMB(peak=%zu n=%zu) src_hit=%llu/%llu ev=%llu | scaled=%zuMB(peak=%zu) ev=%llu look(tex=%llu shp=%llu no=%llu) get(hit=%llu miss=%llu rebld=%llu) bld(draw=%llu work=%llu) up24(first=%llu ram=%llu rebld=%llu) | plain=%lldMB bld1(draw=%llu work=%llu) up1(first=%llu re=%llu) | blocks=%zuMB scratch=%zuMB",
        src_bytes >> 20, src_peak >> 20, src_count,
        (unsigned long long)src_hits, (unsigned long long)(src_hits + src_misses), (unsigned long long)src_evicts,
        c.bytes >> 20, c.peak_bytes >> 20, (unsigned long long)c.evictions,
        (unsigned long long)c.look_texels, (unsigned long long)c.look_shape, (unsigned long long)c.look_no,
        (unsigned long long)c.get_hits, (unsigned long long)c.get_misses, (unsigned long long)c.get_rebuilds,
        (unsigned long long)c.builds_draw, (unsigned long long)c.builds_worker,
        (unsigned long long)c.uploads_first, (unsigned long long)c.uploads_reread_ram, (unsigned long long)c.uploads_reread_rebuilt,
        (long long)(plain_bytes >> 20), (unsigned long long)c.plain_builds_draw, (unsigned long long)c.plain_builds_worker,
        (unsigned long long)c.plain_uploads_first, (unsigned long long)c.plain_uploads_reread,
        c.blocks_bytes >> 20, scratch_bytes >> 20);
    return buf;
}

void TcSprite::ResetStats() {
    {
        auto& sc = TcSpriteFile::Sources();
        auto& ss = SourceMetrics();
        std::lock_guard lock(sc.mutex);
        ss.peak_bytes = sc.bytes;
        ss.hits = ss.misses = ss.evictions = 0;
    }
    auto& c = Cache();
    std::lock_guard lock(c.mutex);
    c.peak_bytes = c.bytes;
    c.look_texels = c.look_shape = c.look_no = 0;
    c.get_hits = c.get_misses = c.get_rebuilds = 0;
    c.builds_draw = c.builds_worker = c.evictions = 0;
    c.uploads_first = c.uploads_reread_ram = c.uploads_reread_rebuilt = 0;
    c.plain_builds_draw = c.plain_builds_worker = 0;
    c.plain_uploads_first = c.plain_uploads_reread = 0;
}

void TcSprite::StopBuilding() {
    auto& cache = Cache();
    std::vector<std::thread> builders;
    {
        std::lock_guard lock(cache.mutex);
        cache.stop = true;
        for (const ScaledCache::Job& job : cache.jobs) job.sprite->AskingOf(job.index, job.scale) = ASKED_NOT;
        cache.jobs.clear();
        cache.sign_pending_bytes = 0;
        builders.swap(cache.builders);
    }
    cache.work.notify_all();
    for (std::thread& builder : builders) builder.join();
}

void TcSprite::Prebuild(int i) const {
    if (i < 0 || i >= (int)file.frames.size()) return;
    InitFrames();
    if (built_[i].load(std::memory_order_relaxed)) return;
    const size_t old_cap = frames_[i].texels.capacity();
    BuildScaled(i, 1, frames_[i]);
    NotePlainBytes(static_cast<int64_t>(frames_[i].texels.capacity() - old_cap) * static_cast<int64_t>(sizeof(TcTexel)));
    Publish(i);
}

const TcFrameRT* TcSprite::GetFrameScaled(int i, int target_scale, int* out_scale) const {
    if (out_scale) *out_scale = 1;
    if (i < 0 || i >= (int)file.frames.size()) return nullptr;
    const int eff = ScaleFor(target_scale);
    if (eff == 1) return GetFrame(i);

    auto& cache = Cache();
    std::unique_lock lock(cache.mutex);
    AskingOf(i, eff);   // Sizes the list.
    auto& item = (eff == 4 ? frames_4x_ : frames_2x_)[i];
    if (!item.last_used) {
        ++cache.get_misses;
        Build(lock, i, eff, false);
        if (!item.last_used) return nullptr;
    } else {
        ++cache.get_hits;
        if (item.last_used != cache.serial) {
            auto& list = item.sign_standin ? cache.lru_sign : (item.on_page ? cache.lru_on_page : cache.lru_unplaced);
            list.splice(list.end(), list, item.position);
        }
    }
    item.last_used = cache.serial;
    if (out_scale) *out_scale = eff;
    return &item.frame;
}

void TcSprite::BuildScaled(int i, int eff_scale, TcFrameRT& o) const {
    const Tc32Frame& f = file.frames[i];
    o = TcFrameRT();
    if (!(f.flags & FF_PRESENT)) return;  // legacy fallback
    o.present = true;
    o.shadow = (f.flags & FF_SHADOW) != 0;
    const int s = file.scale;
    if (f.w == 0 || f.h == 0 || s <= 0 || eff_scale <= 0 || (s % eff_scale) != 0) return;
    const Tc32Frame& pixels = file.Pixels(i);
    if (pixels.rgba.empty() && pixels.alpha.empty()) { o.present = false; return; }
    const int div = s / eff_scale;
    const bool has_acc = (f.flags & FF_HAS_ACCENT) != 0, has_emi = (f.flags & FF_HAS_EMISSIVE) != 0;
    const bool hard_shadow = o.shadow && !file.SoftShadows();
    o.panes = has_emi && (f.flags & FF_PANES) != 0;
    o.neon = has_emi && (f.flags & FF_NEON) != 0;

    auto texel_at = [&](int tx, int ty, int& r, int& g, int& b, int& a, int& acc, int& emi) {
        size_t p = (size_t)ty * f.w + tx;
        if (o.shadow) { r = g = b = 0; a = pixels.alpha[p]; acc = emi = 0; return; }
        r = pixels.rgba[p * 4]; g = pixels.rgba[p * 4 + 1]; b = pixels.rgba[p * 4 + 2]; a = pixels.rgba[p * 4 + 3];
        acc = has_acc ? pixels.accent[p] : 0;
        emi = has_emi ? pixels.emissive[p] : 0;
    };

    int px = FloorDiv(f.x + f.pivot_dx, s), py = FloorDiv(f.y + f.pivot_dy, s);
    int lx0 = FloorDiv(f.x, s), ly0 = FloorDiv(f.y, s);
    int lx1 = CeilDiv(f.x + f.w, s), ly1 = CeilDiv(f.y + f.h, s);
    o.x = px;
    o.y = py;
    o.w = (lx1 - lx0) * eff_scale;
    o.h = (ly1 - ly0) * eff_scale;
    o.source = {&file, i};
    o.file = &file;
    o.owner = this;
    o.scale = s;
    o.built_scale = static_cast<uint8_t>(eff_scale);
    o.source_dx = f.x - lx0 * s;
    o.source_dy = f.y - ly0 * s;
    o.texels.assign((size_t)o.w * o.h, TcTexel());
    const long area = (long)div * div;
    if (o.shadow || div <= 1) {
        for (int y = 0; y < o.h; ++y)
            for (int x = 0; x < o.w; ++x) {
                long sr = 0, sg = 0, sb = 0, sa = 0, sacc = 0, semi = 0;
                for (int dy = 0; dy < div; ++dy)
                    for (int dx = 0; dx < div; ++dx) {
                        int tx = lx0 * s + x * div + dx - f.x, ty = ly0 * s + y * div + dy - f.y;
                        if (tx < 0 || ty < 0 || tx >= f.w || ty >= f.h) continue;
                        int r, g, b, a, acc, emi;
                        texel_at(tx, ty, r, g, b, a, acc, emi);
                        sr += (long)r * a; sg += (long)g * a; sb += (long)b * a; sa += a;
                        sacc += (long)acc * a; semi += (long)emi * a;
                    }
                TcTexel& t = o.texels[(size_t)y * o.w + x];
                if (sa == 0) continue;
                t.r = (uint8_t)((sr + sa / 2) / sa);
                t.g = (uint8_t)((sg + sa / 2) / sa);
                t.b = (uint8_t)((sb + sa / 2) / sa);
                t.a = (uint8_t)((sa + area / 2) / area);
                if (o.shadow) t.r = t.a;
                if (hard_shadow && t.a != 0) t.a = 255;
                t.accent = (uint8_t)((sacc + sa / 2) / sa);
                t.emissive = (uint8_t)((semi + sa / 2) / sa);
                if (t.a != 0 && t.a != 255) o.partial_alpha = true;
            }
    } else {
        // Ring-free, premultiplied-alpha-safe, min/max-clamped detail-preserving reduction (4x->1x, 4x->2x).
        // Pass 1 computes per-block premultiplied box sums, center-weighted RGB, and exact [min, max] bounds
        // over non-transparent source texels; Pass 2 applies a 3x3 premultiplied unsharp detail lift strictly
        // clamped per channel to each block's [min, max] so zero ringing halos or alpha fringes can occur.
        blocks.assign((size_t)o.w * o.h, BlockStats{});
        auto core_w = [div](int d) -> int {
            if (div >= 4) return (d > 0 && d < div - 1) ? 2 : 1;
            return 1;
        };
        for (int y = 0; y < o.h; ++y)
            for (int x = 0; x < o.w; ++x) {
                BlockStats& bs = blocks[(size_t)y * o.w + x];
                int64_t wr = 0, wg = 0, wb = 0, wa = 0, wacc = 0, wemi = 0;
                for (int dy = 0; dy < div; ++dy) {
                    const int wy = core_w(dy);
                    const int ty = ly0 * s + y * div + dy - f.y;
                    if (ty < 0 || ty >= f.h) continue;
                    for (int dx = 0; dx < div; ++dx) {
                        const int tx = lx0 * s + x * div + dx - f.x;
                        if (tx < 0 || tx >= f.w) continue;
                        int r, g, b, a, acc, emi;
                        texel_at(tx, ty, r, g, b, a, acc, emi);
                        if (a == 0) continue;
                        bs.box_r += (int64_t)r * a;
                        bs.box_g += (int64_t)g * a;
                        bs.box_b += (int64_t)b * a;
                        bs.box_a += a;
                        const int64_t w = (int64_t)(core_w(dx) * wy) * a;
                        wr += (int64_t)r * w;
                        wg += (int64_t)g * w;
                        wb += (int64_t)b * w;
                        wa += w;
                        wacc += (int64_t)acc * w;
                        wemi += (int64_t)emi * w;
                        if (r < bs.min_r) bs.min_r = (uint8_t)r;
                        if (r > bs.max_r) bs.max_r = (uint8_t)r;
                        if (g < bs.min_g) bs.min_g = (uint8_t)g;
                        if (g > bs.max_g) bs.max_g = (uint8_t)g;
                        if (b < bs.min_b) bs.min_b = (uint8_t)b;
                        if (b > bs.max_b) bs.max_b = (uint8_t)b;
                    }
                }
                TcTexel& t = o.texels[(size_t)y * o.w + x];
                if (bs.box_a == 0) continue;
                bs.core_r = (float)((double)wr / (double)wa);
                bs.core_g = (float)((double)wg / (double)wa);
                bs.core_b = (float)((double)wb / (double)wa);
                t.r = (uint8_t)std::clamp((int)(bs.core_r + 0.5f), (int)bs.min_r, (int)bs.max_r);
                t.g = (uint8_t)std::clamp((int)(bs.core_g + 0.5f), (int)bs.min_g, (int)bs.max_g);
                t.b = (uint8_t)std::clamp((int)(bs.core_b + 0.5f), (int)bs.min_b, (int)bs.max_b);
                t.a = (uint8_t)((bs.box_a + area / 2) / area);
                t.accent = (uint8_t)((wacc + wa / 2) / wa);
                t.emissive = (uint8_t)((wemi + wa / 2) / wa);
                if (t.a != 0 && t.a != 255) o.partial_alpha = true;
            }
        const float sharp = (div >= 4) ? 0.35f : 0.28f;
        for (int y = 0; y < o.h; ++y)
            for (int x = 0; x < o.w; ++x) {
                const BlockStats& bs = blocks[(size_t)y * o.w + x];
                if (bs.box_a == 0) continue;
                if (bs.min_r == bs.max_r && bs.min_g == bs.max_g && bs.min_b == bs.max_b) continue;
                int64_t nr = 0, ng = 0, nb = 0, na = 0;
                for (int oy = -1; oy <= 1; ++oy) {
                    const int ny = y + oy;
                    if (ny < 0 || ny >= o.h) continue;
                    const int wy = (oy == 0) ? 2 : 1;
                    for (int ox = -1; ox <= 1; ++ox) {
                        const int nx = x + ox;
                        if (nx < 0 || nx >= o.w) continue;
                        const BlockStats& nb_bs = blocks[(size_t)ny * o.w + nx];
                        if (nb_bs.box_a == 0) continue;
                        const int64_t kw = (int64_t)(((ox == 0) ? 2 : 1) * wy);
                        nr += nb_bs.box_r * kw;
                        ng += nb_bs.box_g * kw;
                        nb += nb_bs.box_b * kw;
                        na += nb_bs.box_a * kw;
                    }
                }
                if (na == 0) continue;
                const float inv_na = 1.0f / (float)na;
                const float sr_c = bs.core_r + sharp * (bs.core_r - (float)nr * inv_na);
                const float sg_c = bs.core_g + sharp * (bs.core_g - (float)ng * inv_na);
                const float sb_c = bs.core_b + sharp * (bs.core_b - (float)nb * inv_na);
                TcTexel& t = o.texels[(size_t)y * o.w + x];
                t.r = (uint8_t)(std::clamp(sr_c, (float)bs.min_r, (float)bs.max_r) + 0.5f);
                t.g = (uint8_t)(std::clamp(sg_c, (float)bs.min_g, (float)bs.max_g) + 0.5f);
                t.b = (uint8_t)(std::clamp(sb_c, (float)bs.min_b, (float)bs.max_b) + 0.5f);
            }
    }
    o.narrow_rim = o.shadow && !hard_shadow && eff_scale == 1 && HasNarrowRim(o);
    if (blocks.capacity() * sizeof(BlockStats) > (1u << 20)) {
        std::vector<BlockStats>().swap(blocks);
    }
    TcSpriteFile::TrimScratch();
}

TcRegistry& TcRegistry::Instance() {
    // Never destroyed: the game gives its art back at exit, when the statics of this file are gone.
    static TcRegistry& inst = *new TcRegistry;
    return inst;
}

void TcRegistry::ResetForTests() {
    std::lock_guard lock(mutex_);
    StopWorker();
    NewEpoch();
    TcSpriteFile::ForgetSources();
    TcSpriteFile::SetBudgetForTests(0);
    TcSprite::SetBudgetForTests(0);
    TcSprite::SetSignBudgetForTests(0);
    TcSprite::ClearOnPage();
    TcSprite::ResetStats();
    loaded_ = rejected_ = 0; last_message_.clear(); last_rejection_.clear();
    entries_.clear(); plain_files_.clear(); dropped_.clear(); refused_.clear(); hd_files_.clear(); sprites_.clear(); stubs_.clear(); wearer_.reset();
    hd_retries_.clear();
    NoteAny();
    kept_theater_ = NOT_YET;
    kept_hd_ = true;
}

TcRegistry::~TcRegistry() {
    StopWorker();
}

// Stops the background reader and waits for it; what it had not finished is dropped. The next FindForDraw starts it again.
void TcRegistry::StopWorker() {
    {
        std::lock_guard queue(async_mutex_);
        async_stop_ = true;
        async_todo_.clear();
    }
    async_wake_.notify_all();
    async_done_cv_.notify_all();
    if (async_worker_.joinable()) async_worker_.join();
    std::vector<std::unique_ptr<AsyncJob>> done;
    {
        std::lock_guard queue(async_mutex_);
        done.swap(async_done_);
        ClearDone();
        async_stop_ = false;
    }
    // Whatever waited on those reads asks again.
    for (auto& entry : entries_) entry.second.pending = 0;
    inflight_.clear();
}

void TcRegistry::WorkerLoop() {
    WorkerHooks hooks;
    {
        std::lock_guard queue(async_mutex_);
        hooks = async_hooks_;
    }
    if (hooks.OnStart != nullptr) hooks.OnStart();
    std::unique_lock queue(async_mutex_);
    for (;;) {
        async_wake_.wait(queue, [this] { return async_stop_ || !async_todo_.empty(); });
        if (async_stop_) return;
        std::unique_ptr<AsyncJob> job = std::move(async_todo_.front());
        async_todo_.pop_front();
        auto const run_work = async_hooks_.RunWork;
        queue.unlock();
        try {
            if (run_work != nullptr) {
                auto fn = [&]() { ReadAsync(*job); };
                run_work([](void* ctx) { (*static_cast<decltype(&fn)>(ctx))(); }, &fn);
            } else {
                ReadAsync(*job);
            }
        } catch (...) {
            // Nothing thrown here may end the game: what was not finished is read again (a bounded number of times, PollAsync).
            for (AsyncFile& f : job->files) {
                if (f.sprite) continue;
                f.found = false;
                f.transient = true;
            }
        }
        queue.lock();
        async_done_.push_back(std::move(job));
        NoteDone();
        async_done_cv_.notify_all();
    }
}

// On the background reader: reads, checks and parses the files of a job into sprites of its own. Touches nothing of the registry.
void TcRegistry::ReadAsync(AsyncJob& job) {
    constexpr std::streamoff most = 256 * 1024 * 1024;  // As the engine's loose reader: a larger file is not a sidecar.
    // A file that could not be opened or read is transient (locked by another program, being written) and tried again; bytes
    // read that do not parse are a broken file, never asked for again.
    auto read = [&](AsyncFile& f) {
        std::vector<uint8_t> bytes;
        {
            std::ifstream in(f.path, std::ios::binary | std::ios::ate);
            if (!in) { f.transient = true; return; }
            const std::streamoff end = in.tellg();
            if (end < 0) { f.transient = true; return; }
            if (end == 0 || end > most) return;    // Not a sidecar.
            bytes.resize(static_cast<size_t>(end));
            in.seekg(0, std::ios::beg);
            if (!in.read(reinterpret_cast<char*>(bytes.data()), end)) { f.transient = true; return; }
        }
        f.found = true;
        auto sp = std::make_unique<TcSprite>();
        sp->file.path = f.path;
        sp->file.shadow_only = f.shadow_only;
        sp->file.no_source_cache = f.no_source_cache;
        if (!sp->file.Parse(bytes.data(), bytes.size(), f.error, &sp->file.offsets)) return;
        std::memcpy(&sp->file.payload_crc, bytes.data() + 60, sizeof(sp->file.payload_crc));
        sp->name = f.side;
        if (f.shadow_only) {
            // 3D model draws the body: never cache the raw file in SourceCache; prebuild frame 0 on form 0
            // (plant glow scan) and the shadow frame straight from in-memory bytes, then let the raw file go.
            const int n = (int)sp->file.frames.size();
            const bool is_first = (&f == &job.files.front());
            const int hint = is_first ? job.frame_hint : -1;
            const int sh_hint = (hint >= 0) ? ((hint >= n / 2) ? hint : (n >= 2 ? hint + n / 2 : -1)) : -1;
            const int sh0 = (n >= 2) ? (n / 2) : -1;
            const int body0 = is_first ? 0 : -1;
            InlineSourceScope inline_src(&sp->file, &bytes);
            for (const int i : {body0, sh_hint, sh0})
                if (i >= 0 && i < n && (sp->file.frames[i].flags & FF_PRESENT) != 0) sp->Prebuild(i);
        } else if (f.no_source_cache) {
            // Build-ups and unplaced read-ahead files stay out of SourceCache; prebuild 1x frames from in-memory bytes.
            if (&f == &job.files.front()) {
                const int n = (int)sp->file.frames.size();
                const int hint = job.frame_hint;
                InlineSourceScope inline_src(&sp->file, &bytes);
                for (const int i : {hint, (hint >= 0 && hint < n / 2) ? hint + n / 2 : -1, 0, n / 2})
                    if (i >= 0 && i < n && (sp->file.frames[i].flags & FF_PRESENT) != 0) sp->Prebuild(i);
            }
        } else {
            sp->file.Remember(std::move(bytes));   // Over SOURCE_FILE_BYTES the bytes go: frames are read from the file then.
            if (&f == &job.files.front()) {
                // The frame being drawn, its shadow, and the first frame and its shadow, while the file is in memory.
                const int n = (int)sp->file.frames.size();
                const int hint = job.frame_hint;
                for (const int i : {hint, (hint >= 0 && hint < n / 2) ? hint + n / 2 : -1, 0, n / 2})
                    if (i >= 0 && i < n && (sp->file.frames[i].flags & FF_PRESENT) != 0) sp->Prebuild(i);
            }
        }
        f.sprite = std::move(sp);
    };
    for (AsyncFile& f : job.files) {
        try {
            read(f);
        } catch (...) {
            // Out of memory, most likely: this file is read again later, the others of the job go on.
            f.sprite.reset();
            f.found = false;
            f.transient = true;
        }
    }
}

uint64_t TcRegistry::Enqueue(std::vector<std::pair<std::string, std::string>>&& files, int frame_hint, bool plain, bool shadow_only, bool no_source_cache) {
    const auto known = inflight_.find(files.front().first);
    if (known != inflight_.end()) return known->second;
    auto job = std::make_unique<AsyncJob>();
    job->id = ++next_job_;
    job->epoch = release_epoch_;
    job->frame_hint = frame_hint;
    for (auto& file : files) {
        if (!job->files.empty() && inflight_.count(file.first) != 0) continue;  // Another job reads it.
        inflight_[file.first] = job->id;
        AsyncFile f;
        f.side = std::move(file.first);
        f.path = std::move(file.second);
        f.plain = plain;
        f.shadow_only = shadow_only;
        f.no_source_cache = no_source_cache;
        job->files.push_back(std::move(f));
    }
    const uint64_t id = job->id;
    {
        std::lock_guard queue(async_mutex_);
        if (frame_hint < 0) async_todo_.push_back(std::move(job));
        else async_todo_.push_front(std::move(job));
        StartWorker();
    }
    async_wake_.notify_one();
    return id;
}

void TcRegistry::PutFirst(uint64_t job) {
    std::lock_guard queue(async_mutex_);
    const auto waiting = std::find_if(async_todo_.begin(), async_todo_.end(), [job](const auto& other) { return other->id == job; });
    if (waiting != async_todo_.end()) std::rotate(async_todo_.begin(), waiting, waiting + 1);
}

void TcRegistry::PollAsync() {
    std::vector<std::unique_ptr<AsyncJob>> done;
    {
        std::lock_guard queue(async_mutex_);
        done.swap(async_done_);
        ClearDone();
    }
    if (done.empty()) return;
    std::lock_guard lock(mutex_);
    for (auto& job : done) {
        for (auto it = inflight_.begin(); it != inflight_.end();) {
            if (it->second == job->id) it = inflight_.erase(it);
            else ++it;
        }
        // Art given back meanwhile (ReleaseHd, Release, ResetForTests): its files are not taken in, they are asked for again.
        if (job->epoch == release_epoch_) {
            for (AsyncFile& f : job->files) {
                if (f.plain) {
                    // One that failed is left to ReadFirst, which says why.
                    LookFiles looks;
                    const std::string stem = f.side.substr(0, f.side.rfind('.'));
                    if (!f.sprite || plain_files_.count(stem) != 0) continue;
                    ++loaded_;
                    last_message_ = f.side + ": loaded";
                    looks.sprites.push_back(std::move(f.sprite));
                    plain_files_.emplace(stem, std::move(looks));
                    continue;
                }
                if (hd_files_.count(f.side) != 0) continue;    // Read meanwhile (Find, OnShpRetrieved).
                if (!f.sprite) {
                    if (f.transient) {
                        // Not opened or read this time: asked for again by the next draw, up to HD_READ_TRIES reads.
                        if (++hd_retries_[f.side] < HD_READ_TRIES) continue;
                        Log(f.side + ": could not be read, not used");
                    } else if (f.found) {
                        Reject(f.side + ": " + f.error, std::string());
                    }
                    hd_retries_.erase(f.side);
                    hd_files_.emplace(f.side, -1);              // Not asked for again: it could not be used.
                    continue;
                }
                hd_retries_.erase(f.side);
                ++loaded_;
                last_message_ = f.side + ": loaded";
                sprites_.push_back(std::move(f.sprite));
                hd_files_.emplace(f.side, (int)sprites_.size() - 1);
            }
        }
        // An address freed or holding another file meanwhile has a fresh entry, which waits on no job.
        for (auto& entry : entries_)
            if (entry.second.pending == job->id) entry.second.pending = 0;
    }
}

bool TcRegistry::IsPending(const void* shp_mem) const {
    std::lock_guard lock(mutex_);
    const auto it = entries_.find(shp_mem);
    return it != entries_.end() && it->second.pending != 0;
}

bool TcRegistry::WaitPending(const void* shp_mem, int max_ms) {
    if (shp_mem == nullptr) return true;
    int const wait_ms = std::max(max_ms, 1);
    for (int step = 0; step < 64; ++step) {
        PollAsyncIfDone();
        uint64_t pending_id = 0;
        {
            std::lock_guard lock(mutex_);
            const auto it = entries_.find(shp_mem);
            if (it == entries_.end() || it->second.pending == 0) return true;
            pending_id = it->second.pending;
            if (it->second.hurried != pending_id) {
                it->second.hurried = pending_id;
                PutFirst(pending_id);
            }
        }
        std::unique_lock queue(async_mutex_);
        if (has_completed_async_.load(std::memory_order_acquire)) continue;
        if (async_stop_ || !async_worker_.joinable()) return false;
        bool const woke = async_done_cv_.wait_for(queue, std::chrono::milliseconds(wait_ms), [this] {
            return async_stop_ || has_completed_async_.load(std::memory_order_acquire);
        });
        if (!woke) return false;
    }
    PollAsyncIfDone();
    return !IsPending(shp_mem);
}

static bool SameName(const char* a, const char* b) {
    while (*a != '\0' && std::toupper((unsigned char)*a) == std::toupper((unsigned char)*b)) { ++a; ++b; }
    return *a == *b;
}

static std::string Upper(std::string text) {
    for (char& c : text) c = (char)std::toupper((unsigned char)c);
    return text;
}

// "e1.shp" -> "E1", what its plain sidecars are named after; empty for anything that is not an SHP.
static std::string StemOf(const std::string& file) {
    const size_t dot = file.rfind('.');
    if (dot == std::string::npos || !SameName(file.c_str() + dot, ".SHP")) return std::string();
    return Upper(file.substr(0, dot));
}

bool TcRegistry::KnowsPlain(const std::string& shp) const {
    std::lock_guard lock(mutex_);
    const std::string stem = StemOf(shp);
    return stem.empty() || plain_files_.count(stem) != 0 || refused_.count(stem) != 0 || inflight_.count(LookFile(stem, 0)) != 0;
}

bool TcRegistry::ReadAheadHd(const std::string& shp, int theater) {
    PollAsyncIfDone();
    std::lock_guard lock(mutex_);
    if (locate_ == nullptr || !hd_reader_ || refused_.count(StemOf(shp)) != 0) return false;
    for (const std::string& side : HdNames(Upper(shp), theater)) {
        const auto it = hd_files_.find(side);
        if (it != hd_files_.end()) {
            if (it->second < 0) continue;   // It could not be used.
            return true;
        }
        std::vector<std::pair<std::string, std::string>> files;
        std::string path;
        if (!locate_(side.c_str(), path)) continue;
        files.emplace_back(side, std::move(path));
        UnreadForms(side, nullptr, files);
        Enqueue(std::move(files), -1, false, false, true);
        return true;
    }
    return false;
}

void TcRegistry::ReadAhead(const std::string& shp, const std::string& path) {
    std::lock_guard lock(mutex_);
    const std::string stem = StemOf(shp);
    if (KnowsPlain(shp)) return;
    std::vector<std::pair<std::string, std::string>> files;
    files.emplace_back(LookFile(stem, 0), path);
    Enqueue(std::move(files), -1, true, false, true);
}

const TcRegistry::Entry* TcRegistry::Settled(const void* shp_mem) {
    auto it = entries_.find(shp_mem);
    if (it == entries_.end()) return nullptr;
    if (!it->second.settled) Settle(it->second, shp_mem);
    return &it->second;
}

const TcSprite* TcRegistry::Find(const void* shp_mem, bool hd, int theater, int form) {
    std::lock_guard lock(mutex_);
    auto it = entries_.find(shp_mem);
    if (it == entries_.end()) return nullptr;
    Entry& e = it->second;
    if (hd && e.theater != theater) BindHd(e, shp_mem, theater);
    if (hd && e.hd >= 0) {
        const int further = form > 0 ? form % (1 + (int)e.forms.size()) : 0;
        return sprites_[further > 0 ? e.forms[further - 1] : e.hd].get();
    }
    if (!e.settled) Settle(e, shp_mem);
    if (!e.looks) return nullptr;
    return e.looks->sprites[wearer_ ? LookOf(*wearer_, e.Count()) : 0].get();
}

const TcSprite* TcRegistry::FindForDraw(const void* shp_mem, bool hd, int theater, int form, int frame_hint) {
    // What the background reader finished is taken in here too, not only at the start of a GPU frame (Tc32_Release_Unused).
    PollAsyncIfDone();
    std::lock_guard lock(mutex_);
    auto it = entries_.find(shp_mem);
    if (it == entries_.end()) return nullptr;
    Entry& e = it->second;
    if (hd && e.theater != theater) {
        // Only art not looked up yet is read in the background; another theatre's binding is redone as Find does.
        if (locate_ != nullptr && e.theater == NOT_YET) {
            if (BindHdAsync(e, shp_mem, theater, frame_hint)) return nullptr;  // The 8-bit frame meanwhile.
        } else {
            BindHd(e, shp_mem, theater);
        }
    }
    if (hd && e.hd >= 0) {
        const int further = form > 0 ? form % (1 + (int)e.forms.size()) : 0;
        return sprites_[further > 0 ? e.forms[further - 1] : e.hd].get();
    }
    if (!e.settled) {
        if (WaitsForPlain(e, frame_hint)) return nullptr;
        Settle(e, shp_mem);
    }
    if (!e.looks) return nullptr;
    return e.looks->sprites[wearer_ ? LookOf(*wearer_, e.Count()) : 0].get();
}

// One that fails is not taken in (PollAsync): the next draw settles the entry, which reads it at once and says why.
bool TcRegistry::WaitsForPlain(Entry& e, int frame_hint) {
    if (e.mixed || inflight_.empty()) return false;
    const std::string stem = StemOf(e.file);
    if (stem.empty()) return false;
    const auto reading = inflight_.find(LookFile(stem, 0));
    if (reading == inflight_.end()) return false;
    e.pending = reading->second;
    if (frame_hint >= 0 && e.hurried != e.pending) {
        e.hurried = e.pending;
        PutFirst(e.pending);
    }
    return true;
}

// Walks HdNames as BindHd does, but where BindHd would read a file it queues the read instead. Nothing here looks at the disk:
// the locator answers from a list, and BindHd at the end only meets files read already or that the locator does not know (for
// which the HD reader, answering from the same list, finds nothing either).
bool TcRegistry::BindHdAsync(Entry& e, const void* shp_mem, int theater, int frame_hint) {
    if (e.pending != 0) {
        if (frame_hint >= 0 && e.hurried != e.pending) {
            e.hurried = e.pending;
            PutFirst(e.pending);
        }
        return true;
    }
    if (hd_reader_ && refused_.count(StemOf(e.name)) == 0) {
        for (const std::string& side : HdNames(e.name, theater)) {
            const auto it = hd_files_.find(side);
            std::vector<std::pair<std::string, std::string>> files;
            if (it == hd_files_.end()) {
                std::string path;
                if (!locate_(side.c_str(), path)) continue;  // No such file.
                files.emplace_back(side, std::move(path));
                UnreadForms(side, nullptr, files);
            } else {
                if (it->second < 0 || !Matches(*sprites_[it->second], shp_mem)) continue;
                UnreadForms(side, shp_mem, files);
                if (files.empty()) break;   // BindHd binds this one from memory.
            }
            e.pending = Enqueue(std::move(files), frame_hint, false, e.shadow_only, e.no_source_cache);
            return true;
        }
    }
    BindHd(e, shp_mem, theater);
    return false;
}

// As far as BindForms would go: up to the first form that is missing or, of those read already, does not fit (unknown with no
// shp_mem). Forms being read by another job are left to it.
void TcRegistry::UnreadForms(const std::string& side, const void* shp_mem, std::vector<std::pair<std::string, std::string>>& files) {
    for (int form = 1; form < MAX_FORMS; ++form) {
        const std::string name = FormName(side, form);
        if (name.empty()) return;
        const auto it = hd_files_.find(name);
        if (it != hd_files_.end()) {
            if (it->second < 0 || (shp_mem != nullptr && !Matches(*sprites_[it->second], shp_mem))) return;
            continue;
        }
        std::string path;
        if (!locate_(name.c_str(), path)) return;
        files.emplace_back(name, std::move(path));
    }
}

int TcRegistry::Looks(const void* shp_mem) {
    std::lock_guard lock(mutex_);
    const Entry* const e = Settled(shp_mem);
    return e ? e->Count() : 0;
}

int TcRegistry::LookFileOf(const void* shp_mem, uint32_t object) {
    std::lock_guard lock(mutex_);
    const Entry* const e = Settled(shp_mem);
    if (!e || !e->looks) return 0;
    return e->looks->sprites[LookOf(object, e->Count())]->look;
}

void TcRegistry::KeepFirstLook(const void* shp_mem) {
    std::lock_guard lock(mutex_);
    auto it = entries_.find(shp_mem);
    if (it != entries_.end()) it->second.first_only = true;
}

void TcRegistry::Settle(Entry& e, const void* shp_mem) {
    e.settled = true;
    e.pending = 0;      // Settled now; a background read it waited on is superseded.
    e.looks = nullptr;
    const std::string stem = StemOf(e.file);
    if (stem.empty() || !reader_ || refused_.count(StemOf(e.name)) != 0) return;
    LookFiles& looks = ReadFirst(stem, e.mixed, e.shadow_only, e.no_source_cache);
    if (looks.sprites.empty() || !Fits(*looks.sprites[0], looks.sprites[0]->name, shp_mem)) return;
    if (!looks.searched) ReadFurther(stem, e.mixed, looks, e.shadow_only, e.no_source_cache);
    e.looks = &looks;
}

TcRegistry::LookFiles& TcRegistry::ReadFirst(const std::string& stem, bool mixed, bool shadow_only, bool no_source_cache) {
    // A file missing beside the exe may still be in a MIX file.
    auto const [it, is_new] = plain_files_.try_emplace(mixed ? stem + "|" : stem);
    LookFiles& looks = it->second;
    if (is_new) {
        bool found = false;
        reading_mixed_ = mixed;
        std::unique_ptr<TcSprite> sp = Load(reader_, LookFile(stem, 0), found, std::string(), shadow_only, no_source_cache);
        reading_mixed_ = false;
        if (sp) looks.sprites.push_back(std::move(sp));
    }
    return looks;
}

// Counted up to the first file that is not there; one that does not fit is only left out. It may be no mistake:
// GAWEAP_2.TC32 is the picture of GAWEAP_2.SHP, not a look of GAWEAP.SHP. A further look has to be made against the same
// SHP as the first.
void TcRegistry::ReadFurther(const std::string& stem, bool mixed, LookFiles& looks, bool shadow_only, bool no_source_cache) {
    looks.searched = true;
    const TcSprite& first = *looks.sprites[0];
    for (int look = 1; look < kMaxLooks; ++look) {
        const std::string side = LookFile(stem, look), as = " as a look of " + stem + ".SHP";
        bool found = false;
        reading_mixed_ = mixed;
        std::unique_ptr<TcSprite> sp = Load(reader_, side, found, as, shadow_only, no_source_cache);
        reading_mixed_ = false;
        if (!found) break;
        if (!sp) continue;
        if (sp->file.src_shp_crc32 != first.file.src_shp_crc32) {
            --loaded_;
            Reject(side + ": made against another SHP than " + first.name, as);
        } else if (sp->file.canvas_w != first.file.canvas_w || sp->file.canvas_h != first.file.canvas_h
                || sp->file.frames.size() != first.file.frames.size()) {
            --loaded_;
            Reject(side + ": canvas/frame count does not match the SHP", as);
        } else {
            sp->look = look;
            looks.sprites.push_back(std::move(sp));
        }
    }
    if (looks.sprites.size() > 1) Log(stem + ": " + std::to_string(looks.sprites.size()) + " looks");
}

void TcRegistry::Refuse(const char* filename) {
    std::lock_guard lock(mutex_);
    const std::string stem = StemOf(filename);
    if (stem.empty() || !refused_.insert(stem).second) return;
    for (auto& entry : entries_) {
        Entry& e = entry.second;
        if (StemOf(e.name) != stem) continue;
        e.looks = nullptr;
        e.settled = true;
        e.hd = -1;
        e.forms.clear();
        e.counted_for = NOT_YET;
    }
}

void TcRegistry::SetShadowOnly(const void* shp_mem, bool on) {
    if (shp_mem == nullptr) return;
    std::lock_guard lock(mutex_);
    auto it = entries_.find(shp_mem);
    if (it == entries_.end()) return;
    Entry& e = it->second;
    e.shadow_only = on;
    auto apply = [on](TcSprite* sp) {
        if (!sp) return;
        sp->file.shadow_only = on;
        if (on) TcSpriteFile::ForgetSource(sp->file.path);
    };
    if (e.hd >= 0 && e.hd < (int)sprites_.size()) apply(sprites_[e.hd].get());
    for (int f : e.forms) {
        if (f >= 0 && f < (int)sprites_.size()) apply(sprites_[f].get());
    }
    if (e.looks != nullptr) {
        for (const auto& sp : e.looks->sprites) apply(sp.get());
    }
}

void TcRegistry::SetNoSourceCache(const void* shp_mem, bool on) {
    if (shp_mem == nullptr) return;
    std::lock_guard lock(mutex_);
    auto it = entries_.find(shp_mem);
    if (it == entries_.end()) return;
    Entry& e = it->second;
    e.no_source_cache = on;
    auto apply = [on](TcSprite* sp) {
        if (!sp) return;
        sp->file.no_source_cache = on;
        if (on) TcSpriteFile::ForgetSource(sp->file.path);
    };
    if (e.hd >= 0 && e.hd < (int)sprites_.size()) apply(sprites_[e.hd].get());
    for (int f : e.forms) {
        if (f >= 0 && f < (int)sprites_.size()) apply(sprites_[f].get());
    }
    if (e.looks != nullptr) {
        for (const auto& sp : e.looks->sprites) apply(sp.get());
    }
}

bool TcRegistry::Release() {
    std::lock_guard lock(mutex_);
    bool any = false;
    for (auto const& file : plain_files_) any = any || !file.second.sprites.empty();
    if (!any) return false;
    NewEpoch();
    TcSpriteFile::ForgetSources();
    plain_files_.clear();
    for (auto& entry : entries_) {
        entry.second.looks = nullptr;
        entry.second.settled = false;
    }
    return true;
}

void TcRegistry::Forget(const void* shp_mem) {
    std::lock_guard lock(mutex_);
    // A read its HD art waited on goes on: its files are named, not bound to this address (PollAsync).
    entries_.erase(shp_mem);
    NoteAny();
}

void TcRegistry::Drop(const void* shp_mem) {
    std::lock_guard lock(mutex_);
    auto it = entries_.find(shp_mem);
    if (it == entries_.end()) return;
    const std::string stem = StemOf(it->second.file);
    if (!stem.empty()) dropped_.insert(it->second.mixed ? stem + "|" : stem);
    entries_.erase(it);
    NoteAny();
}

bool TcRegistry::ReleaseDropped() {
    std::lock_guard lock(mutex_);
    bool any = false;
    for (const std::string& name : dropped_) {
        auto const file = plain_files_.find(name);
        if (file == plain_files_.end()) continue;
        const LookFiles* const looks = &file->second;
        if (std::any_of(entries_.begin(), entries_.end(), [looks](const auto& entry) { return entry.second.looks == looks; })) continue;
        any = any || !looks->sprites.empty();
        plain_files_.erase(file);
    }
    dropped_.clear();
    return any;
}

int TcRegistry::Forms(const void* shp_mem, bool hd, int theater) {
    if (!hd) return 1;
    PollAsyncIfDone();
    std::lock_guard lock(mutex_);
    auto it = entries_.find(shp_mem);
    if (it == entries_.end()) return 1;
    Entry& e = it->second;
    if (e.theater != theater) {
        // Asked before the picture is drawn, on the drawing thread: the files are left to the background reader (FindForDraw).
        if (locate_ != nullptr && e.theater == NOT_YET) {
            if (e.counted_for != theater) {
                e.counted = CountForms(e, shp_mem, theater);
                e.counted_for = theater;
            }
            return e.counted;
        }
        BindHd(e, shp_mem, theater);
    }
    return 1 + (int)e.forms.size();
}

int TcRegistry::CountForms(const Entry& e, const void* shp_mem, int theater) const {
    if (!hd_reader_ || refused_.count(StemOf(e.name)) != 0) return 1;
    const auto is_there = [&](const std::string& name) {
        const auto it = hd_files_.find(name);
        if (it != hd_files_.end()) return it->second >= 0 && Matches(*sprites_[it->second], shp_mem);
        std::string path;
        return locate_(name.c_str(), path);
    };
    for (const std::string& side : HdNames(e.name, theater)) {
        if (!is_there(side)) continue;
        int count = 1;
        while (count < MAX_FORMS) {
            const std::string name = FormName(side, count);
            if (name.empty() || !is_there(name)) break;
            ++count;
        }
        return count;
    }
    return 1;
}

uint64_t TcRegistry::ShapeGeneration(const void* shp_mem) const {
    std::lock_guard lock(mutex_);
    const auto it = entries_.find(shp_mem);
    return it == entries_.end() ? 0 : it->second.generation;
}

// What tells one SHP from another of the same name: its 8-byte ShapeSet header (Flags, Width, Height, Count).
// Never reads past byte 8 so minimal 8-byte SHP headers (including unit-test stubs) stay strictly in bounds.
static void ShapeSignature(const void* shp_mem, int (&out)[8]) {
    short const * hdr = static_cast<short const *>(shp_mem);
    out[0] = hdr[0];
    out[1] = hdr[1];
    out[2] = hdr[2];
    out[3] = hdr[3];
    for (int k = 4; k < 8; ++k) out[k] = 0;
}

void TcRegistry::OnShpRetrieved(const char* filename, const void* shp_mem, const Reading& how) {
    std::lock_guard lock(mutex_);
    if (!filename || !shp_mem || (!reader_ && !hd_reader_)) return;

    auto it = entries_.find(shp_mem);
    // The same file retrieved again keeps its entry and generation, so the frames drawn of it stay cached. Another buffer of
    // the same name in the same place (one whose Forget was missed) is decided afresh, with a new generation. Only art has an
    // entry, so only an SHP header is looked into.
    bool same = it != entries_.end() && SameName(it->second.file.c_str(), filename);
    if (same) {
        int shape[8];
        ShapeSignature(shp_mem, shape);
        same = std::equal(shape, shape + 8, it->second.shape);
    }
    if (!same) {  // else already decided for this file here
        const std::string path(filename);
        const size_t slash = path.find_last_of("\\/");
        const std::string name = Upper(path.substr(slash == std::string::npos ? 0 : slash + 1));
        const size_t dot = name.rfind('.');
        const bool is_art = dot != std::string::npos && (name.compare(dot, std::string::npos, ".SHP") == 0
            || (hd_reader_ && IsTheaterArt(name.substr(dot + 1))));
        if (!is_art) {  // The address of art that was freed comes back with another file in it.
            if (it != entries_.end()) entries_.erase(it);
            NoteAny();
            return;
        }
        Entry fresh;
        fresh.generation = ++generation_;
        fresh.file = path;
        fresh.name = name;
        fresh.mixed = how.mixed;
        ShapeSignature(shp_mem, fresh.shape);
        it = entries_.insert_or_assign(shp_mem, std::move(fresh)).first;
        NoteAny();
    }
    Entry& e = it->second;
    if (!how.read_now) return;
    if (!e.settled) Settle(e, shp_mem);
    if (how.hd && e.theater != how.theater) BindHd(e, shp_mem, how.theater);
}

bool TcRegistry::ReleaseHd(int theater, bool hd) {
    std::lock_guard lock(mutex_);
    if (hd == kept_hd_ && theater == kept_theater_) return false;
    if (hd && theater < 0) return false;  // Between two maps: the next one may be in the same theatre.
    kept_hd_ = hd;
    kept_theater_ = theater;
    // What is being read was asked for another theatre's map, or with HD art off.
    NewEpoch();

    const std::vector<std::string> none;
    const std::vector<std::string>& chain = theater < (int)theaters_.size() && theater >= 0 ? theaters_[theater] : none;
    std::vector<char> used(sprites_.size(), 0), gone(sprites_.size(), 0);
    if (hd)
        for (const auto& entry : entries_)
            if (entry.second.hd >= 0 && entry.second.theater == theater) {
                used[entry.second.hd] = 1;
                for (int i : entry.second.forms) used[i] = 1;
            }
    bool any = false;
    for (auto it = hd_files_.begin(); it != hd_files_.end();) {
        const std::string of = TheaterOf(it->first);
        const int i = it->second;
        if (hd && (of.empty() || std::find(chain.begin(), chain.end(), of) != chain.end() || (i >= 0 && used[i]))) {
            ++it;
            continue;
        }
        if (i >= 0) {
            gone[i] = 1;
            any = true;
        }
        it = hd_files_.erase(it);
    }
    if (!any) return false;
    TcSpriteFile::ForgetSources();
    for (auto& entry : entries_) {
        Entry& e = entry.second;
        if (e.hd >= 0 && gone[e.hd]) { e.hd = -1; e.forms.clear(); e.theater = NOT_YET; }
    }
    for (size_t i = 0; i < gone.size(); ++i)
        if (gone[i]) sprites_[i].reset();
    return true;
}

bool TcRegistry::IsTheaterArt(const std::string& ext) const {
    for (const std::vector<std::string>& chain : theaters_)
        if (!chain.empty() && chain[0] == ext) return true;
    return false;
}

// The theatre whose art a HD file is, as its name says, or nothing for art of all of them.
std::string TcRegistry::TheaterOf(const std::string& side) const {
    for (const std::vector<std::string>& chain : theaters_)
        if (!chain.empty() && (side.starts_with("TERRAIN\\" + chain[0] + "\\") || side.ends_with("." + chain[0] + ".TC32"))) return chain[0];
    return std::string();
}

std::vector<std::string> TcRegistry::HdNames(const std::string& name, int theater) const {
    std::vector<std::string> out;
    const size_t dot = name.rfind('.');
    const std::string stem = name.substr(0, dot), ext = name.substr(dot + 1);
    const bool is_shp = ext == "SHP";
    if (!is_shp && !IsTheaterArt(ext)) return out;
    std::vector<std::string> suffixes;  // Whose picture may stand for this file, the best first.
    if (theater >= 0 && theater < (int)theaters_.size()) {
        const std::vector<std::string>& chain = theaters_[theater];
        size_t n = 0;
        while (n < chain.size() && chain[n] != ext) ++n;
        if (is_shp) suffixes = chain;
        else if (n < chain.size()) suffixes.assign(chain.begin(), chain.begin() + n + 1);
    }
    if (!is_shp && suffixes.empty()) suffixes.push_back(ext);
    for (const std::string& suffix : suffixes) {
        out.push_back("TERRAIN\\" + suffix + "\\ITEMS\\" + stem + ".TC32");
        out.push_back("SPRITES\\" + stem + "." + suffix + ".TC32");
    }
    out.push_back("SPRITES\\" + stem + ".TC32");
    if (is_shp) {
        // The same SHP serves every theatre, so another one's picture of it is right as well.
        for (const std::vector<std::string>& chain : theaters_)
            if (!chain.empty()) out.push_back("TERRAIN\\" + chain[0] + "\\ITEMS\\" + stem + ".TC32");
    } else {
        out.push_back(stem + "." + ext + ".TC32");
        out.push_back(stem + ".TC32");
    }
    return out;
}

std::string TcRegistry::FormName(const std::string& side, int form) const {
    for (const std::vector<std::string>& chain : theaters_) {
        if (chain.empty()) continue;
        const std::string tail = "." + chain[0] + ".TC32";
        if (side.ends_with(tail)) return side.substr(0, side.size() - tail.size()) + "~" + (char)('A' + form) + tail;
    }
    return std::string();
}

// The row ends at the first form that is missing or does not fit. What does not fit is given back at once, so it is said once.
void TcRegistry::BindForms(Entry& e, const std::string& side, const void* shp_mem) {
    for (int form = 1; form < MAX_FORMS; ++form) {
        const std::string name = FormName(side, form);
        if (name.empty()) return;
        auto it = hd_files_.find(name);
        if (it == hd_files_.end()) {
            bool found = false;
            const int i = LoadHd(name, found, e.shadow_only, e.no_source_cache);
            if (!found) return;
            it = hd_files_.emplace(name, i).first;
        }
        if (it->second < 0) return;
        if (!Fits(*sprites_[it->second], name, shp_mem)) {
            sprites_[it->second].reset();
            it->second = -1;
            return;
        }
        if (!e.shadow_only) sprites_[it->second]->file.shadow_only = false;
        if (!e.no_source_cache) sprites_[it->second]->file.no_source_cache = false;
        sprites_[it->second]->form = form;
        e.forms.push_back(it->second);
    }
}

void TcRegistry::BindHd(Entry& e, const void* shp_mem, int theater) {
    e.hd = -1;
    e.forms.clear();
    e.theater = theater;
    e.pending = 0;      // Bound now; a background read it waited on is taken in without it.
    if (!hd_reader_ || refused_.count(StemOf(e.name)) != 0) return;
    for (const std::string& side : HdNames(e.name, theater)) {
        auto it = hd_files_.find(side);
        if (it == hd_files_.end()) {
            bool found = false;
            const int i = LoadHd(side, found, e.shadow_only, e.no_source_cache);
            if (!found) continue;
            it = hd_files_.emplace(side, i).first;
        }
        if (it->second >= 0 && Fits(*sprites_[it->second], side, shp_mem)) {
            if (!e.shadow_only) sprites_[it->second]->file.shadow_only = false;
            if (!e.no_source_cache) sprites_[it->second]->file.no_source_cache = false;
            e.hd = it->second;
            BindForms(e, side, shp_mem);
            return;
        }
    }
}

std::unique_ptr<TcSprite> TcRegistry::Load(ReadFn reader, const std::string& side, bool& found, const std::string& as, bool shadow_only, bool no_source_cache) {
    std::vector<uint8_t> bytes;
    source_path_.clear();
    found = reader(side.c_str(), bytes) && !bytes.empty();
    if (!found) return nullptr;  // no sidecar: perfectly normal
    auto sp = std::make_unique<TcSprite>();
    std::string err;
    auto& file = sp->file;
    file.path.swap(source_path_);
    file.shadow_only = shadow_only;
    file.no_source_cache = no_source_cache;
    if (!file.Parse(bytes.data(), bytes.size(), err, file.path.empty() ? nullptr : &file.offsets)) {
        Reject(side + ": " + err, as);
        return nullptr;
    }
    if (!file.path.empty()) {
        std::memcpy(&file.payload_crc, bytes.data() + 60, sizeof(file.payload_crc));
        if (!shadow_only && !no_source_cache) file.Remember(std::move(bytes));
    } else {
        // MIX and procedural readers have no loose file from which to recover native detail.
        for (auto& frame : file.frames) std::vector<uint8_t>().swap(frame.legacy);
    }
    sp->name = side;
    ++loaded_;
    last_message_ = side + ": loaded";
    return sp;
}

int TcRegistry::LoadHd(const std::string& side, bool& found, bool shadow_only, bool no_source_cache) {
    std::unique_ptr<TcSprite> sp = Load(hd_reader_, side, found, std::string(), shadow_only, no_source_cache);
    if (!sp) return -1;
    sprites_.push_back(std::move(sp));
    return (int)sprites_.size() - 1;
}

void TcRegistry::Reject(const std::string& message, const std::string& as) {
    ++rejected_;
    last_message_ = last_rejection_ = message;
    Log(message + ", not used" + as);
}

bool TcRegistry::Matches(const TcSprite& sprite, const void* shp_mem) {
    const Tc32File& file = sprite.file;
    const short* hdr = (const short*)shp_mem;  // ShapeSet: Flags, Width, Height, Count
    return file.canvas_w == hdr[1] && file.canvas_h == hdr[2] && (int)file.frames.size() == hdr[3];
}

bool TcRegistry::Fits(const TcSprite& sprite, const std::string& side, const void* shp_mem) {
    if (Matches(sprite, shp_mem)) return true;
    Reject(side + ": canvas/frame count does not match the SHP", std::string());
    return false;
}

const TcSprite* TcRegistry::FindByName(const char* art_filename, bool hd, int theater, int form) {
    if (!art_filename || art_filename[0] == '\0') return nullptr;
    std::lock_guard lock(mutex_);
    if (!reader_ && !hd_reader_) return nullptr;

    std::string raw(art_filename);
    std::replace(raw.begin(), raw.end(), '/', '\\');
    const std::string upper_raw = Upper(raw);
    const size_t slash = upper_raw.find_last_of('\\');
    const std::string base = upper_raw.substr(slash == std::string::npos ? 0 : slash + 1);
    if (refused_.count(StemOf(base)) != 0) return nullptr;

    if (hd && hd_reader_) {
        // Direct relative HD path (e.g. "SPRITES\\FOO.TC32" or "TERRAIN\\TKY\\ITEMS\\FOO.TC32").
        if (upper_raw.ends_with(".TC32")) {
            auto it = hd_files_.find(upper_raw);
            if (it == hd_files_.end()) {
                bool found = false;
                const int i = LoadHd(upper_raw, found, false, true);
                if (found) it = hd_files_.emplace(upper_raw, i).first;
            }
            if (it != hd_files_.end() && it->second >= 0 && sprites_[it->second]) {
                return sprites_[it->second].get();
            }
        }
        std::string lookup = base;
        if (lookup.find('.') == std::string::npos) {
            lookup += ".SHP";
        }
        for (const std::string& side : HdNames(lookup, theater)) {
            auto it = hd_files_.find(side);
            if (it == hd_files_.end()) {
                bool found = false;
                const int i = LoadHd(side, found, false, true);
                if (!found) continue;
                it = hd_files_.emplace(side, i).first;
            }
            if (it->second >= 0 && sprites_[it->second]) {
                // Honor form suffix if already loaded alongside the base sheet.
                if (form > 0) {
                    const std::string fname = FormName(side, form);
                    if (!fname.empty()) {
                        auto fit = hd_files_.find(fname);
                        if (fit != hd_files_.end() && fit->second >= 0 && sprites_[fit->second]) {
                            return sprites_[fit->second].get();
                        }
                    }
                }
                return sprites_[it->second].get();
            }
        }
    }

    if (reader_) {
        const std::string stem = StemOf(base);
        if (!stem.empty()) {
            LookFiles& looks = ReadFirst(stem, false, false, true);
            if (!looks.sprites.empty() && looks.sprites[0]) {
                return looks.sprites[0].get();
            }
        }
    }
    return nullptr;
}

const void* TcRegistry::SynthesizeStub(const char* shp_filename, bool hd, int theater) {
    if (!shp_filename || shp_filename[0] == '\0') return nullptr;
    std::lock_guard lock(mutex_);
    const std::string upper_key = Upper(shp_filename);
    const size_t slash = upper_key.find_last_of("\\/");
    const std::string base = upper_key.substr(slash == std::string::npos ? 0 : slash + 1);
    const std::string name = (base.find('.') == std::string::npos) ? (base + ".SHP") : base;
    if (auto existing = stubs_.find(name); existing != stubs_.end()) {
        return existing->second->header;
    }

    const TcSprite* sprite = FindByName(name.c_str(), hd, theater, 0);
    if (!sprite) return nullptr;

    auto stub = std::make_unique<StubHeader>();
    stub->header[0] = 0;  // Flags (no RLE/legacy pixel payload)
    stub->header[1] = static_cast<short>(sprite->file.canvas_w);
    stub->header[2] = static_cast<short>(sprite->file.canvas_h);
    stub->header[3] = static_cast<short>(sprite->file.frames.size());
    const void* ptr = stub->header;

    Entry fresh;
    fresh.generation = ++generation_;
    fresh.file = name;
    fresh.name = name;
    fresh.settled = true;
    fresh.no_source_cache = true;
    ShapeSignature(ptr, fresh.shape);
    if (hd) {
        for (const std::string& side : HdNames(name, theater)) {
            auto it = hd_files_.find(side);
            if (it != hd_files_.end() && it->second >= 0 && sprites_[it->second].get() == sprite) {
                fresh.hd = it->second;
                fresh.theater = theater;
                BindForms(fresh, side, ptr);
                break;
            }
        }
    }
    if (fresh.hd < 0) {
        auto pit = plain_files_.find(StemOf(name));
        if (pit != plain_files_.end() && !pit->second.sprites.empty()) {
            fresh.looks = &pit->second;
        }
    }
    entries_.insert_or_assign(ptr, std::move(fresh));
    stubs_.emplace(name, std::move(stub));
    NoteAny();
    return ptr;
}

}  // namespace tc32
