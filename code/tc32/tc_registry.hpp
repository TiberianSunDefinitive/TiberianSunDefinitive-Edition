// ============================================================================
// OpenTS truecolor32 - sidecar registry (Stage 1) and runtime frame expansion.
// Engine hook: MixFileClass::Retrieve / Retrieve_Or_Loose call OnShpRetrieved()
// after a successful SHP lookup (patched copy in engine_copy\patched\mixfile.cpp).
// Draw_Shape asks Find(shapefile) and GetFrame(shapenum).
// Release art only between frames, after the last consumer has finished.
// Thread and atomic primitives of the registry stay in this header (tests/simlint scans .cpp/.h/.hh only):
// the background reader (FindForDraw, PollAsync) only parses files into sprites nobody else sees yet and never
// touches the registry's maps; its results are installed on the drawing thread.
// ============================================================================
#pragma once

#include "tc32/tc32.hpp"
#include "tc32/tc_budget.hpp"
#include "tc32/tc_light.hpp"
#include "tc32/tc_look.hpp"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace tc32 {

// Optional worker policy hooks registered by engine code (keeps tc32 standalone for unit tests).
struct WorkerHooks {
    void (*OnStart)(void) = nullptr;
    void (*RunWork)(void (*fn)(void*), void* ctx) = nullptr;
};

struct TcSpriteFile : Tc32File {
    std::string path;
    std::vector<uint32_t> offsets;
    uint32_t payload_crc = 0;
    bool shadow_only = false;      // 3D model draws the body: do not hold raw file bytes in SourceCache.
    bool no_source_cache = false;  // Keep raw file bytes out of SourceCache (build-ups, unplaced read-ahead).

    // Recoloured variants need a private, writable copy of the native planes.
    using Tc32File::operator=;
    TcSpriteFile& operator=(const TcSpriteFile& other);
    const Tc32Frame& Pixels(int i) const;
    void Remember(std::vector<uint8_t>&& bytes);
    // Evicts one remembered loose file from SourceCache (e.g. when promoted to shadow-only).
    static void ForgetSource(const std::string& path);
    // Gives back every remembered loose file (TcRegistry::ReleaseHd, Release, ResetForTests).
    static void ForgetSources();
    // Overrides the source cache byte limit for unit tests (0 restores the system-RAM budget).
    static void SetBudgetForTests(size_t bytes);
    static void TrimScratch();

private:
    friend class TcSprite;
    friend class TcRegistry;
    friend struct InlineSourceScope;
    // The most recently read loose files, newest first, so the frames of several large sheets (a crowd of civilians
    // of different looks) are built from memory instead of the disk. Shared by every thread that builds frames.
    struct SourceBuffer {
        std::string path;
        uint32_t crc = 0;
        std::shared_ptr<const std::vector<uint8_t>> bytes;
    };
    struct SourceCache {
        std::mutex mutex;
        std::list<SourceBuffer> buffers;
        size_t bytes = 0;
        size_t budget_override = 0;
    };
    static SourceCache& Sources();
    static constexpr bool IS_ROOMY = sizeof(void*) > 4;
    static constexpr size_t SOURCE_SLOTS = IS_ROOMY ? 2048 : 8;
    inline static thread_local Tc32Frame scratch;
    inline static thread_local size_t scratch_cap = 0;
    inline static thread_local std::vector<uint8_t> zstd_raw;
    inline static thread_local std::vector<uint8_t> zstd_comp;
    // Temporary view of bytes read by ReadAsync so shadow-only prebuilds avoid re-opening the file on disk.
    inline static thread_local const TcSpriteFile* inline_file = nullptr;
    inline static thread_local const std::vector<uint8_t>* inline_bytes = nullptr;
};

class TcSprite;

struct TcFrameSource {
    const TcSpriteFile* file = nullptr;
    int index = 0;
    bool operator==(std::nullptr_t) const { return !file; }
    // Native planes for ZoomDetail, valid until the next source read on this thread.
    const Tc32Frame& operator*() const { return file->Pixels(index); }
};

struct TcFrameRT {
    bool present = false;  // false -> caller must use the legacy SHP frame
    bool shadow = false;
    bool partial_alpha = false;
    bool panes = false;    // Its emissive texels are lit window panes (tc32.hpp FF_PANES).
    bool neon = false;     // Its emissive texels are true-color neon signs (tc32.hpp FF_NEON).
    bool narrow_rim = false;  // A shadow of art with soft shadows whose own rim is hardly wider than a pixel. Told of the scale 1 frame only.
    int x = 0, y = 0;      // top-left of the pixels in logical (scale 1) canvas coordinates
    int w = 0, h = 0;      // size in logical pixels (0 = empty frame, draws nothing)
    std::vector<TcTexel> texels;  // A shadow's: a = its strength (whole where the art has hard shadows, tc32.hpp SoftShadows), r = the alpha of the art.
    // The file frame this was reduced from, its scale, and where its first texel lies from the top left of texels (in file texels).
    TcFrameSource source;
    const Tc32File* file = nullptr;
    const TcSprite* owner = nullptr;
    int scale = 1;
    int source_dx = 0, source_dy = 0;
    uint8_t built_scale = 0;
};

class TcSprite {
public:
    std::string name;
    int look = 0;  // Which file it is: 0 for NAME.TC32, 1 for NAME_2.TC32.
    int form = 0;           // Its place in the row of a picture's forms (TcRegistry::BindForms), 0 for the picture itself.
    TcSpriteFile file;
    TcSprite() = default;
    ~TcSprite();
    TcSprite(const TcSprite&) = delete;
    TcSprite& operator=(const TcSprite&) = delete;
    // Called between frames, after all consumers of borrowed scaled texels have finished.
    static void BeginFrame();
    // Frame i expanded to scale 1; nullptr only if i is out of range. Check ->present.
    // A frame once built never changes or moves: it is then returned without taking a lock.
    const TcFrameRT* GetFrame(int i) const;
    // Frame i expanded to target_scale (1, 2, or 4, capped to file.scale), aligned to GetFrame(i)'s logical bounds.
    const TcFrameRT* GetFrameScaled(int i, int target_scale, int* out_scale = nullptr) const;
    // The scale GetFrameScaled gives for target_scale.
    int ScaleFor(int target_scale) const {
        const int s = (int)file.scale;
        return target_scale >= 4 && s == 4 ? 4 : (target_scale >= 2 && (s == 2 || s == 4) ? 2 : 1);
    }
    enum class Held { NO, SHAPE, TEXELS };
    // What there is of frame i at a scale ScaleFor gives, without building it: with SHAPE its size is known and it may still lie on
    // the GPU's page, but its texels were given back. When refresh is false, an unplaced frame's LRU age is left untouched.
    Held Look(int i, int scale, const TcFrameRT*& frame, bool refresh = true) const;
    // Has frame i built on a side thread, before what was asked for ahead when it is urgent. False when its texels are there or it
    // cannot be built.
    bool Ask(int i, int scale, bool urgent) const;
    // Asks a side thread for frame i at 2x only, under the bounded sign stand-in RAM budget (evicted quickly once idle).
    // Never builds on the calling thread; returns false when already in RAM, 2x is unavailable, or the sign budget is full.
    bool AskSign2x(int i) const;
    // Frames asked for and not built yet.
    static size_t Asked();
    // Current bytes held by 2x sign stand-in frames in RAM.
    static size_t SignStandInBytes();
    // Ends the side threads (at exit); Ask starts them again.
    static void StopBuilding();
    // Registers worker configuration / quota hooks and optional worker cap (0 keeps default).
    static void SetWorkerHooks(WorkerHooks hooks, unsigned max_workers = 0);
    // Records that a frame's texels were uploaded to the GPU page (eligible to be evicted from RAM first).
    void NoteUploaded(int i, int scale) const;
    // Marks all cached 2x/4x frames as no longer on the GPU page (when the page is emptied or resized).
    static void ClearOnPage();
    // Overrides the scaled frame cache byte limit for unit tests (0 restores the system-RAM budget).
    static void SetBudgetForTests(size_t bytes);
    // Overrides the sign stand-in 2x RAM budget for unit tests (0 restores the system-RAM budget).
    static void SetSignBudgetForTests(size_t bytes);
    // Summary of source/scaled/plain cache sizes, hit rates and uploads.
    static std::string StatsLine();
    static void ResetStats();

private:
    friend class TcRegistry;
    static void NotePlainBytes(int64_t delta);
    // Builds frame i at scale 1 while nobody else can see this sprite (the background reader, before it is installed).
    void Prebuild(int i) const;
    // Sizes frames_ once; under Cache().mutex, or while nobody else can see this sprite.
    void InitFrames() const {
        if (frames_ready_.load(std::memory_order_relaxed)) return;
        const size_t n = file.frames.size();
        frames_.resize(n);
        asked_1x_.assign(n, ASKED_NOT);
        plain_uploaded_.assign(n, 0);
        built_.reset(new std::atomic<uint8_t>[n ? n : 1]);
        for (size_t k = 0; k < (n ? n : 1); ++k) built_[k].store(0, std::memory_order_relaxed);
        NotePlainBytes(static_cast<int64_t>(frames_.capacity() * sizeof(TcFrameRT)));
        frames_ready_.store(true, std::memory_order_release);
    }
    bool IsBuilt(int i) const {
        return frames_ready_.load(std::memory_order_acquire) && built_[i].load(std::memory_order_acquire) != 0;
    }
    void Publish(int i) const { built_[i].store(1, std::memory_order_release); }

    mutable std::vector<TcFrameRT> frames_;
    mutable std::unique_ptr<std::atomic<uint8_t>[]> built_;
    mutable std::atomic<bool> frames_ready_{false};
    struct BlockStats {
        int64_t box_r = 0, box_g = 0, box_b = 0, box_a = 0;
        float core_r = 0.0f, core_g = 0.0f, core_b = 0.0f;
        uint8_t min_r = 255, max_r = 0;
        uint8_t min_g = 255, max_g = 0;
        uint8_t min_b = 255, max_b = 0;
    };
    inline static thread_local std::vector<BlockStats> blocks;
    inline static thread_local size_t blocks_cap = 0;
    // Of a frame, under Cache().mutex: waiting in the queue of the side threads, being built by any thread, or impossible to build.
    enum Asking : uint8_t { ASKED_NOT, ASKED, BUILDING, FAILED };
    struct ScaledFrame {
        TcFrameRT frame;
        uint64_t last_used = 0;     // 0: no texels.
        uint32_t upload_count = 0;
        bool on_page = false;       // True when placed in lru_on_page (already sent to the GPU page).
        bool sign_standin = false;  // True when held in lru_sign under the bounded sign stand-in budget.
        bool uploaded_since_build = false;
        bool ever_built = false;
        Asking asked = ASKED_NOT;
        std::list<ScaledFrame*>::iterator position;
    };
    struct ScaledCache;
    static ScaledCache& Cache();
    mutable std::vector<ScaledFrame> frames_2x_;
    mutable std::vector<ScaledFrame> frames_4x_;
    mutable std::vector<Asking> asked_1x_;
    mutable std::vector<uint8_t> plain_uploaded_;
    mutable int building_ = 0;      // Its frames being built now.
    void BuildScaled(int i, int eff_scale, TcFrameRT& out) const;
    // With Cache().mutex held by lock, which is let go while the frame is built.
    void Build(std::unique_lock<std::mutex>& lock, int i, int scale, bool from_worker = false, bool as_sign_standin = false) const;
    Asking& AskingOf(int i, int scale) const;
    static void BuilderLoop();
};

class TcRegistry {
public:
    typedef bool (*ReadFn)(const char* sidecar_name, std::vector<uint8_t>& out);
    typedef void (*LogFn)(const char* line);

    static TcRegistry& Instance();
    TcRegistry() = default;
    ~TcRegistry();
    TcRegistry(const TcRegistry&) = delete;
    TcRegistry& operator=(const TcRegistry&) = delete;
    // Readers of loose files give the registry their resolved path before returning.
    void SetSourcePath(std::string path) { std::lock_guard lock(mutex_); source_path_ = std::move(path); }
    uint64_t ShapeGeneration(const void* shp_mem) const;

    // plain reads "E1.TC32", art of every theatre and visual mode. hd reads what stands in for it while HD art is shown, by its name in upper
    // case below the HD folder ("SPRITES\\E1.TC32", "TERRAIN\\TEM\\ITEMS\\TREE01.TC32") or loose ("TREE01.TEM.TC32").
    void SetReader(ReadFn plain, ReadFn hd = nullptr) { reader_ = plain; hd_reader_ = hd; }
    void SetLog(LogFn fn) { log_ = fn; }
    // Where a loose HD file lies, by its name as HdNames gives it (an absolute path), from a list made beforehand: no look at the
    // disk. With one, FindForDraw reads HD art on a background thread; without one (tests, no HD folder) everything is read at once.
    typedef bool (*LocateFn)(const char* hd_name, std::string& path);
    void SetLocator(LocateFn fn) { std::lock_guard lock(mutex_); locate_ = fn; }
    void SetWorkerHooks(WorkerHooks hooks) { std::lock_guard queue(async_mutex_); async_hooks_ = hooks; }
    // For each theatre the file extension of its art, then those of the theatres it builds on.
    void SetTheaters(std::vector<std::vector<std::string>> chains) { theaters_ = std::move(chains); }
    struct Reading {
        int theater = -1;           // The one the map is in, or -1.
        bool hd = true;             // Read its HD art now too, else when Find is first asked for it.
        bool read_now = true;       // Else no sidecar is read before it is asked for: a picture nobody draws in true colour costs no file.
        bool mixed = false;         // The plain reader may look in the MIX files too (Reading_Mixed).
    };
    // shp_mem points at the loaded ShapeSet (short Flags, Width, Height, Count, ...). An address that holds another file than
    // before is decided afresh.
    void OnShpRetrieved(const char* filename, const void* shp_mem, const Reading& how);
    void OnShpRetrieved(const char* filename, const void* shp_mem) { OnShpRetrieved(filename, shp_mem, Reading()); }
    // The sidecar a loaded SHP is drawn from: with hd its HD art, else (and without any) its plain one. form is the number of
    // a further form of the HD art, taken modulo the number of forms there are.
    // A plain picture with further looks (E1_2.TC32) is the one of the object being drawn (SetWearer), or look 0 outside of one.
    // The memory must hold the SHP still, here and in the questions below.
    const TcSprite* Find(const void* shp_mem, bool hd = false, int theater = -1, int form = 0);
    // The same for a frame being drawn (Draw_Shape), frame_hint the frame wanted. HD art not read yet that a locator (SetLocator)
    // finds on disk is read on a background thread instead: null until it is ready (IsPending), and the 8-bit frame is drawn meanwhile.
    const TcSprite* FindForDraw(const void* shp_mem, bool hd, int theater, int form, int frame_hint);
    // Standalone .TC32 lookup by art filename (e.g. "NEON01.SHP", "NEON01.TKY", or "SPRITES\\NEON01.TC32") without a paired .SHP carrier.
    const TcSprite* FindByName(const char* art_filename, bool hd, int theater, int form = 0);
    // Synthesizes a persistent 0-pixel 8-byte ShapeSet header stub ({Flags=0, W, H, Count}) backed by a standalone .TC32 when no .SHP is on disk.
    const void* SynthesizeStub(const char* shp_filename, bool hd, int theater);
    // Whether the art of this SHP is being read in the background now (FindForDraw): a null from it is no answer yet. That is its HD
    // art, or its plain sidecar when it was asked for early (ReadAhead).
    bool IsPending(const void* shp_mem) const;
    // Prioritizes and waits (without spinning) until shp_mem's pending background read completes or max_ms elapses.
    bool WaitPending(const void* shp_mem, int max_ms = 2000);
    // Reads the plain sidecar of this SHP, a file at this path, in the background, so that the first draw need not wait for it.
    void ReadAhead(const std::string& shp, const std::string& path);
    // The same for the HD art of an SHP that need not be loaded yet, found with the locator. False when it has none: its plain one counts.
    bool ReadAheadHd(const std::string& shp, int theater);
    // Whether the plain sidecar of this SHP was looked for, is being read or is never used, so that ReadAhead has nothing to do.
    bool KnowsPlain(const std::string& shp) const;
    // Whether the background reader has anything to do or to hand over.
    bool IsReading() const { std::lock_guard lock(mutex_); return !inflight_.empty(); }
    // Takes in what the background reader finished, for the next FindForDraw. For the start of a frame, after ReleaseHd.
    void PollAsync();
    // PollAsync only when the reader finished a job since the last one: a single load when there is nothing. FindForDraw and
    // Tc32_Is_Pending ask it first, so a build that never reaches the start of a GPU frame still takes in what was read.
    void PollAsyncIfDone() { if (has_completed_async_.load(std::memory_order_acquire)) PollAsync(); }
    // Stops the background reader and waits for it (at exit); what it had not finished is dropped. FindForDraw starts it again.
    void StopReading() { std::lock_guard lock(mutex_); StopWorker(); }
    // The number of the object whose pictures are asked for from now on; returns the one before.
    std::optional<uint32_t> SetWearer(std::optional<uint32_t> object) { std::swap(wearer_, object); return object; }
    static int SetDrawForm(int form) { std::swap(form_, form); return form; }
    static int DrawForm() { return form_; }
    // Of the plain picture.
    int Looks(const void* shp_mem);
    // Which file the object's look comes from: 0 for NAME.TC32, 1 for NAME_2.TC32. 0 without a picture.
    int LookFileOf(const void* shp_mem, uint32_t object);
    // From now on, also after a Release, everyone wears look 0 of this SHP: its further looks are SHPs of their own.
    void KeepFirstLook(const void* shp_mem);
    // How many forms Find has to give, the picture itself included.
    int Forms(const void* shp_mem, bool hd, int theater);
    // Before the memory of a loaded SHP is given back.
    void Forget(const void* shp_mem);
    // The same, and its plain sidecar may go: ReleaseDropped gives it back unless an SHP of that name was drawn again before. True when
    // one went, whose frames nobody may use any more.
    void Drop(const void* shp_mem);
    bool ReleaseDropped();
    // Never use this picture's sidecars (another file they belong with is missing).
    void Refuse(const char* filename);
    // Marks a loaded SHP's sidecars as shadow-only (3D model stands in for the body): raw loose files are
    // not kept in SourceCache and background reads prebuild only frame 0 (plant glow) and shadow frames.
    // Body frames still decode on demand from disk via offsets if a fallback needs them.
    void SetShadowOnly(const void* shp_mem, bool on);
    // Keeps a loaded SHP's raw loose file out of SourceCache (unplaced effects, build-ups, HD rows),
    // while still prebuilding 1x frame 0 + shadow from the read buffer and decoding on demand from disk.
    void SetNoSourceCache(const void* shp_mem, bool on);
    // Drops every plain sidecar; what is asked for is read again. True when there were any: pointers to them are void then.
    bool Release();
    bool Reading_Mixed() const { return reading_mixed_; }
    // Gives back the HD art that belongs to theatres the map in play does not build on, and without hd all of it. Cheap to call
    // every frame: it does something only after a change. True when art went, whose frames nobody may use any more.
    bool ReleaseHd(int theater, bool hd);
    // Where the HD art of an art file may lie, the best place first.
    std::vector<std::string> HdNames(const std::string& name, int theater) const;
    // The file of a further form (1 for the first) of a HD picture that was made for one theatre: "SPRITES\\TREE01~B.PNW.TC32"
    // beside "SPRITES\\TREE01.PNW.TC32". Empty for art of all theatres.
    std::string FormName(const std::string& side, int form) const;
    enum { MAX_FORMS = 8 };     // The picture itself and ~B to ~H.
    // Whether any SHP was noted. Asked on every draw, so it takes no lock.
    bool Any() const { return has_any_.load(std::memory_order_acquire); }

    // Diagnostics for tests / log.
    int loaded() const { return loaded_; }
    int rejected() const { return rejected_; }
    const std::string& last_message() const { return last_message_; }
    const std::string& last_rejection() const { return last_rejection_; }
    void ResetForTests();

private:
    enum { NOT_YET = -2 };      // No theatre so far; -1 stands for a map without one.
    // What was read of one name: look 0 first, then the further looks that fit it. Empty: no picture.
    struct LookFiles {
        std::vector<std::unique_ptr<TcSprite>> sprites;
        bool searched = false;      // For further looks.
    };
    struct Entry {
        uint64_t generation = 0;
        std::string file;           // The file at this address, as it was retrieved.
        std::string name;           // The same without its folder and in upper case, "E1.SHP".
        const LookFiles* looks = nullptr;   // Null: no plain picture, or not settled.
        bool settled = false;       // Whether the plain picture was looked for.
        bool mixed = false;
        bool first_only = false;    // KeepFirstLook.
        bool shadow_only = false;   // 3D model draws the body: keep no raw source bytes and prebuild only frame 0 + shadows.
        bool no_source_cache = false;  // Keep no raw source bytes in SourceCache.
        int Count() const { return !looks ? 0 : first_only ? 1 : (int)looks->sprites.size(); }
        int hd = -1;            // Its place in sprites_.
        std::vector<int> forms;   // Of hd's further forms, by their place in the row.
        int theater = NOT_YET;  // The theatre hd was looked up for.
        int counted_for = NOT_YET;  // The theatre Forms counted the files for before that,
        int counted = 1;            // and how many there are.
        uint64_t pending = 0;   // The background read (AsyncJob::id) its art waits for, 0 for none.
        uint64_t hurried = 0;   // The last one that PutFirst was asked to put first.
        // The SHP header it was noted with (ShapeSignature): another buffer of the same name at the same address is decided afresh.
        int shape[8] = {};
    };

    // A background read: HD files by name and absolute path, and what came of them. Filled on the drawing thread, read on the
    // reader's, installed on the drawing thread again (PollAsync) unless the art was given back meanwhile (epoch).
    struct AsyncFile {
        std::string side, path;
        bool plain = false;             // A plain picture asked for early (ReadAhead).
        bool shadow_only = false;       // 3D model draws the body: skip SourceCache Remember and extra body prebuilds.
        bool no_source_cache = false;   // Skip SourceCache Remember; still prebuild 1x frames via InlineSourceScope.
        bool found = false;             // The file could be read.
        bool transient = false;         // It could not be opened or read this time (shared, being written): asked for again.
        std::string error;              // Why it could not be used, when found.
        std::unique_ptr<TcSprite> sprite;
    };
    struct AsyncJob {
        uint64_t id = 0, epoch = 0;
        int frame_hint = -1;            // The frame the first file was asked for: built there at once, with its shadow and frame 0.
        std::vector<AsyncFile> files;
    };

    bool IsTheaterArt(const std::string& ext) const;
    std::string TheaterOf(const std::string& side) const;
    // The entry of an address, its plain sidecars read; null for one never noted.
    const Entry* Settled(const void* shp_mem);
    void Settle(Entry& e, const void* shp_mem);
    LookFiles& ReadFirst(const std::string& stem, bool mixed, bool shadow_only = false, bool no_source_cache = false);
    void ReadFurther(const std::string& stem, bool mixed, LookFiles& looks, bool shadow_only = false, bool no_source_cache = false);
    void BindHd(Entry& e, const void* shp_mem, int theater);
    // BindHd without a look at the disk: false once it bound (from what is read already), true while files it needs are read in
    // the background (e.pending).
    bool BindHdAsync(Entry& e, const void* shp_mem, int theater, int frame_hint);
    // Whether the plain picture of an entry not settled yet is being read ahead (e.pending then).
    bool WaitsForPlain(Entry& e, int frame_hint);
    // The further forms of side that BindForms would read and are not read yet, with their paths (one being read by another job
    // makes Enqueue share that job).
    void UnreadForms(const std::string& side, const void* shp_mem, std::vector<std::pair<std::string, std::string>>& files);
    // How many forms BindHd would give the entry, as far as that is known without reading a file.
    int CountForms(const Entry& e, const void* shp_mem, int theater) const;
    // Art asked for ahead (a frame_hint below 0) waits behind all that is being drawn.
    uint64_t Enqueue(std::vector<std::pair<std::string, std::string>>&& files, int frame_hint, bool plain = false, bool shadow_only = false, bool no_source_cache = false);
    // Art asked for ahead is drawn now: its read goes before the others.
    void PutFirst(uint64_t job);
    static void ReadAsync(AsyncJob& job);
    void WorkerLoop();
    void StopWorker();
    // Under async_mutex_, on the drawing thread.
    void StartWorker() {
        if (async_worker_.joinable()) return;
        async_stop_ = false;
        Crc32(nullptr, 0);  // Its table is made on first use: made here, before the reader could race for it (Parse).
        async_worker_ = std::thread([this] { WorkerLoop(); });
    }
    // Art was given back: what is queued or read for it is dropped at once, so the art of the next map waits behind none of
    // it, and whatever waited on it asks again. The job being read now is not taken in either (PollAsync, epoch).
    void NewEpoch() {
        ++release_epoch_;
        inflight_.clear();
        std::deque<std::unique_ptr<AsyncJob>> todo;
        std::vector<std::unique_ptr<AsyncJob>> done;
        {
            std::lock_guard queue(async_mutex_);
            todo.swap(async_todo_);
            done.swap(async_done_);
            has_completed_async_.store(false, std::memory_order_release);
        }
        for (auto& entry : entries_) entry.second.pending = 0;
    }
    // Under async_mutex_: the reader put a job in async_done_, or PollAsync took them all.
    void NoteDone() { has_completed_async_.store(true, std::memory_order_release); }
    void ClearDone() { has_completed_async_.store(false, std::memory_order_release); }
    void NoteAny() { has_any_.store(!entries_.empty(), std::memory_order_release); }
    static bool Matches(const TcSprite& sprite, const void* shp_mem);
    void BindForms(Entry& e, const std::string& side, const void* shp_mem);
    void Reject(const std::string& message, const std::string& as);
    std::unique_ptr<TcSprite> Load(ReadFn reader, const std::string& side, bool& found, const std::string& as = std::string(), bool shadow_only = false, bool no_source_cache = false);
    int LoadHd(const std::string& side, bool& found, bool shadow_only = false, bool no_source_cache = false);
    bool Fits(const TcSprite& sprite, const std::string& side, const void* shp_mem);
    void Log(const std::string& line) const { if (log_) log_(line.c_str()); }

    ReadFn reader_ = nullptr, hd_reader_ = nullptr;
    LogFn log_ = nullptr;
    // A mixed reader can re-enter the registry through the MIX retrieval hook.
    mutable std::recursive_mutex mutex_;
    std::string source_path_;
    uint64_t generation_ = 0;
    inline static thread_local std::optional<uint32_t> wearer_;
    inline static thread_local int form_ = 0;
    bool reading_mixed_ = false;
    int loaded_ = 0, rejected_ = 0;
    std::string last_message_, last_rejection_;
    std::vector<std::vector<std::string>> theaters_;
    std::unordered_map<const void*, Entry> entries_;    // By shp_mem.
    std::unordered_map<std::string, LookFiles> plain_files_;    // Plain pictures looked for so far, by the SHP's name without its extension.
    std::unordered_set<std::string> dropped_;           // Those of them that ReleaseDropped has to look at.
    std::unordered_set<std::string> refused_;           // Likewise, without a folder.
    std::unordered_map<std::string, int> hd_files_;     // HD files read so far -> index in sprites_, or -1.
    std::vector<std::unique_ptr<TcSprite>> sprites_;    // The HD art read. Null where the art was given back.
    struct StubHeader {
        short header[4] = {};
    };
    std::unordered_map<std::string, std::unique_ptr<StubHeader>> stubs_; // 0-pixel ShapeSet header stubs for standalone .TC32 sprites.
    int kept_theater_ = NOT_YET;                        // What ReleaseHd last left the HD art for.
    bool kept_hd_ = true;

    LocateFn locate_ = nullptr;
    std::atomic<bool> has_any_{false};                  // !entries_.empty(), for Any().
    uint64_t release_epoch_ = 1;
    uint64_t next_job_ = 0;
    std::unordered_map<std::string, uint64_t> inflight_;  // HD files being read -> the job reading them.
    enum { HD_READ_TRIES = 3 };                         // Background reads of a HD file that fail to open or read before it counts as missing.
    std::unordered_map<std::string, int> hd_retries_;   // HD files whose reads failed that way so far -> how often.
    // Shared with the background reader; it takes no other lock of the registry.
    std::mutex async_mutex_;
    std::condition_variable async_wake_;
    std::condition_variable async_done_cv_;
    std::deque<std::unique_ptr<AsyncJob>> async_todo_;
    std::vector<std::unique_ptr<AsyncJob>> async_done_;
    std::atomic<bool> has_completed_async_{false};      // !async_done_.empty(), for PollAsyncIfDone without the lock.
    bool async_stop_ = false;
    WorkerHooks async_hooks_;
    std::thread async_worker_;
};

}  // namespace tc32
