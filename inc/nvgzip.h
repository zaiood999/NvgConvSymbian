/* nvgzip.h - tiny ZIP reader (stored + deflate) and embedded NVG/SVGB finder.
 * Same rules as nvgcore.h: no STL, no libc, no exceptions, no writable globals.
 * Builds on a PC too (g++ -std=gnu++98) for testing.
 */
#ifndef NVGZIP_H
#define NVGZIP_H

#include "nvgcore.h"

namespace nvg {

/* Where the ZIP bytes come from (a file on the phone, a buffer on a PC).
 * The whole archive is never loaded: only the central directory and one entry at a time. */
class ZipSource {
public:
    virtual bool read(nvg_size pos, unsigned char* buf, nvg_size n) = 0;   /* true if all n bytes were read */
    virtual nvg_size size() = 0;
};

/* Raw deflate (RFC 1951) decoder. Appends to out; fails if the output would exceed maxOut. */
bool InflateRaw(const unsigned char* in, nvg_size inLen, Str& out, nvg_size maxOut);

class ZipReader {
public:
    explicit ZipReader(ZipSource* src);
    ~ZipReader();

    bool open(Str& err);                               /* read the central directory */
    nvg_size count() const { return entries_.size(); }
    void name(nvg_size i, Str& out) const;             /* full stored path, '/' separated */
    bool isDir(nvg_size i) const;
    bool extract(nvg_size i, Str& out, Str& err);      /* stored or deflated entries only */

private:
    struct Ent {
        unsigned int nameOff, nameLen, flags, method, csize, usize, localOff;
    };
    ZipReader(const ZipReader&);
    ZipReader& operator=(const ZipReader&);

    ZipSource* src_;
    unsigned char* cd_;
    nvg_size cdLen_;
    Arr<Ent> entries_;
};

/* Finds NVG and SVGB icons embedded in a blob such as a MIF file.
 * offs receives the start offset of every candidate; the icon runs up to the next candidate
 * (or the end of the blob), and nvg::Decode ignores trailing bytes. */
void FindEmbedded(const unsigned char* d, nvg_size n, Arr<nvg_size>& offs);

}  /* namespace nvg */
#endif
