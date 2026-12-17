// plugbench - host CLAP minimale per test di prestazione offline (macOS / Windows / Linux).
//
// Per ogni configurazione (combinazione di parametri) x sample rate x block size crea un'istanza
// nuova del plugin e misura:
//   - tempo di process() per blocco: media, p50, p95, p99, max (microsecondi)
//   - carico DSP = tempo medio / durata del blocco (%), anche al p99
//   - CPU totale del processo (tutti i thread, utile con Threads > 1) / durata audio (%)
//   - blocchi oltre il budget real-time (%)
//   - RAM: heap allocato dall'istanza dopo activate e dopo il processing (MB), RSS del processo
//   - latenza riportata all'host (clap.latency) e latenza misurata con risposta all'impulso
//   - tempo di init e di activate (ms)
// Il binario CLAP contiene lo stesso codice DSP del VST3 (stesso wrapper DPF).
//
// Uso:
//   plugbench <plugin.clap> --list
//   plugbench <plugin.clap> --out file.csv [--sr 44100,48000] [--block 64,512]
//             [--secs 2] [--warm 0.5] [--axis "Nome"] [--axis "Nome=1,2,3"]
//             [--set "Nome=valore"] [--preset "etichetta|Pattern=valore;Pattern2=valore"]
//             [--max-configs 20000] [--no-latency] [--index 0]
//   I nomi accettano '*' come jolly (es. "* On=0" = tutti i parametri che finiscono con " On").
#include "clap/entry.h"
#include "clap/plugin-factory.h"
#include "clap/plugin.h"
#include "clap/host.h"
#include "clap/events.h"
#include "clap/ext/params.h"
#include "clap/ext/latency.h"
#include "clap/ext/audio-ports.h"
#include "clap/ext/note-ports.h"
#include "clap/ext/thread-check.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <sys/stat.h>

#if defined(_WIN32)
#  define NOMINMAX
#  include <windows.h>
#  include <psapi.h>
#else
#  include <dlfcn.h>
#  include <dirent.h>
#  include <sys/resource.h>
#  include <unistd.h>
#  if defined(__APPLE__)
#    include <mach/mach.h>
#  endif
#endif
#if defined(__x86_64__) || defined(_M_X64)
#  include <xmmintrin.h>
#endif

#if defined(__APPLE__)
static const char* kOS = "macos";
#elif defined(_WIN32)
static const char* kOS = "windows";
#else
static const char* kOS = "linux";
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
static const char* kArch = "arm64";
#else
static const char* kArch = "x86_64";
#endif

using Clock = std::chrono::steady_clock;
static double msSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

// ---------------- sistema: memoria, CPU, denormali ----------------
static double rssMB() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS c{}; GetProcessMemoryInfo(GetCurrentProcess(), &c, sizeof c);
    return c.WorkingSetSize / 1048576.0;
#elif defined(__APPLE__)
    mach_task_basic_info i{}; mach_msg_type_number_t n = MACH_TASK_BASIC_INFO_COUNT;
    task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&i, &n);
    return i.resident_size / 1048576.0;
#else
    long pages = 0, rss = 0; FILE* f = std::fopen("/proc/self/statm", "r");
    if (f) { if (std::fscanf(f, "%ld %ld", &pages, &rss) != 2) rss = 0; std::fclose(f); }
    return rss * (double)sysconf(_SC_PAGESIZE) / 1048576.0;
#endif
}
// memoria propria del processo: phys_footprint (macOS, = colonna "Memoria" di Monitoraggio Attivita'),
// PrivateUsage (Windows), RSS (Linux). Va letta in un processo che ospita una sola istanza misurata:
// run_all.sh lancia un processo per ogni configurazione nella sezione memoria.
static double heapMB() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS_EX c{};
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&c, sizeof c);
    return c.PrivateUsage / 1048576.0;
#elif defined(__APPLE__)
    task_vm_info_data_t v{}; mach_msg_type_number_t n = TASK_VM_INFO_COUNT;
    task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&v, &n);
    return v.phys_footprint / 1048576.0;
#else
    return rssMB();
#endif
}
static double cpuSec() {
#if defined(_WIN32)
    FILETIME a, b, k, u; GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
    auto t = [](FILETIME f) { return (double)(((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime) * 1e-7; };
    return t(k) + t(u);
#else
    rusage u{}; getrusage(RUSAGE_SELF, &u);
    return u.ru_utime.tv_sec + u.ru_utime.tv_usec * 1e-6 + u.ru_stime.tv_sec + u.ru_stime.tv_usec * 1e-6;
#endif
}
static void denormalsOff() {   // come fanno i DAW sul thread audio
#if defined(__x86_64__) || defined(_M_X64)
    _mm_setcsr(_mm_getcsr() | 0x8040);
#elif defined(__aarch64__)
    uint64_t r; asm volatile("mrs %0, fpcr" : "=r"(r)); r |= (1ull << 24); asm volatile("msr fpcr, %0" ::"r"(r));
#endif
}

// ---------------- caricamento libreria ----------------
static std::string binaryOf(std::string p) {
#if defined(__APPLE__)
    struct stat s{};
    if (stat(p.c_str(), &s) == 0 && S_ISDIR(s.st_mode)) {
        while (!p.empty() && p.back() == '/') p.pop_back();
        std::string base = p.substr(p.find_last_of('/') + 1);
        base = base.substr(0, base.rfind('.'));
        std::string dir = p + "/Contents/MacOS/", f = dir + base;
        if (stat(f.c_str(), &s) == 0) return f;
        if (DIR* d = opendir(dir.c_str())) {
            while (dirent* e = readdir(d)) if (e->d_name[0] != '.') { f = dir + e->d_name; break; }
            closedir(d);
        }
        return f;
    }
#endif
    return p;
}
static void* openLib(const std::string& f) {
#if defined(_WIN32)
    return (void*)LoadLibraryA(f.c_str());
#else
    void* h = dlopen(f.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!h) std::fprintf(stderr, "dlopen: %s\n", dlerror());
    return h;
#endif
}
static void* symOf(void* h, const char* s) {
#if defined(_WIN32)
    return (void*)GetProcAddress((HMODULE)h, s);
#else
    return dlsym(h, s);
#endif
}

// ---------------- host ----------------
static bool gRestart = false, gCallback = false;
static const clap_host_latency_t kHLat{ [](const clap_host_t*) {} };
static const clap_host_params_t kHPar{ [](const clap_host_t*, clap_param_rescan_flags) {},
                                       [](const clap_host_t*, clap_id, clap_param_clear_flags) {},
                                       [](const clap_host_t*) {} };
static const clap_host_thread_check_t kHTc{ [](const clap_host_t*) { return true; },
                                            [](const clap_host_t*) { return true; } };
static const void* hostExt(const clap_host_t*, const char* id) {
    if (!std::strcmp(id, CLAP_EXT_LATENCY)) return &kHLat;
    if (!std::strcmp(id, CLAP_EXT_PARAMS)) return &kHPar;
    if (!std::strcmp(id, CLAP_EXT_THREAD_CHECK)) return &kHTc;
    return nullptr;
}
static clap_host_t gHost{ CLAP_VERSION_INIT, nullptr, "plugbench", "gabbriellini", "", "1.0", hostExt,
                          [](const clap_host_t*) { gRestart = true; },
                          [](const clap_host_t*) {},
                          [](const clap_host_t*) { gCallback = true; } };

// ---------------- eventi ----------------
struct InEv {
    std::vector<clap_event_param_value_t> pv;
    std::vector<clap_event_note_t> nt;
    std::vector<const clap_event_header_t*> h;
    clap_input_events_t list{ this,
        [](const clap_input_events_t* l) -> uint32_t { return (uint32_t)((InEv*)l->ctx)->h.size(); },
        [](const clap_input_events_t* l, uint32_t i) -> const clap_event_header_t* { return ((InEv*)l->ctx)->h[i]; } };
    void param(clap_id id, double v) {
        clap_event_param_value_t e{};
        e.header = { sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
        e.param_id = id; e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1; e.value = v;
        pv.push_back(e);
    }
    void note(bool on, int key, uint32_t time) {
        clap_event_note_t e{};
        e.header = { sizeof e, time, CLAP_CORE_EVENT_SPACE_ID, (uint16_t)(on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0 };
        e.note_id = -1; e.port_index = 0; e.channel = 0; e.key = (int16_t)key; e.velocity = 0.8;
        nt.push_back(e);
    }
    void build() { h.clear(); for (auto& e : pv) h.push_back(&e.header); for (auto& e : nt) h.push_back(&e.header); }
};
static const clap_output_events_t kOutEv{ nullptr, [](const clap_output_events_t*, const clap_event_header_t*) { return true; } };

// ---------------- plugin ----------------
struct Par { clap_id id; std::string name; double mn, mx, def; bool stepped; };
struct Cfg { std::string label, preset; std::vector<std::pair<clap_id, double>> v; };

static const clap_plugin_factory_t* gFac = nullptr;
static std::string gPid, gName;

struct Inst {
    const clap_plugin_t* p = nullptr;
    const clap_plugin_params_t* par = nullptr;
    const clap_plugin_latency_t* lat = nullptr;
    std::vector<uint32_t> inCh, outCh;
    bool notes = false;
    double initMs = 0;

    bool create() {
        auto t = Clock::now();
        p = gFac->create_plugin(gFac, &gHost, gPid.c_str());
        if (!p || !p->init(p)) return false;
        initMs = msSince(t);
        par = (const clap_plugin_params_t*)p->get_extension(p, CLAP_EXT_PARAMS);
        lat = (const clap_plugin_latency_t*)p->get_extension(p, CLAP_EXT_LATENCY);
        if (auto ap = (const clap_plugin_audio_ports_t*)p->get_extension(p, CLAP_EXT_AUDIO_PORTS))
            for (int io = 1; io >= 0; --io)
                for (uint32_t i = 0; i < ap->count(p, io); ++i) {
                    clap_audio_port_info_t inf{}; ap->get(p, i, io, &inf);
                    (io ? inCh : outCh).push_back(inf.channel_count);
                }
        if (auto np = (const clap_plugin_note_ports_t*)p->get_extension(p, CLAP_EXT_NOTE_PORTS))
            notes = np->count(p, true) > 0;
        return true;
    }
    void mainThread() { if (gCallback) { gCallback = false; p->on_main_thread(p); } }
    void destroy() { if (p) p->destroy(p); p = nullptr; }
    long latency() const { return lat ? (long)lat->get(p) : 0; }
    std::vector<Par> params() const {
        std::vector<Par> r;
        if (!par) return r;
        for (uint32_t i = 0; i < par->count(p); ++i) {
            clap_param_info_t inf{}; par->get_info(p, i, &inf);
            if (inf.flags & CLAP_PARAM_IS_READONLY) continue;   // parametri di uscita (meter)
            r.push_back({ inf.id, inf.name, inf.min_value, inf.max_value, inf.default_value,
                          (inf.flags & CLAP_PARAM_IS_STEPPED) != 0 });
        }
        return r;
    }
};

struct Bufs {
    std::vector<std::vector<float>> data;
    std::vector<std::vector<float*>> ptr;
    std::vector<clap_audio_buffer_t> b;
    void make(const std::vector<uint32_t>& ch, int n) {
        data.clear(); ptr.clear(); b.clear(); ptr.resize(ch.size());
        for (auto c : ch) for (uint32_t k = 0; k < c; ++k) data.emplace_back(n, 0.f);
        size_t k = 0;
        for (size_t i = 0; i < ch.size(); ++i) {
            for (uint32_t c = 0; c < ch[i]; ++c) ptr[i].push_back(data[k++].data());
            clap_audio_buffer_t a{}; a.data32 = ptr[i].data(); a.channel_count = ch[i];
            b.push_back(a);
        }
    }
};

struct Res {
    double initMs = 0, actMs = 0, ramAct = 0, ramRun = 0, mean = 0, p50 = 0, p95 = 0, p99 = 0, mx = 0,
           load = 0, loadP99 = 0, cpuPct = 0, over = 0;
    double rss = 0;
    long repLat = 0, repLatEnd = 0, latPeak = -1, latOnset = -1;
    bool ok = false;
};

static uint32_t gRng = 0x9E3779B9u;
static inline float noise() { gRng ^= gRng << 13; gRng ^= gRng >> 17; gRng ^= gRng << 5; return (gRng * 2.3283064e-10f - 0.5f) * 0.5f; }

struct Runner {
    Inst I; Bufs in, out; clap_process_t pr{}; InEv empty;
    int block = 512; double sr = 48000;

    bool start(const Cfg& c, double sr_, int block_, Res& r, bool nz = true) {
        sr = sr_; block = block_;
        if (!I.create()) return false;
        r.initMs = I.initMs;
        InEv ev; for (auto& kv : c.v) ev.param(kv.first, kv.second); ev.build();
        if (I.par && I.par->flush) I.par->flush(I.p, &ev.list, &kOutEv);   // parametri prima di activate
        I.mainThread();
        gRestart = false;
        auto t = Clock::now();
        if (!I.p->activate(I.p, sr, 1, (uint32_t)block)) return false;
        r.actMs = msSince(t);
        I.p->start_processing(I.p);
        in.make(I.inCh, block); out.make(I.outCh, block);
        empty.build();
        pr = {}; pr.frames_count = (uint32_t)block;
        pr.audio_inputs = in.b.data(); pr.audio_inputs_count = (uint32_t)in.b.size();
        pr.audio_outputs = out.b.data(); pr.audio_outputs_count = (uint32_t)out.b.size();
        pr.out_events = &kOutEv;
        // primo blocco: di nuovo i parametri (anche via process) ed eventuali note
        InEv first; for (auto& kv : c.v) first.param(kv.first, kv.second);
        if (I.notes) for (int k : { 48, 55, 60, 64 }) first.note(true, k, 0);
        first.build();
        fill(nz); proc(&first);
        if (gRestart) restart();
        return true;
    }
    void restart() {
        gRestart = false;
        I.p->stop_processing(I.p); I.p->deactivate(I.p);
        I.p->activate(I.p, sr, 1, (uint32_t)block); I.p->start_processing(I.p);
    }
    void fill(bool nz) { for (auto& ch : in.data) for (auto& s : ch) s = nz ? noise() : 0.f; }
    double proc(InEv* e) {
        pr.in_events = e ? &e->list : &empty.list;
        auto t = Clock::now();
        I.p->process(I.p, &pr);
        const double us = std::chrono::duration<double, std::micro>(Clock::now() - t).count();
        pr.steady_time += block;
        I.mainThread();
        return us;
    }
    void stop() { if (I.p) { I.p->stop_processing(I.p); I.p->deactivate(I.p); } I.destroy(); }
};

static double pct(std::vector<double>& v, double q) {
    if (v.empty()) return 0;
    size_t k = std::min(v.size() - 1, (size_t)std::llround(q * (v.size() - 1)));
    std::nth_element(v.begin(), v.begin() + k, v.end());
    return v[k];
}

static Res runOne(const Cfg& c, double sr, int block, double secs, double warm, bool doLat) {
    Res r;
    const double r0 = heapMB();
    {
        Runner R;
        if (!R.start(c, sr, block, r)) { R.stop(); return r; }
        r.ramAct = heapMB() - r0;
        r.repLat = R.I.latency();
        const double budget = 1e6 * block / sr;
        const int nw = std::max(1, (int)std::lround(warm * sr / block));
        const int nm = std::max(1, (int)std::lround(secs * sr / block));
        for (int i = 0; i < nw; ++i) { R.fill(true); R.proc(nullptr); if (gRestart) R.restart(); }
        std::vector<double> t; t.reserve(nm);
        const double c0 = cpuSec();
        for (int i = 0; i < nm; ++i) { R.fill(true); t.push_back(R.proc(nullptr)); }
        const double c1 = cpuSec();
        r.ramRun = heapMB() - r0;
        r.rss = rssMB();
        r.repLatEnd = R.I.latency();
        double sum = 0; int over = 0;
        for (double x : t) { sum += x; if (x > budget) ++over; }
        r.mean = sum / t.size(); r.mx = *std::max_element(t.begin(), t.end());
        r.p50 = pct(t, 0.50); r.p95 = pct(t, 0.95); r.p99 = pct(t, 0.99);
        r.load = 100.0 * r.mean / budget; r.loadP99 = 100.0 * r.p99 / budget;
        r.cpuPct = 100.0 * (c1 - c0) / (nm * (double)block / sr);
        r.over = 100.0 * over / t.size();
        R.stop();
    }
    if (doLat) {   // istanza nuova: silenzio, poi impulso (o nota) in k0; latenza = indice - k0
        Res tmp; Runner R;
        if (R.start(c, sr, block, tmp, false)) {
            const long k0 = ((long)(0.25 * sr) / block + 1) * (long)block + block / 3;
            const long total = k0 + std::max<long>((long)sr, 4 * std::max(r.repLatEnd, 1L));
            if (R.I.notes) {   // rilascia le note del primo blocco e attende il silenzio
                InEv off; for (int k : { 48, 55, 60, 64 }) off.note(false, k, 0); off.build();
                R.fill(false); R.proc(&off);
                for (int i = 0; i < (int)(2 * sr / block); ++i) R.proc(nullptr);
            }
            std::vector<float> env; env.reserve(total + block);
            for (long n = 0; n < total; n += block) {
                R.fill(false);
                InEv ev; InEv* e = nullptr;
                if (k0 >= n && k0 < n + block) {
                    if (R.I.notes) { ev.note(true, 60, (uint32_t)(k0 - n)); ev.build(); e = &ev; }
                    else if (!R.in.data.empty()) R.in.data[0][k0 - n] = 1.f;
                }
                R.proc(e);
                for (int i = 0; i < block; ++i) {
                    float m = 0;
                    for (auto& ch : R.out.data) m = std::max(m, std::fabs(ch[i]));
                    env.push_back(m);
                }
            }
            float pk = 0; long ip = -1;
            for (long i = k0; i < (long)env.size(); ++i) if (env[i] > pk) { pk = env[i]; ip = i; }
            if (pk > 1e-9f) {
                r.latPeak = ip - k0;
                for (long i = k0; i < (long)env.size(); ++i) if (env[i] > pk * 1e-3f) { r.latOnset = i - k0; break; }
            }
        }
        R.stop();
    }
    r.ok = true;
    return r;
}

// ---------------- griglia ----------------
static bool glob(const char* p, const char* s) {
    if (!*p) return !*s;
    if (*p == '*') return glob(p + 1, s) || (*s && glob(p, s + 1));
    return *s && *p == *s && glob(p + 1, s + 1);
}
static std::vector<std::string> split(const std::string& s, char d) {
    std::vector<std::string> r; size_t a = 0;
    for (;;) { size_t b = s.find(d, a); r.push_back(s.substr(a, b - a)); if (b == std::string::npos) break; a = b + 1; }
    return r;
}
static std::string fmtNum(double v) { char b[32]; std::snprintf(b, sizeof b, "%g", v); return b; }

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "uso: plugbench <plugin.clap> [--list | --out f.csv ...]\n"); return 1; }
    denormalsOff();
    std::string path = argv[1], outPath;
    std::vector<double> srs{ 48000 }; std::vector<int> blocks{ 512 };
    double secs = 2, warm = 0.5; long maxCfg = 20000; bool list = false, doLat = true; int index = 0;
    std::vector<std::string> axes, sets, presets;
    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        auto nx = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "manca valore per %s\n", a.c_str()); std::exit(1); } return argv[++i]; };
        if (a == "--list") list = true;
        else if (a == "--out") outPath = nx();
        else if (a == "--sr") { srs.clear(); for (auto& s : split(nx(), ',')) srs.push_back(std::atof(s.c_str())); }
        else if (a == "--block") { blocks.clear(); for (auto& s : split(nx(), ',')) blocks.push_back(std::atoi(s.c_str())); }
        else if (a == "--secs") secs = std::atof(nx().c_str());
        else if (a == "--warm") warm = std::atof(nx().c_str());
        else if (a == "--axis") axes.push_back(nx());
        else if (a == "--set") sets.push_back(nx());
        else if (a == "--preset") presets.push_back(nx());
        else if (a == "--max-configs") maxCfg = std::atol(nx().c_str());
        else if (a == "--no-latency") doLat = false;
        else if (a == "--index") index = std::atoi(nx().c_str());
        else { std::fprintf(stderr, "opzione sconosciuta: %s\n", a.c_str()); return 1; }
    }

    void* lib = openLib(binaryOf(path));
    if (!lib) { std::fprintf(stderr, "impossibile caricare %s\n", path.c_str()); return 1; }
    auto entry = (const clap_plugin_entry_t*)symOf(lib, "clap_entry");
    if (!entry || !entry->init(path.c_str())) { std::fprintf(stderr, "clap_entry non valido\n"); return 1; }
    gFac = (const clap_plugin_factory_t*)entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
    if (!gFac || (int)gFac->get_plugin_count(gFac) <= index) { std::fprintf(stderr, "factory vuota\n"); return 1; }
    auto desc = gFac->get_plugin_descriptor(gFac, index);
    gPid = desc->id; gName = desc->name;

    Inst probe;
    if (!probe.create()) { std::fprintf(stderr, "init fallito\n"); return 1; }
    const std::vector<Par> P = probe.params();
    if (list) {
        std::printf("plugin: %s (%s)  os=%s arch=%s\n", gName.c_str(), gPid.c_str(), kOS, kArch);
        std::printf("porte audio in:"); for (auto c : probe.inCh) std::printf(" %u", c);
        std::printf("  out:"); for (auto c : probe.outCh) std::printf(" %u", c);
        std::printf("  note-in: %s  latenza default: %ld\n", probe.notes ? "si" : "no", probe.latency());
        std::printf("%-6s %-28s %10s %10s %10s  %s\n", "id", "nome", "min", "max", "default", "tipo");
        for (auto& p : P)
            std::printf("%-6u %-28s %10g %10g %10g  %s\n", p.id, p.name.c_str(), p.mn, p.mx, p.def, p.stepped ? "discreto" : "continuo");
        probe.destroy(); entry->deinit(); return 0;
    }
    // la sonda resta viva fino alla fine: la sua memoria fa parte della base e non viene riusata
    if (outPath.empty()) { std::fprintf(stderr, "serve --out\n"); return 1; }

    auto match = [&](const std::string& pat) { std::vector<const Par*> r; for (auto& p : P) if (glob(pat.c_str(), p.name.c_str())) r.push_back(&p); return r; };
    auto parseKV = [&](const std::string& s, std::vector<std::pair<clap_id, double>>& dst) {
        size_t eq = s.rfind('=');
        if (eq == std::string::npos) { std::fprintf(stderr, "atteso Nome=valore: %s\n", s.c_str()); std::exit(1); }
        auto m = match(s.substr(0, eq));
        if (m.empty()) std::fprintf(stderr, "ATTENZIONE: nessun parametro corrisponde a '%s' (ignorato)\n", s.substr(0, eq).c_str());
        for (auto p : m) dst.push_back({ p->id, std::atof(s.c_str() + eq + 1) });
    };

    std::vector<std::pair<clap_id, double>> base;
    for (auto& s : sets) parseKV(s, base);

    struct Axis { const Par* p; std::vector<double> v; };
    std::vector<Axis> ax;
    for (auto& a : axes) {
        size_t eq = a.find('=');
        auto m = match(a.substr(0, eq));
        if (m.empty()) { std::fprintf(stderr, "ATTENZIONE: asse '%s' non presente in %s (ignorato)\n", a.c_str(), gName.c_str()); continue; }
        Axis A{ m[0], {} };
        if (eq != std::string::npos) for (auto& s : split(a.substr(eq + 1), ',')) A.v.push_back(std::atof(s.c_str()));
        else if (A.p->stepped) for (double x = A.p->mn; x <= A.p->mx + 1e-9; x += 1) A.v.push_back(x);
        else A.v = { A.p->mn, A.p->def, A.p->mx };
        ax.push_back(A);
    }
    struct Pre { std::string label; std::vector<std::pair<clap_id, double>> v; };
    std::vector<Pre> pre;
    for (auto& s : presets) {
        size_t bar = s.find('|');
        Pre q{ s.substr(0, bar), {} };
        if (bar != std::string::npos) for (auto& kv : split(s.substr(bar + 1), ';')) if (!kv.empty()) parseKV(kv, q.v);
        pre.push_back(q);
    }
    if (pre.empty()) pre.push_back({ "default", {} });

    long n = (long)pre.size() * srs.size() * blocks.size();
    for (auto& A : ax) n *= (long)A.v.size();
    std::fprintf(stderr, "%s: %ld esecuzioni (%zu assi, %zu preset, %zu sr, %zu block)\n", gName.c_str(), n, ax.size(), pre.size(), srs.size(), blocks.size());
    if (n > maxCfg) { std::fprintf(stderr, "troppe combinazioni (> %ld): riduci gli assi o usa --max-configs\n", maxCfg); return 1; }

    struct stat st{};
    const bool header = stat(outPath.c_str(), &st) != 0 || st.st_size == 0;
    FILE* f = std::fopen(outPath.c_str(), "a");
    if (!f) { std::fprintf(stderr, "impossibile scrivere %s\n", outPath.c_str()); return 1; }
    if (header)
        std::fprintf(f, "os,arch,plugin,preset,config,sr,block,init_ms,activate_ms,ram_activate_mb,ram_run_mb,"
                        "reported_latency,reported_latency_end,measured_latency_peak,measured_latency_onset,"
                        "mean_us,p50_us,p95_us,p99_us,max_us,dsp_load_pct,dsp_load_p99_pct,cpu_total_pct,overruns_pct,process_rss_mb\n");

    std::vector<size_t> idx(ax.size(), 0);
    long done = 0; auto t0 = Clock::now();
    for (;;) {
        for (auto& q : pre)
            for (double sr : srs)
                for (int bl : blocks) {
                    Cfg c; c.preset = q.label; c.v = base;
                    for (auto& kv : q.v) c.v.push_back(kv);
                    std::string lab;
                    for (size_t i = 0; i < ax.size(); ++i) {
                        c.v.push_back({ ax[i].p->id, ax[i].v[idx[i]] });
                        lab += (i ? ";" : "") + ax[i].p->name + "=" + fmtNum(ax[i].v[idx[i]]);
                    }
                    Res r = runOne(c, sr, bl, secs, warm, doLat);
                    std::fprintf(f, "%s,%s,\"%s\",\"%s\",\"%s\",%g,%d,%.3f,%.3f,%.3f,%.3f,%ld,%ld,%ld,%ld,"
                                    "%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.1f\n",
                                 kOS, kArch, gName.c_str(), q.label.c_str(), lab.c_str(), sr, bl, r.initMs, r.actMs, r.ramAct, r.ramRun,
                                 r.repLat, r.repLatEnd, r.latPeak, r.latOnset, r.mean, r.p50, r.p95, r.p99, r.mx,
                                 r.load, r.loadP99, r.cpuPct, r.over, r.rss);
                    std::fflush(f);
                    ++done;
                    if (!r.ok) std::fprintf(stderr, "ERRORE: %s %s sr=%g block=%d\n", q.label.c_str(), lab.c_str(), sr, bl);
                    if (done % 20 == 0 || done == n) {
                        const double el = msSince(t0) / 1000.0;
                        std::fprintf(stderr, "  %ld/%ld  (%.0f s trascorsi, ~%.0f s rimanenti)\n", done, n, el, el / done * (n - done));
                    }
                }
        size_t i = 0;
        for (; i < ax.size(); ++i) { if (++idx[i] < ax[i].v.size()) break; idx[i] = 0; }
        if (i == ax.size()) break;
    }
    std::fclose(f);
    probe.destroy();
    entry->deinit();
    return 0;
}
