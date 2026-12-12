// Offline renderer: render <in.wav> <out.wav> [key=value ...]
// Reads/writes 32-bit float or 16/24-bit PCM WAV (writes float).
#include "../engine/ClipperEngine.h"
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

static bool readWav (const char* path, std::vector<std::vector<double>>& ch, int& sr)
{
    FILE* f = std::fopen (path, "rb"); if (! f) return false;
    char id[4]; uint32_t sz; std::fread (id, 1, 4, f); std::fread (&sz, 4, 1, f); std::fread (id, 1, 4, f);
    uint16_t fmt = 0, nch = 0, bits = 0; uint32_t rate = 0;
    while (std::fread (id, 1, 4, f) == 4 && std::fread (&sz, 4, 1, f) == 1)
    {
        if (! std::memcmp (id, "fmt ", 4))
        {
            std::vector<uint8_t> b (sz); std::fread (b.data(), 1, sz, f);
            std::memcpy (&fmt, &b[0], 2); std::memcpy (&nch, &b[2], 2); std::memcpy (&rate, &b[4], 4); std::memcpy (&bits, &b[14], 2);
            if (fmt == 0xFFFE) std::memcpy (&fmt, &b[24], 2);
        }
        else if (! std::memcmp (id, "data", 4))
        {
            const int bps = bits / 8; const size_t n = sz / (size_t) (bps * nch);
            ch.assign (nch, std::vector<double> (n));
            std::vector<uint8_t> b (sz); std::fread (b.data(), 1, sz, f);
            for (size_t i = 0; i < n; ++i)
                for (int c = 0; c < nch; ++c)
                {
                    const uint8_t* p = &b[(i * nch + c) * bps];
                    double v = 0;
                    if (fmt == 3 && bits == 32) { float x; std::memcpy (&x, p, 4); v = x; }
                    else if (bits == 16) { int16_t x; std::memcpy (&x, p, 2); v = x / 32768.0; }
                    else if (bits == 24) { int32_t x = (p[0] << 8) | (p[1] << 16) | (p[2] << 24); v = (x >> 8) / 8388608.0; }
                    ch[c][i] = v;
                }
            sr = (int) rate; std::fclose (f); return true;
        }
        else std::fseek (f, sz + (sz & 1), SEEK_CUR);
    }
    std::fclose (f); return false;
}

static void writeWav (const char* path, const std::vector<std::vector<double>>& ch, int sr)
{
    FILE* f = std::fopen (path, "wb");
    const uint16_t nch = (uint16_t) ch.size(), fmt = 3, bits = 32, align = nch * 4;
    const uint32_t n = (uint32_t) ch[0].size(), data = n * align, rate = (uint32_t) sr, brate = rate * align, riff = 36 + data, fsz = 16;
    std::fwrite ("RIFF", 1, 4, f); std::fwrite (&riff, 4, 1, f); std::fwrite ("WAVEfmt ", 1, 8, f);
    std::fwrite (&fsz, 4, 1, f); std::fwrite (&fmt, 2, 1, f); std::fwrite (&nch, 2, 1, f); std::fwrite (&rate, 4, 1, f);
    std::fwrite (&brate, 4, 1, f); std::fwrite (&align, 2, 1, f); std::fwrite (&bits, 2, 1, f);
    std::fwrite ("data", 1, 4, f); std::fwrite (&data, 4, 1, f);
    for (uint32_t i = 0; i < n; ++i) for (auto& c : ch) { float x = (float) c[i]; std::fwrite (&x, 4, 1, f); }
    std::fclose (f);
}

int main (int argc, char** argv)
{
    if (argc < 3) { std::fprintf (stderr, "usage: render in.wav out.wav [key=value]...\n"); return 1; }
    std::vector<std::vector<double>> ch; int sr = 0;
    if (! readWav (argv[1], ch, sr)) { std::fprintf (stderr, "cannot read %s\n", argv[1]); return 1; }
    clpn::Params p;
    for (int a = 3; a < argc; ++a)
    {
        std::string s = argv[a]; auto eq = s.find ('='); if (eq == std::string::npos) continue;
        const std::string k = s.substr (0, eq); const double v = std::atof (s.c_str() + eq + 1);
        if (k == "in") p.inputDb = v; else if (k == "rms") p.rmsOn = v > 0.5; else if (k == "headroom") p.headroomDb = v;
        else if (k == "color") p.color = v / 100.0; else if (k == "rmsf") p.rmsFiltersOn = v > 0.5;
        else if (k == "rmslo") p.rmsLowHz = v; else if (k == "rmshi") p.rmsHighHz = v;
        else if (k == "peak") p.peakOn = v > 0.5; else if (k == "ceil") p.ceilingDb = v; else if (k == "knee") p.knee = v / 100.0;
        else if (k == "peakf") p.peakFiltersOn = v > 0.5; else if (k == "peaklo") p.peakLowHz = v; else if (k == "peakhi") p.peakHighHz = v;
        else if (k == "aud") p.audition = v > 0.5; else if (k == "mix") p.mix = v / 100.0; else if (k == "out") p.outputDb = v;
        else std::fprintf (stderr, "unknown key %s\n", k.c_str());
    }
    clpn::ClipperEngine e;
    e.prepare (sr, 512, (int) ch.size());
    e.setParams (p); e.reset();
    const int n = (int) ch[0].size();
    std::vector<double*> ptr; for (auto& c : ch) ptr.push_back (c.data());
    for (int pos = 0; pos < n; pos += 512)
    {
        const int len = std::min (512, n - pos);
        std::vector<double*> q; for (auto* c : ptr) q.push_back (c + pos);
        e.process (q.data(), len);
    }
    writeWav (argv[2], ch, sr);
    return 0;
}
