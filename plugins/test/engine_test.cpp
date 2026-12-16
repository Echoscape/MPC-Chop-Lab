// Engine test: analysis, slicing modes, pads, flip (free + host-synced), file loading, FX, no NaNs.
#include "chop_engine.h"
#include <cassert>
using namespace chop;
static void writeWav(const char* path, const std::vector<float>& L, const std::vector<float>& R, int sr) {
    FILE* f = fopen(path, "wb"); uint32_t n = (uint32_t)L.size(), data = n * 4, riff = 36 + data;
    fwrite("RIFF",1,4,f); fwrite(&riff,4,1,f); fwrite("WAVEfmt ",1,8,f); uint32_t fl=16; uint16_t fmt=1,ch=2,bits=16,ba=4; uint32_t srr=sr, br=sr*4;
    fwrite(&fl,4,1,f); fwrite(&fmt,2,1,f); fwrite(&ch,2,1,f); fwrite(&srr,4,1,f); fwrite(&br,4,1,f); fwrite(&ba,2,1,f); fwrite(&bits,2,1,f);
    fwrite("data",1,4,f); fwrite(&data,4,1,f);
    for (uint32_t i=0;i<n;i++){ int16_t a=(int16_t)std::max(-32767.f,std::min(32767.f,L[i]*32767)), b=(int16_t)std::max(-32767.f,std::min(32767.f,R[i]*32767)); fwrite(&a,2,1,f); fwrite(&b,2,1,f);} fclose(f);
}
struct Run { std::vector<float> L, R; };
static Run render(Engine& e, double secs, std::vector<MidiIn> ev, TransportIn tr = {}, int block = 256, double sr = 48000) {
    Run r; size_t n = (size_t)(secs * sr); r.L.assign(n, 0); r.R.assign(n, 0);
    for (size_t p = 0; p < n; p += block) {
        int b = (int)std::min<size_t>(block, n - p); std::vector<MidiIn> blk;
        for (auto& m : ev) if (m.offset >= (int)p && m.offset < (int)(p + b)) { MidiIn x = m; x.offset -= (int)p; blk.push_back(x); }
        e.process(&r.L[p], &r.R[p], b, blk.data(), (int)blk.size(), tr);
        if (tr.playing) tr.ppq += b * tr.bpm / 60.0 / sr;
    }
    for (size_t i = 0; i < n; i++) if (!std::isfinite(r.L[i]) || !std::isfinite(r.R[i])) { printf("NaN at %zu\n", i); exit(1); }
    return r;
}
static float rms(const Run& r, size_t a, size_t b){ double s=0; for(size_t i=a;i<b&&i<r.L.size();i++) s+=r.L[i]*r.L[i]; return (float)std::sqrt(s/std::max<size_t>(1,b-a)); }
static int onsetsIn(const Run& r, double sr){ int c=0; float prev=0; for(size_t i=0;i+256<r.L.size();i+=256){ float x=rms(r,i,i+256); if(x>0.02f && x>prev*3) c++; prev=x;} (void)sr; return c; }
int main() { setvbuf(stdout,nullptr,_IONBF,0);
    // --- a 100 BPM test loop on disk: 4 bars of kicks/snares + a sine pad
    { Sample d; makeDemo(d); writeWav("/tmp/cl_samples/Zz Demo copy 92.wav", d.L, d.R, 44100);
      const int sr = 44100; const double spb = 0.6; size_t n = (size_t)(sr * spb * 16); std::vector<float> L(n), R(n);
      for (int b = 0; b < 16; b++) { size_t t0 = (size_t)(b * spb * sr);
        for (size_t i = 0; i < (size_t)(0.3*sr) && t0+i<n; i++) { double t=i/(double)sr; float v = (float)((b%2? 0.5*((rand()/(double)RAND_MAX)*2-1)*exp(-t*20) : 0.8*sin(2*M_PI*(50+80*exp(-t*30))*t)*exp(-t*8))); L[t0+i]+=v; R[t0+i]+=v; } }
      for (size_t i=0;i<n;i++){ double t=i/(double)sr; float v=(float)(0.08*(sin(2*M_PI*261.6*t)+sin(2*M_PI*329.6*t)+sin(2*M_PI*392*t))); L[i]+=v; R[i]+=v; }
      writeWav("/tmp/cl_samples/Test Loop 100 C.wav", L, R, sr); }
    Engine e; e.setSampleFolders({"/tmp/cl_samples", "/nonexistent"}); e.start(); e.prepare(48000);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    printf("files=%d  demo: bpm=%.1f key=%d slices=%d name=%s\n", e.numFiles(), e.detectedBpm(), e.detectedKey(), e.numSlices(), e.loadedName().c_str());
    assert(std::fabs(e.detectedBpm() - 92) < 1.5f); assert(e.detectedKey() >= 0);
    // pads 36..51 each trigger a slice, one-shot
    std::vector<MidiIn> ev; for (int k = 0; k < 16; k++) ev.push_back({(int)(k * 0.25 * 48000), 0x90, (uint8_t)(36 + k), 110});
    Run r = render(e, 4.5, ev); printf("pads rms=%.3f onsets=%d\n", rms(r, 0, r.L.size()), onsetsIn(r, 48000)); assert(rms(r,0,r.L.size()) > 0.02f);
    writeWav("/tmp/cl_pads.wav", r.L, r.R, 48000);
    // chop modes
    const char* modes[7] = {"16","32","8","trans","1/4","1/8","bars"};
    for (int m = 0; m < 7; m++) { e.setParam(pChopMode, (float)m); std::this_thread::sleep_for(std::chrono::milliseconds(80)); printf("mode %s -> %d slices\n", modes[m], e.numSlices()); }
    e.setParam(pChopMode, 3); for (float s : {0.f, 50.f, 100.f}) { e.setParam(pSens, s); std::this_thread::sleep_for(std::chrono::milliseconds(80)); printf("  transient sens %.0f -> %d\n", s, e.numSlices()); }
    e.setParam(pChopMode, 0); std::this_thread::sleep_for(std::chrono::milliseconds(80));
    // flip, free-running, held for 2.6 s at 92 bpm
    e.setParam(pFlip, 3); Run f = render(e, 3.0, {{0, 0x90, 24, 100}, {(int)(2.6*48000), 0x80, 24, 0}});
    printf("flip free rms=%.3f onsets=%d tail=%.4f\n", rms(f,0,f.L.size()), onsetsIn(f,48000), rms(f,(size_t)(2.75*48000),f.L.size())); assert(onsetsIn(f,48000) >= 8);
    writeWav("/tmp/cl_flip_free.wav", f.L, f.R, 48000);
    // flip, host transport at 120 bpm
    for (int fm = 1; fm <= 7; fm++) { e.setParam(pFlip, (float)fm); TransportIn tr; tr.playing = tr.ppqValid = tr.tempoValid = true; tr.bpm = 120; tr.ppq = 0.3;
        Run h = render(e, 2.0, {{0, 0x90, 24, 100}}, tr); printf("flip mode %d host rms=%.3f onsets=%d\n", fm, rms(h,0,h.L.size()), onsetsIn(h,48000)); if (fm==1) writeWav("/tmp/cl_flip_host.wav", h.L, h.R, 48000);
        render(e, 0.3, {{0, 0x80, 24, 0}}, tr); }
    e.setParam(pFlip, 0);
    // load the file, check its analysis
    e.setParam(pSample, 1); std::this_thread::sleep_for(std::chrono::milliseconds(600));
    printf("file2: %s bpm=%.1f key=%d slices=%d\n", e.loadedName().c_str(), e.detectedBpm(), e.detectedKey(), e.numSlices()); assert(e.loadedName() == "Test Loop 100 C");
    assert(std::fabs(e.detectedBpm() - 100) < 1.5f);
    // FX + gate/loop/reverse/key lock
    e.setParam(pFiltType, 1); e.setParam(pCutoff, 800); e.setParam(pReso, 70); e.setParam(pDrive, 60); e.setParam(pCrush, 3); e.setParam(pLofi, 4);
    e.setParam(pPlayMode, 2); e.setParam(pReverse, 1); e.setParam(pKeyLock, 10); e.setParam(pAttack, 20); e.setParam(pRelease, 300);
    Run x = render(e, 2.0, {{0, 0x90, 36, 127}, {48000, 0x80, 36, 0}});
    printf("loop+fx: held rms=%.3f after release=%.4f\n", rms(x, 0, 48000), rms(x, (size_t)(1.6*48000), x.L.size())); assert(rms(x,0,48000) > 0.01f); assert(rms(x,(size_t)(1.6*48000),x.L.size()) < 0.002f);
    // state restore by name
    e.restoreSampleByName("Zz Demo copy 92"); std::this_thread::sleep_for(std::chrono::milliseconds(400));
    int pi = e.takeIndexToPublish(); printf("restore -> index %d loaded=%s\n", pi, e.loadedName().c_str()); assert(pi == 2);
    // stress: rapid param flips while rendering
    for (int k = 0; k < 40; k++) { e.setParam(pSample, (float)(k % 3)); e.setParam(pChopMode, (float)(k % 7)); render(e, 0.05, {{0,0x90,(uint8_t)(36+k%16),100}}); std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
    e.stop(); printf("ALL OK\n");
}
