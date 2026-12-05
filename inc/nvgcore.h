/* nvgcore.h - portable NVG/SVGB -> SVG decoder core (C++ port of nvg2svg.js)
 *
 * Written for old Symbian toolchains (S60 3rd Edition GCCE/RVCT):
 *   - no STL, no exceptions, no RTTI, no libm, no printf
 *   - only const static data, no writable globals
 *   - allocation goes through NVG_ALLOC / NVG_REALLOC / NVG_FREE
 * It also builds on a PC (g++ -std=gnu++98) so it can be tested against
 * test/expected/ of the original project.
 *
 * Usage:
 *     nvg::Result res;
 *     bool ok = nvg::Decode(bytes, length, "icon.svgb", res);
 *     if (ok) use res.svg.c_str(), res.svg.size()   (UTF-8)
 *     else    res.ctx.error.c_str()
 *     res.ctx.warnings[i]->c_str() for i < res.ctx.warnings.size()
 */
#ifndef NVGCORE_H
#define NVGCORE_H

#ifdef __SYMBIAN32__
#include <e32std.h>
#include <e32base.h>
typedef unsigned int nvg_size;
inline void* nvgAlloc(nvg_size n) { return User::Alloc((TInt)n); }
inline void* nvgRealloc(void* p, nvg_size n) { return p ? User::ReAlloc(p, (TInt)n) : User::Alloc((TInt)n); }
inline void nvgFree(void* p) { User::Free(p); }
inline void nvgCopy(void* d, const void* s, nvg_size n) { Mem::Copy(d, s, (TInt)n); }
#else
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
typedef size_t nvg_size;
inline void* nvgAlloc(nvg_size n) { return malloc(n); }
inline void* nvgRealloc(void* p, nvg_size n) { return realloc(p, n); }
inline void nvgFree(void* p) { free(p); }
inline void nvgCopy(void* d, const void* s, nvg_size n) { memcpy(d, s, n); }
#endif

/* Object allocation without the global operator new/delete (not guaranteed on
 * every Symbian toolchain): placement new on memory from nvgAlloc. */
struct nvgTag {};
inline void* operator new(nvg_size, void* p, nvgTag) { return p; }
inline void operator delete(void*, void*, nvgTag) {}
template <class T> T* nvgNew() {
    void* p = nvgAlloc(sizeof(T));
    return p ? new (p, nvgTag()) T : 0;
}
template <class T> void nvgDel(T* x) {
    if (x) { x->~T(); nvgFree(x); }
}

namespace nvg {

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;
typedef unsigned long long u64;

/* Growable byte string (UTF-8 for text). */
class Str {
public:
    Str() : p_(0), n_(0), cap_(0) {}
    Str(const char* s) : p_(0), n_(0), cap_(0) { append(s); }
    Str(const Str& o) : p_(0), n_(0), cap_(0) { append(o.p_, o.n_); }
    ~Str() { if (p_) nvgFree(p_); }
    Str& operator=(const Str& o) {
        if (this != &o) { clear(); append(o.p_, o.n_); }
        return *this;
    }
    void clear() { n_ = 0; if (p_) p_[0] = 0; }
    nvg_size size() const { return n_; }
    bool empty() const { return n_ == 0; }
    const char* c_str() const { return p_ ? p_ : ""; }
    char at(nvg_size i) const { return i < n_ ? p_[i] : 0; }
    void append(const char* s, nvg_size n);
    void append(const char* s);
    void append(const Str& s) { append(s.p_, s.n_); }
    void appendc(char c) { append(&c, 1); }
    void appendUInt(u64 v);
    void appendInt(long long v);
    void appendHex(u64 v);          /* lowercase, no padding */
    bool eq(const char* s) const;
    bool startsWith(const char* s) const;
private:
    bool reserve(nvg_size need);
    char* p_;
    nvg_size n_, cap_;
};

/* Growable array of plain old data. */
template <class T> class Arr {
public:
    Arr() : p_(0), n_(0), cap_(0) {}
    ~Arr() { if (p_) nvgFree(p_); }
    nvg_size size() const { return n_; }
    T& operator[](nvg_size i) { return p_[i]; }
    const T& operator[](nvg_size i) const { return p_[i]; }
    void clear() { n_ = 0; }
    void pop() { if (n_) --n_; }
    bool push(const T& v) {
        if (n_ == cap_) {
            nvg_size nc = cap_ ? cap_ * 2 : 8;
            T* np = (T*)nvgRealloc(p_, nc * sizeof(T));
            if (!np) return false;
            p_ = np; cap_ = nc;
        }
        p_[n_++] = v;
        return true;
    }
private:
    Arr(const Arr&);
    Arr& operator=(const Arr&);
    T* p_;
    nvg_size n_, cap_;
};

/* Error and warning sink shared by the parsers. Only the first error is kept. */
struct Ctx {
    bool failed;
    Str error;
    Arr<Str*> warnings;
    Ctx() : failed(false) {}
    ~Ctx() { for (nvg_size i = 0; i < warnings.size(); i++) nvgDel(warnings[i]); }
    void fail(const Str& m) { if (!failed) { failed = true; error = m; } }
    void warn(const Str& m) {
        Str* s = nvgNew<Str>();
        if (s) { *s = m; if (!warnings.push(s)) nvgDel(s); }
    }
};

struct Result {
    Str svg;
    Ctx ctx;
};

/* Decode NVG or SVGB bytes. sourceName (may be NULL) goes into the
 * "Decoded from" comment. Returns false if the file was rejected. */
bool Decode(const unsigned char* data, nvg_size len, const char* sourceName, Result& out);

/* JS-compatible number formatting ("%.4f", ties to even, trailing zeros cut). */
void AppendNum(Str& out, double v);

}  /* namespace nvg */
#endif
