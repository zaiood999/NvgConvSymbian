#include "nvgzip.h"

namespace nvg {

/* ====================================================================== */
/* Inflate (after zlib's puff.c)                                          */
/* ====================================================================== */

struct InflateState {
    const u8* in;
    nvg_size inLen, inPos;
    u32 bitBuf;
    int bitCnt;
    Str* out;
    nvg_size maxOut;
    bool err;
};

struct Huff {
    short count[16];
    short symbol[288];
};

static const short kLBase[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
static const short kLExt[29]  = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const short kDBase[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
static const short kDExt[30]  = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
static const unsigned char kOrder[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};

static u32 getBits(InflateState& s, int need) {
    while (s.bitCnt < need) {
        if (s.inPos >= s.inLen) { s.err = true; return 0; }
        s.bitBuf |= (u32)s.in[s.inPos++] << s.bitCnt;
        s.bitCnt += 8;
    }
    u32 v = s.bitBuf & ((1u << need) - 1u);
    s.bitBuf >>= need;
    s.bitCnt -= need;
    return v;
}

static bool putByte(InflateState& s, char c) {
    nvg_size before = s.out->size();
    if (before >= s.maxOut) { s.err = true; return false; }
    s.out->appendc(c);
    if (s.out->size() != before + 1) { s.err = true; return false; }   /* out of memory */
    return true;
}

static int decodeSym(InflateState& s, const Huff& h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; len++) {
        code |= (int)getBits(s, 1);
        if (s.err) return -1;
        int count = h.count[len];
        if (code - count < first) return h.symbol[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

/* returns 0 for a complete code, >0 incomplete, <0 over-subscribed */
static int construct(Huff& h, const short* length, int n) {
    short offs[16];
    int len, sym, left;
    for (len = 0; len <= 15; len++) h.count[len] = 0;
    for (sym = 0; sym < n; sym++) h.count[length[sym]]++;
    if (h.count[0] == n) return 0;
    left = 1;
    for (len = 1; len <= 15; len++) {
        left <<= 1;
        left -= h.count[len];
        if (left < 0) return left;
    }
    offs[1] = 0;
    for (len = 1; len < 15; len++) offs[len + 1] = (short)(offs[len] + h.count[len]);
    for (sym = 0; sym < n; sym++) {
        if (length[sym] != 0) h.symbol[offs[length[sym]]++] = (short)sym;
    }
    return left;
}

static bool codes(InflateState& s, const Huff& lc, const Huff& dc) {
    for (;;) {
        int sym = decodeSym(s, lc);
        if (s.err || sym < 0) return false;
        if (sym < 256) {
            if (!putByte(s, (char)sym)) return false;
        } else if (sym == 256) {
            return true;
        } else {
            sym -= 257;
            if (sym >= 29) return false;
            int len = kLBase[sym] + (int)getBits(s, kLExt[sym]);
            int ds = decodeSym(s, dc);
            if (s.err || ds < 0 || ds >= 30) return false;
            nvg_size dist = (nvg_size)kDBase[ds] + getBits(s, kDExt[ds]);
            if (s.err) return false;
            if (dist > s.out->size()) return false;
            for (int i = 0; i < len; i++) {
                char c = s.out->c_str()[s.out->size() - dist];
                if (!putByte(s, c)) return false;
            }
        }
    }
}

static bool storedBlock(InflateState& s) {
    s.bitBuf = 0;
    s.bitCnt = 0;
    if (s.inLen - s.inPos < 4 || s.inPos > s.inLen) return false;
    u32 len = (u32)s.in[s.inPos] | (u32)s.in[s.inPos + 1] << 8;
    u32 nlen = (u32)s.in[s.inPos + 2] | (u32)s.in[s.inPos + 3] << 8;
    s.inPos += 4;
    if (len != (~nlen & 0xFFFFu)) return false;
    if (s.inLen - s.inPos < len) return false;
    if (s.out->size() + len > s.maxOut) return false;
    nvg_size before = s.out->size();
    s.out->append((const char*)s.in + s.inPos, len);
    if (s.out->size() != before + len) return false;
    s.inPos += len;
    return true;
}

static bool fixedBlock(InflateState& s) {
    Huff lc, dc;
    short lengths[288];
    int sym;
    for (sym = 0; sym < 144; sym++) lengths[sym] = 8;
    for (; sym < 256; sym++) lengths[sym] = 9;
    for (; sym < 280; sym++) lengths[sym] = 7;
    for (; sym < 288; sym++) lengths[sym] = 8;
    construct(lc, lengths, 288);
    for (sym = 0; sym < 30; sym++) lengths[sym] = 5;
    construct(dc, lengths, 30);
    return codes(s, lc, dc);
}

static bool dynamicBlock(InflateState& s) {
    Huff lc, dc;
    short lengths[320];
    int nlen = (int)getBits(s, 5) + 257;
    int ndist = (int)getBits(s, 5) + 1;
    int ncode = (int)getBits(s, 4) + 4;
    if (s.err || nlen > 286 || ndist > 30) return false;
    int index;
    for (index = 0; index < ncode; index++) lengths[kOrder[index]] = (short)getBits(s, 3);
    for (; index < 19; index++) lengths[kOrder[index]] = 0;
    if (s.err) return false;
    if (construct(lc, lengths, 19) != 0) return false;
    index = 0;
    while (index < nlen + ndist) {
        int sym = decodeSym(s, lc);
        if (s.err || sym < 0) return false;
        if (sym < 16) {
            lengths[index++] = (short)sym;
        } else {
            short prev = 0;
            int rep;
            if (sym == 16) {
                if (index == 0) return false;
                prev = lengths[index - 1];
                rep = 3 + (int)getBits(s, 2);
            } else if (sym == 17) {
                rep = 3 + (int)getBits(s, 3);
            } else {
                rep = 11 + (int)getBits(s, 7);
            }
            if (s.err || index + rep > nlen + ndist) return false;
            while (rep--) lengths[index++] = prev;
        }
    }
    if (lengths[256] == 0) return false;
    int e = construct(lc, lengths, nlen);
    if (e < 0 || (e > 0 && nlen - lc.count[0] != 1)) return false;
    e = construct(dc, lengths + nlen, ndist);
    if (e < 0 || (e > 0 && ndist - dc.count[0] != 1)) return false;
    return codes(s, lc, dc);
}

bool InflateRaw(const unsigned char* in, nvg_size inLen, Str& out, nvg_size maxOut) {
    InflateState s;
    s.in = in; s.inLen = inLen; s.inPos = 0;
    s.bitBuf = 0; s.bitCnt = 0;
    s.out = &out; s.maxOut = maxOut; s.err = false;
    u32 last;
    do {
        last = getBits(s, 1);
        u32 type = getBits(s, 2);
        if (s.err) return false;
        bool ok;
        if (type == 0) ok = storedBlock(s);
        else if (type == 1) ok = fixedBlock(s);
        else if (type == 2) ok = dynamicBlock(s);
        else ok = false;
        if (!ok) return false;
    } while (!last);
    return true;
}

/* ====================================================================== */
/* ZIP                                                                    */
/* ====================================================================== */

static u32 le16(const unsigned char* p) { return (u32)p[0] | (u32)p[1] << 8; }
static u32 le32(const unsigned char* p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }

static const nvg_size kMaxEntry = 8u * 1024u * 1024u;   /* largest packed or unpacked entry we handle */
static const nvg_size kMaxDir = 4u * 1024u * 1024u;     /* largest central directory */

ZipReader::ZipReader(ZipSource* src) : src_(src), cd_(0), cdLen_(0) {}

ZipReader::~ZipReader() { if (cd_) nvgFree(cd_); }

bool ZipReader::open(Str& err) {
    nvg_size sz = src_->size();
    if (sz < 22) { err = Str("not a ZIP file (too short)"); return false; }
    nvg_size tail = sz < 65557u ? sz : 65557u;
    unsigned char* buf = (unsigned char*)nvgAlloc(tail);
    if (!buf) { err = Str("out of memory"); return false; }
    if (!src_->read(sz - tail, buf, tail)) {
        nvgFree(buf);
        err = Str("cannot read the file");
        return false;
    }
    nvg_size i = tail - 22;
    bool found = false;
    for (;;) {
        if (buf[i] == 0x50 && buf[i + 1] == 0x4b && buf[i + 2] == 5 && buf[i + 3] == 6) { found = true; break; }
        if (i == 0) break;
        i--;
    }
    if (!found) {
        nvgFree(buf);
        err = Str("not a ZIP file (no end-of-directory record)");
        return false;
    }
    u32 total = le16(buf + i + 10);
    u32 cdSize = le32(buf + i + 12);
    u32 cdOff = le32(buf + i + 16);
    nvgFree(buf);
    if (total == 0xFFFFu || cdSize == 0xFFFFFFFFu || cdOff == 0xFFFFFFFFu) {
        err = Str("ZIP64 archives are not supported");
        return false;
    }
    if (cdOff > sz || cdSize > sz - cdOff || cdSize > kMaxDir) {
        err = Str("corrupt ZIP directory");
        return false;
    }
    cd_ = (unsigned char*)nvgAlloc(cdSize ? cdSize : 1);
    if (!cd_) { err = Str("out of memory"); return false; }
    cdLen_ = cdSize;
    if (cdSize && !src_->read(cdOff, cd_, cdSize)) {
        err = Str("cannot read the ZIP directory");
        return false;
    }
    nvg_size pos = 0;
    for (u32 k = 0; k < total; k++) {
        if (cdLen_ - pos < 46 || pos > cdLen_) break;
        const unsigned char* p = cd_ + pos;
        if (le32(p) != 0x02014b50u) break;
        Ent e;
        e.flags = le16(p + 8);
        e.method = le16(p + 10);
        e.csize = le32(p + 20);
        e.usize = le32(p + 24);
        e.nameLen = le16(p + 28);
        u32 extraLen = le16(p + 30);
        u32 commentLen = le16(p + 32);
        e.localOff = le32(p + 42);
        e.nameOff = (unsigned int)(pos + 46);
        nvg_size recLen = 46 + (nvg_size)e.nameLen + extraLen + commentLen;
        if (recLen > cdLen_ - pos) break;
        if (!entries_.push(e)) { err = Str("out of memory"); return false; }
        pos += recLen;
    }
    return true;
}

void ZipReader::name(nvg_size i, Str& out) const {
    out.clear();
    if (i >= entries_.size()) return;
    const Ent& e = entries_[i];
    out.append((const char*)cd_ + e.nameOff, e.nameLen);
}

bool ZipReader::isDir(nvg_size i) const {
    if (i >= entries_.size()) return false;
    const Ent& e = entries_[i];
    return e.nameLen > 0 && cd_[e.nameOff + e.nameLen - 1] == '/';
}

bool ZipReader::extract(nvg_size i, Str& out, Str& err) {
    out.clear();
    if (i >= entries_.size()) { err = Str("bad entry"); return false; }
    Ent e = entries_[i];
    if (e.flags & 1u) { err = Str("entry is encrypted"); return false; }
    if (e.method != 0 && e.method != 8) {
        Str m("unsupported ZIP compression method ");
        m.appendUInt(e.method);
        err = m;
        return false;
    }
    if (e.csize > kMaxEntry || e.usize > kMaxEntry) { err = Str("entry too large"); return false; }
    unsigned char lh[30];
    if (!src_->read(e.localOff, lh, 30) || le32(lh) != 0x04034b50u) {
        err = Str("corrupt ZIP entry header");
        return false;
    }
    nvg_size dataOff = (nvg_size)e.localOff + 30 + le16(lh + 26) + le16(lh + 28);
    nvg_size sz = src_->size();
    if (dataOff > sz || e.csize > sz - dataOff) { err = Str("ZIP entry runs past the end of the file"); return false; }
    if (e.csize == 0) return true;
    unsigned char* buf = (unsigned char*)nvgAlloc(e.csize);
    if (!buf) { err = Str("out of memory"); return false; }
    if (!src_->read(dataOff, buf, e.csize)) {
        nvgFree(buf);
        err = Str("cannot read ZIP entry data");
        return false;
    }
    bool ok;
    if (e.method == 0) {
        out.append((const char*)buf, e.csize);
        ok = out.size() == e.csize;
    } else {
        ok = InflateRaw(buf, e.csize, out, kMaxEntry);
    }
    nvgFree(buf);
    if (!ok) { err = Str("corrupt compressed data"); return false; }
    if (out.size() != e.usize) { err = Str("unpacked size mismatch"); return false; }
    return true;
}

/* ====================================================================== */
/* Embedded icons                                                         */
/* ====================================================================== */

void FindEmbedded(const unsigned char* d, nvg_size n, Arr<nvg_size>& offs) {
    for (nvg_size i = 0; i + 4 <= n; i++) {
        if (d[i] == 0x6e && d[i + 1] == 0x76 && d[i + 2] == 0x67) {            /* "nvg" */
            if (n - i < 0x34) continue;
            u32 version = d[i + 3];
            u32 headerSize = le16(d + i + 4);
            u32 datatype = le16(d + i + 0x1A);
            if (version >= 1 && version <= 4 && headerSize >= 0x34 && headerSize <= 0x200 &&
                datatype >= 1 && datatype <= 4) {
                offs.push(i);
            }
        } else if (d[i + 1] == 0x56 && d[i + 2] == 0xfa && d[i + 3] == 0x03 &&
                   d[i] >= 0xcc && d[i] <= 0xcf) {                              /* SVGB magic 0x03fa56cc..cf */
            offs.push(i);
        }
    }
}

}  /* namespace nvg */
