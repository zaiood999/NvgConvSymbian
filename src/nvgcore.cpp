/* nvgcore.cpp - C++ port of web/nvg2svg.js. See that file for the format spec. */
#include "nvgcore.h"

namespace nvg {

static const char* const kVersion = "1.0";

/* ====================================================================== */
/* Str                                                                    */
/* ====================================================================== */

bool Str::reserve(nvg_size need) {
    if (need + 1 <= cap_) return true;
    nvg_size nc = cap_ ? cap_ : 32;
    while (nc < need + 1) nc *= 2;
    char* np = (char*)nvgRealloc(p_, nc);
    if (!np) return false;
    p_ = np; cap_ = nc;
    return true;
}

void Str::append(const char* s, nvg_size n) {
    if (!n) return;
    if (!reserve(n_ + n)) return;
    nvgCopy(p_ + n_, s, n);
    n_ += n;
    p_[n_] = 0;
}

void Str::append(const char* s) {
    nvg_size n = 0;
    while (s[n]) n++;
    append(s, n);
}

void Str::appendUInt(u64 v) {
    char buf[24];
    int i = 24;
    if (v == 0) buf[--i] = '0';
    while (v) { buf[--i] = (char)('0' + (int)(v % 10)); v /= 10; }
    append(buf + i, (nvg_size)(24 - i));
}

void Str::appendInt(long long v) {
    if (v < 0) { appendc('-'); appendUInt((u64)(-(v + 1)) + 1); }
    else appendUInt((u64)v);
}

void Str::appendHex(u64 v) {
    char buf[20];
    int i = 20;
    if (v == 0) buf[--i] = '0';
    while (v) { buf[--i] = "0123456789abcdef"[v & 15]; v >>= 4; }
    append(buf + i, (nvg_size)(20 - i));
}

bool Str::eq(const char* s) const {
    nvg_size i = 0;
    for (; s[i]; i++) if (i >= n_ || p_[i] != s[i]) return false;
    return i == n_;
}

bool Str::startsWith(const char* s) const {
    for (nvg_size i = 0; s[i]; i++) if (i >= n_ || p_[i] != s[i]) return false;
    return true;
}

/* ====================================================================== */
/* Number formatting                                                      */
/* ====================================================================== */

static bool isFinite(double v) { return v == v && (v - v) == 0; }

/* Exact decimal digits of an integer-valued double >= 2^53. */
static void bigInteger(Str& out, double a) {
    int e = 0;
    while (a >= 9007199254740992.0) { a /= 2; e++; }
    u32 limb[64];
    int n = 0;
    u64 m = (u64)a;
    while (m) { limb[n++] = (u32)(m % 1000000000u); m /= 1000000000u; }
    if (!n) limb[n++] = 0;
    while (e-- > 0) {
        u32 carry = 0;
        for (int i = 0; i < n; i++) {
            u64 t = (u64)limb[i] * 2 + carry;
            limb[i] = (u32)(t % 1000000000u);
            carry = (u32)(t / 1000000000u);
        }
        if (carry && n < 64) limb[n++] = carry;
    }
    out.appendUInt(limb[n - 1]);
    for (int i = n - 2; i >= 0; i--) {
        char b[9];
        u32 v = limb[i];
        for (int k = 8; k >= 0; k--) { b[k] = (char)('0' + v % 10); v /= 10; }
        out.append(b, 9);
    }
}

/* JS fmt(): "%.4f" with exact ties rounded half to even, trailing zeros and
 * the dot removed, "-0" and non-finite numbers written as "0". */
void AppendNum(Str& out, double v) {
    if (!isFinite(v)) { out.appendc('0'); return; }
    bool neg = v < 0;
    double a = neg ? -v : v;
    u64 ip;
    u64 q = 0;
    if (a >= 9007199254740992.0) {
        if (neg) out.appendc('-');
        bigInteger(out, a);
        return;
    }
    ip = (u64)a;
    double frac = a - (double)ip;
    if (frac > 0) {
        double m = frac;
        int k = 0;
        while (m != (double)(u64)m && k < 1100) { m *= 2; k++; }
        u64 mant = (u64)m;
        if (mant < ((u64)1 << 49)) {
            /* exact: frac = mant / 2^k, find round-half-even(frac * 10000) */
            u64 num = mant * 10000;
            if (k >= 64 || k < 1) {
                q = 0;
            } else {
                u64 q0 = num >> k;
                u64 rem = num & (((u64)1 << k) - 1);
                u64 half = (u64)1 << (k - 1);
                if (rem > half || (rem == half && (q0 & 1))) q0++;
                q = q0;
            }
        } else {
            q = (u64)(frac * 10000.0 + 0.5);   /* never an exact tie for such values */
        }
    }
    if (q >= 10000) { ip++; q -= 10000; }
    if (ip == 0 && q == 0) { out.appendc('0'); return; }
    if (neg) out.appendc('-');
    out.appendUInt(ip);
    if (q) {
        char d[4];
        d[0] = (char)('0' + (q / 1000) % 10);
        d[1] = (char)('0' + (q / 100) % 10);
        d[2] = (char)('0' + (q / 10) % 10);
        d[3] = (char)('0' + q % 10);
        int len = 4;
        while (len > 0 && d[len - 1] == '0') len--;
        out.appendc('.');
        out.append(d, (nvg_size)len);
    }
}

static Str numStr(double v) { Str s; AppendNum(s, v); return s; }

static void appendNums(Str& out, const double* v, int n, char sep) {
    for (int i = 0; i < n; i++) {
        if (i) out.appendc(sep);
        AppendNum(out, v[i]);
    }
}

static void appendColorHex(Str& out, int r, int g, int b) {
    static const char* const H = "0123456789abcdef";
    char c[7];
    c[0] = '#';
    c[1] = H[(r >> 4) & 15]; c[2] = H[r & 15];
    c[3] = H[(g >> 4) & 15]; c[4] = H[g & 15];
    c[5] = H[(b >> 4) & 15]; c[6] = H[b & 15];
    out.append(c, 7);
}

static int unitToByte(double v) {
    if (!(v > 0)) return 0;
    if (v >= 1) return 255;
    double x = v * 255;
    double fl = (double)(u64)x;
    double fr = x - fl;
    double r = fr >= 0.5 ? fl + 1 : fl;
    if (fr == 0.5 && ((u64)r & 1)) r -= 1;
    return (int)r;
}

/* Append a UTF-16 code point (or Latin-1 byte) as UTF-8, replacing what XML
 * 1.0 does not allow with U+FFFD. */
static void appendCodePoint(Str& s, u32 cp) {
    if ((cp <= 0x08) || cp == 0x0b || cp == 0x0c || (cp >= 0x0e && cp <= 0x1f) ||
        cp == 0xfffe || cp == 0xffff || (cp >= 0xd800 && cp <= 0xdfff)) cp = 0xfffd;
    char b[4];
    if (cp < 0x80) { b[0] = (char)cp; s.append(b, 1); }
    else if (cp < 0x800) { b[0] = (char)(0xc0 | (cp >> 6)); b[1] = (char)(0x80 | (cp & 0x3f)); s.append(b, 2); }
    else if (cp < 0x10000) {
        b[0] = (char)(0xe0 | (cp >> 12)); b[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
        b[2] = (char)(0x80 | (cp & 0x3f)); s.append(b, 3);
    } else {
        b[0] = (char)(0xf0 | (cp >> 18)); b[1] = (char)(0x80 | ((cp >> 12) & 0x3f));
        b[2] = (char)(0x80 | ((cp >> 6) & 0x3f)); b[3] = (char)(0x80 | (cp & 0x3f)); s.append(b, 4);
    }
}

static void appendEscaped(Str& out, const Str& s, bool attr) {
    const char* p = s.c_str();
    for (nvg_size i = 0; i < s.size(); i++) {
        char c = p[i];
        if (c == '&') out.append("&amp;");
        else if (c == '<') out.append("&lt;");
        else if (c == '>') out.append("&gt;");
        else if (c == '"' && attr) out.append("&quot;");
        else out.appendc(c);
    }
}

static void prologue(Str& out, const char* sourceName) {
    out.append("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
    if (sourceName && sourceName[0]) {
        Str name(sourceName);
        for (;;) {                       /* "--" is not allowed inside a comment */
            Str t;
            bool found = false;
            const char* p = name.c_str();
            nvg_size n = name.size(), i = 0;
            while (i < n) {
                if (!found && p[i] == '-' && i + 1 < n && p[i + 1] == '-') {
                    t.append("- -");
                    i += 2;
                    found = true;
                } else if (found && p[i] == '-' && i + 1 < n && p[i + 1] == '-') {
                    t.append("- -");
                    i += 2;
                } else {
                    t.appendc(p[i]);
                    i++;
                }
            }
            if (!found) break;
            name = t;
        }
        out.append("<!-- Decoded from ");
        out.append(name);
        out.append(" by nvg2svg ");
        out.append(kVersion);
        out.append(" -->\n");
    }
}

/* ====================================================================== */
/* Reader                                                                 */
/* ====================================================================== */

class Reader {
public:
    Reader(const u8* d, nvg_size n, Ctx* c) : d_(d), len_(n), ctx_(c) {}
    nvg_size length() const { return len_; }
    const u8* data() const { return d_; }

    bool check(nvg_size pos, nvg_size size) {
        if (pos > len_ || size > len_ - pos) {
            Str m("unexpected end of file at offset 0x");
            m.appendHex(pos);
            ctx_->fail(m);
            return false;
        }
        return true;
    }
    u32 rd8(nvg_size pos) { return check(pos, 1) ? d_[pos] : 0; }
    u32 rd16(nvg_size pos) { return check(pos, 2) ? (u32)(d_[pos] | d_[pos + 1] << 8) : 0; }
    u32 rd32(nvg_size pos) {
        if (!check(pos, 4)) return 0;
        return (u32)d_[pos] | (u32)d_[pos + 1] << 8 | (u32)d_[pos + 2] << 16 | (u32)d_[pos + 3] << 24;
    }
    int rds16(nvg_size pos) { u32 v = rd16(pos); return (int)(v >= 0x8000 ? (int)v - 0x10000 : (int)v); }
    int rds32(nvg_size pos) { return (int)rd32(pos); }
    double rdf32(nvg_size pos) {
        u32 bits = rd32(pos);
        float f;
        nvgCopy(&f, &bits, 4);
        return (double)f;
    }
private:
    const u8* d_;
    nvg_size len_;
    Ctx* ctx_;
};

static const char* const kJoins[] = {0, "bevel", "miter", "round"};
static const char* const kCaps[] = {0, "butt", "square", "round"};

/* ====================================================================== */
/* NVG                                                                    */
/* ====================================================================== */

struct DataType { int size; int align; double scale; bool is16; };
/* align: 0 none, 1 two, 2 four, 3 words (the encoder's quirks) */
static const DataType kDataTypes[5] = {
    {0, 0, 1.0, false},
    {4, 0, 1.3, false},
    {2, 1, 16.0, true},
    {4, 2, 65536.0, false},
    {4, 3, 1.0, false}
};

struct SegInfo { char letter; int ncoord; };
static const SegInfo kSegments[13] = {
    {'Z', 0}, {'M', 2}, {'L', 2}, {'H', 1}, {'V', 1}, {'Q', 4}, {'C', 6},
    {'T', 2}, {'S', 4}, {'A', 5}, {'A', 5}, {'A', 5}, {'A', 5}
};
static const int kArcFlags[13][2] = {
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0},
    {0, 1}, {0, 0}, {1, 1}, {1, 0}
};

enum { PAINT_COLOR = 1, PAINT_LINEAR = 2, PAINT_RADIAL = 3, PAINT_RAMP = 4 };

struct Cmd {
    u32 word;
    int op;
    int opacity;
    u32 index;
    int mode;
    int flags;
    int join, cap;
    double value;
    bool hasMatrix;
    double m[6];
};

struct Paint {
    int type;
    u32 index;
    int rgb[3];
    int alpha;
    double coords[5];
    bool hasMatrix;
    double matrix[6];
    Arr<double> stops;     /* 5 values per stop */
    Paint() : type(0), index(0), alpha(0), hasMatrix(false) {
        rgb[0] = rgb[1] = rgb[2] = 0;
        for (int i = 0; i < 5; i++) coords[i] = 0;
        for (int j = 0; j < 6; j++) matrix[j] = 0;
    }
};

class NvgFile {
public:
    NvgFile(const u8* d, nvg_size n, Ctx* c) : r(d, n, c), ctx(c), version(0), headerSize(0), datatype(0), cmdPos(0) {
        for (int i = 0; i < 4; i++) viewbox[i] = 0;
        parseHeader();
        if (ctx->failed) return;
        parseOffsets();
        if (ctx->failed) return;
        parseCommands();
    }

    Reader r;
    Ctx* ctx;
    u32 version, headerSize, datatype;
    double viewbox[4];
    Arr<u32> offsets;
    nvg_size cmdPos;
    Arr<Cmd> commands;

    void warn(const Str& m) { ctx->warn(m); }
    bool readPath(u32 index, Str& out);
    bool readPaint(u32 index, Paint& p);

private:
    void parseHeader();
    void parseOffsets();
    void parseCommands();
    nvg_size readTransform(int flags, nvg_size pos, Cmd& cmd);
    bool blockOffset(u32 index, nvg_size& off);
    nvg_size blockEnd(nvg_size off);
};

void NvgFile::parseHeader() {
    nvg_size len = r.length();
    const u8* d = r.data();
    if (len < 3 || d[0] != 0x6e || d[1] != 0x76 || d[2] != 0x67) {
        ctx->fail(Str("not an NVG file (missing 'nvg' signature; the encoder falls back to SVGB for unsupported content)"));
        return;
    }
    if (len < 0x34) { ctx->fail(Str("file too short for an NVG header")); return; }
    version = r.rd8(3);
    headerSize = r.rd16(4);
    if (headerSize < 0x34) {
        Str m("invalid header size ");
        m.appendUInt(headerSize);
        ctx->fail(m);
        return;
    }
    if (version != 2) {
        Str m("NVG version ");
        m.appendUInt(version);
        m.append(" is untested (expected 2)");
        warn(m);
    }
    datatype = r.rd16(0x1A);
    for (int i = 0; i < 4; i++) viewbox[i] = r.rdf32(0x24 + 4 * (nvg_size)i);
    if (datatype < 1 || datatype > 4) {
        Str m("unsupported path datatype ");
        m.appendUInt(datatype);
        ctx->fail(m);
    }
}

void NvgFile::parseOffsets() {
    nvg_size pos = headerSize;
    u32 n = r.rd16(pos);
    if (ctx->failed) return;
    if (n && r.check(pos + 2, 2 * (nvg_size)n)) {
        for (u32 i = 0; i < n; i++) offsets.push(r.rd16(pos + 2 + 2 * (nvg_size)i));
    }
    if (ctx->failed) return;
    pos += 2 + 2 * (nvg_size)n;
    if (pos % 4) pos += 4 - pos % 4;
    cmdPos = pos;
}

nvg_size NvgFile::readTransform(int flags, nvg_size pos, Cmd& cmd) {
    double sx = 1, sy = 1, shx = 0, shy = 0, tx = 0, ty = 0;
    cmd.hasMatrix = false;
    if (flags == 1) return pos;
    if (flags == 0) {
        if (!r.check(pos, 24)) return pos;
        sx = r.rdf32(pos); sy = r.rdf32(pos + 4); shx = r.rdf32(pos + 8);
        shy = r.rdf32(pos + 12); tx = r.rdf32(pos + 16); ty = r.rdf32(pos + 20);
        pos += 24;
    } else {
        if (flags & 0x08) {
            if (!r.check(pos, 16)) return pos;
            sx = r.rdf32(pos); sy = r.rdf32(pos + 4); shx = r.rdf32(pos + 8); shy = r.rdf32(pos + 12);
            pos += 16;
        } else {
            if (flags & 0x02) {
                if (!r.check(pos, 8)) return pos;
                sx = r.rdf32(pos); sy = r.rdf32(pos + 4);
                pos += 8;
            }
            if (flags & 0x04) {
                if (!r.check(pos, 8)) return pos;
                shx = r.rdf32(pos); shy = r.rdf32(pos + 4);
                pos += 8;
            }
        }
        if (flags & 0x10) {
            if (!r.check(pos, 8)) return pos;
            tx = r.rdf32(pos); ty = r.rdf32(pos + 4);
            pos += 8;
        }
    }
    cmd.hasMatrix = true;
    cmd.m[0] = sx; cmd.m[1] = shy; cmd.m[2] = shx; cmd.m[3] = sy; cmd.m[4] = tx; cmd.m[5] = ty;
    return pos;
}

void NvgFile::parseCommands() {
    nvg_size pos = cmdPos;
    u32 count = r.rd16(pos);
    if (ctx->failed) return;
    pos += 4;
    for (u32 i = 0; i < count; i++) {
        u32 word = r.rd32(pos);
        if (ctx->failed) return;
        pos += 4;
        Cmd cmd;
        cmd.word = word; cmd.op = (int)(word >> 24); cmd.opacity = 0; cmd.index = 0; cmd.mode = 0;
        cmd.flags = 0; cmd.join = 0; cmd.cap = 0; cmd.value = 0; cmd.hasMatrix = false;
        for (int k = 0; k < 6; k++) cmd.m[k] = 0;
        int op = cmd.op;
        if (op == 0x04 || op == 0x05) {
            cmd.opacity = (int)((word >> 16) & 0xFF);
            cmd.index = word & 0xFFFF;
        } else if (op == 0x06) {
            cmd.index = word & 0xFFFF;
        } else if (op == 0x07) {
            cmd.mode = (int)((word >> 16) & 0xFF);
            cmd.index = word & 0xFFFF;
        } else if (op == 0x08) {
            cmd.flags = (int)((word >> 16) & 0xFF);
            pos = readTransform(cmd.flags, pos, cmd);
            if (ctx->failed) return;
        } else if (op == 0x09 || op == 0x0B) {
            cmd.value = r.rdf32(pos);
            if (ctx->failed) return;
            pos += 4;
        } else if (op == 0x0A) {
            cmd.join = (int)((word >> 8) & 0xFF);
            cmd.cap = (int)(word & 0xFF);
        } else if (op != 0x00) {
            Str m("unknown command 0x");
            Str h;
            h.appendHex(word);
            for (nvg_size k = h.size(); k < 8; k++) m.appendc('0');
            m.append(h);
            m.append(" at 0x");
            m.appendHex(pos - 4);
            m.append(", ignored");
            warn(m);
        }
        commands.push(cmd);
    }
}

bool NvgFile::blockOffset(u32 index, nvg_size& off) {
    if (index >= offsets.size()) {
        Str m("data block index ");
        m.appendUInt(index);
        m.append(" out of range");
        ctx->fail(m);
        return false;
    }
    u32 o = offsets[index];
    if (o == 0 || o >= r.length()) {
        Str m("data block ");
        m.appendUInt(index);
        m.append(" has invalid offset 0x");
        m.appendHex(o);
        ctx->fail(m);
        return false;
    }
    off = o;
    return true;
}

nvg_size NvgFile::blockEnd(nvg_size off) {
    bool have = false;
    nvg_size end = 0;
    for (nvg_size i = 0; i < offsets.size(); i++) {
        nvg_size o = offsets[i];
        if (o > off && (!have || o < end)) { end = o; have = true; }
    }
    return have ? end : r.length();
}

bool NvgFile::readPath(u32 index, Str& out) {
    nvg_size off;
    if (!blockOffset(index, off)) return false;
    u32 nseg = r.rd16(off);
    if (ctx->failed) return false;
    if (nseg && !r.check(off + 2, nseg)) return false;
    nvg_size segPos = off + 2;
    nvg_size pos = off + 2 + nseg;
    const DataType& dt = kDataTypes[datatype];
    if (dt.align == 1) pos += pos % 2;
    else if (dt.align == 2) { if (pos % 4) pos += 4 - pos % 4; }
    else if (dt.align == 3) pos += 4 * (pos % 4);

    for (u32 i = 0; i < nseg; i++) {
        u32 seg = r.rd8(segPos + i);
        u32 kind = seg >> 1;
        bool rel = (seg & 1) != 0;
        if (kind > 12) {
            Str m("path ");
            m.appendUInt(index);
            m.append(": unknown segment type ");
            m.appendUInt(seg);
            ctx->fail(m);
            return false;
        }
        char letter = kSegments[kind].letter;
        int nc = kSegments[kind].ncoord;
        double vals[6];
        if (nc) {
            if (!r.check(pos, (nvg_size)dt.size * (nvg_size)nc)) return false;
            for (int k = 0; k < nc; k++) {
                int iv = dt.is16 ? r.rds16(pos + (nvg_size)dt.size * (nvg_size)k)
                                 : r.rds32(pos + (nvg_size)dt.size * (nvg_size)k);
                vals[k] = (double)iv / dt.scale;
            }
        }
        pos += (nvg_size)nc * (nvg_size)dt.size;
        if (i) out.appendc(' ');
        if (letter == 'Z') {
            out.appendc('Z');
        } else {
            out.appendc(rel ? (char)(letter + 32) : letter);
            if (letter == 'A') {
                AppendNum(out, vals[0] < 0 ? -vals[0] : vals[0]); out.appendc(' ');
                AppendNum(out, vals[1] < 0 ? -vals[1] : vals[1]); out.appendc(' ');
                AppendNum(out, vals[2]); out.appendc(' ');
                out.appendc((char)('0' + kArcFlags[kind][0])); out.appendc(' ');
                out.appendc((char)('0' + kArcFlags[kind][1])); out.appendc(' ');
                AppendNum(out, vals[3]); out.appendc(' ');
                AppendNum(out, vals[4]);
            } else {
                appendNums(out, vals, nc, ' ');
            }
        }
    }
    nvg_size end = blockEnd(off);
    if (pos > end) {
        Str m("path ");
        m.appendUInt(index);
        m.append(" overruns its block (0x");
        m.appendHex(pos);
        m.append(" > 0x");
        m.appendHex(end);
        m.append(")");
        warn(m);
    }
    return true;
}

bool NvgFile::readPaint(u32 index, Paint& p) {
    nvg_size off;
    if (!blockOffset(index, off)) return false;
    u32 head = r.rd32(off);
    if (ctx->failed) return false;
    u32 ptype = head & 0xFFFF;
    u32 flags = head >> 16;
    p.type = (int)ptype;
    p.index = index;
    p.hasMatrix = false;
    p.stops.clear();
    nvg_size pos = off + 4;
    if (ptype == PAINT_COLOR) {
        u32 rgba = r.rd32(pos);
        if (ctx->failed) return false;
        p.rgb[0] = (int)((rgba >> 24) & 0xFF);
        p.rgb[1] = (int)((rgba >> 16) & 0xFF);
        p.rgb[2] = (int)((rgba >> 8) & 0xFF);
        p.alpha = (int)(rgba & 0xFF);
    } else if (ptype == PAINT_LINEAR || ptype == PAINT_RADIAL) {
        int n = ptype == PAINT_LINEAR ? 4 : 5;
        if (!r.check(pos, 4 * (nvg_size)n)) return false;
        for (int i = 0; i < n; i++) p.coords[i] = r.rdf32(pos + 4 * (nvg_size)i);
        pos += 4 * (nvg_size)n;
        if (flags & 1) {
            if (!r.check(pos, 24)) return false;
            double m[6];
            for (int i = 0; i < 6; i++) m[i] = r.rdf32(pos + 4 * (nvg_size)i);
            p.hasMatrix = true;
            p.matrix[0] = m[0]; p.matrix[1] = m[3]; p.matrix[2] = m[1];
            p.matrix[3] = m[4]; p.matrix[4] = m[2]; p.matrix[5] = m[5];
        }
    } else if (ptype == PAINT_RAMP) {
        u32 nstops = flags & 0xFF;
        if (nstops && !r.check(pos, 20 * (nvg_size)nstops)) return false;
        for (u32 i = 0; i < nstops * 5; i++) p.stops.push(r.rdf32(pos + 4 * (nvg_size)i));
    } else {
        Str m("block ");
        m.appendUInt(index);
        m.append(": unknown paint type ");
        m.appendUInt(ptype);
        ctx->fail(m);
        return false;
    }
    return true;
}

/* ---- SvgBuilder ------------------------------------------------------ */

struct PaintState {
    bool set;
    Paint paint;
    int opacity;
    int ramp;      /* -1: none */
    PaintState() : set(false), opacity(0), ramp(-1) {}
};

class SvgBuilder {
public:
    SvgBuilder(NvgFile& n, const char* name) : nvg(n), sourceName(name), nGradients(0), lastPaint(0),
        hasTransform(false), strokeWidth(1.0), join(2), cap(1), miter(4.0) {
        for (int i = 0; i < 6; i++) transform[i] = 0;
    }
    void run(Str& out);
private:
    NvgFile& nvg;
    const char* sourceName;
    Str defs, body;
    Arr<u32> gradPaint;
    Arr<int> gradRamp;
    int nGradients;
    PaintState fill, stroke;
    int lastPaint;   /* 0 none, 1 fill, 2 stroke */
    bool hasTransform;
    double transform[6];
    double strokeWidth;
    int join, cap;
    double miter;

    bool gradientRef(const Paint& p, int ramp, Str& id);
    bool paintAttrs(const char* which, const PaintState& st, Str& out);
    bool draw(const Cmd& cmd);
};

bool SvgBuilder::gradientRef(const Paint& p, int ramp, Str& id) {
    for (nvg_size i = 0; i < gradPaint.size(); i++) {
        if (gradPaint[i] == p.index && gradRamp[i] == ramp) {
            id = "g";
            id.appendUInt(i + 1);
            return true;
        }
    }
    gradPaint.push(p.index);
    gradRamp.push(ramp);
    nGradients++;
    id = "g";
    id.appendUInt((u64)nGradients);
    const double* c = p.coords;
    Str attrs;
    const char* tag;
    if (p.type == PAINT_LINEAR) {
        attrs.append("x1=\""); AppendNum(attrs, c[0]);
        attrs.append("\" y1=\""); AppendNum(attrs, c[1]);
        attrs.append("\" x2=\""); AppendNum(attrs, c[2]);
        attrs.append("\" y2=\""); AppendNum(attrs, c[3]);
        attrs.append("\"");
        tag = "linearGradient";
    } else {
        attrs.append("cx=\""); AppendNum(attrs, c[0]);
        attrs.append("\" cy=\""); AppendNum(attrs, c[1]);
        attrs.append("\" r=\""); AppendNum(attrs, c[4]);
        attrs.append("\"");
        Str f2 = numStr(c[2]), c0 = numStr(c[0]), f3 = numStr(c[3]), c1 = numStr(c[1]);
        if (!(f2.size() == c0.size() && f2.startsWith(c0.c_str())) ||
            !(f3.size() == c1.size() && f3.startsWith(c1.c_str()))) {
            attrs.append(" fx=\""); attrs.append(f2);
            attrs.append("\" fy=\""); attrs.append(f3);
            attrs.append("\"");
        }
        tag = "radialGradient";
    }
    attrs.append(" gradientUnits=\"userSpaceOnUse\"");
    if (p.hasMatrix) {
        attrs.append(" gradientTransform=\"matrix(");
        appendNums(attrs, p.matrix, 6, ' ');
        attrs.append(")\"");
    }
    Str stops;
    if (ramp >= 0) {
        Paint rp;
        if (!nvg.readPaint((u32)ramp, rp)) return false;
        if (rp.type != PAINT_RAMP) {
            Str m("block ");
            m.appendUInt((u64)ramp);
            m.append(" is not a color ramp");
            nvg.warn(m);
        } else {
            for (nvg_size i = 0; i + 4 < rp.stops.size(); i += 5) {
                stops.append("      <stop offset=\"");
                AppendNum(stops, rp.stops[i]);
                stops.append("\" stop-color=\"");
                appendColorHex(stops, unitToByte(rp.stops[i + 1]), unitToByte(rp.stops[i + 2]),
                               unitToByte(rp.stops[i + 3]));
                stops.append("\"");
                if (rp.stops[i + 4] < 1.0) {
                    stops.append(" stop-opacity=\"");
                    AppendNum(stops, rp.stops[i + 4]);
                    stops.append("\"");
                }
                stops.append("/>\n");
            }
        }
    } else {
        Str m("gradient paint ");
        m.appendUInt(p.index);
        m.append(" has no color ramp");
        nvg.warn(m);
    }
    defs.append("    <"); defs.append(tag); defs.append(" id=\""); defs.append(id); defs.append("\" ");
    defs.append(attrs);
    if (!stops.empty()) {
        defs.append(">\n"); defs.append(stops);
        defs.append("    </"); defs.append(tag); defs.append(">\n");
    } else {
        defs.append("/>\n");
    }
    return true;
}

/* Appends " attr=..." pieces (each preceded by a space) for fill or stroke. */
bool SvgBuilder::paintAttrs(const char* which, const PaintState& st, Str& out) {
    if (!st.set) {
        out.append(" "); out.append(which); out.append("=\"#000000\"");
        return true;
    }
    double alpha;
    if (st.paint.type == PAINT_COLOR) {
        alpha = (double)st.paint.alpha / 255.0 * (double)st.opacity / 255.0;
        out.append(" "); out.append(which); out.append("=\"");
        appendColorHex(out, st.paint.rgb[0], st.paint.rgb[1], st.paint.rgb[2]);
        out.append("\"");
    } else if (st.paint.type == PAINT_LINEAR || st.paint.type == PAINT_RADIAL) {
        Str gid;
        if (!gradientRef(st.paint, st.ramp, gid)) return false;
        out.append(" "); out.append(which); out.append("=\"url(#"); out.append(gid); out.append(")\"");
        alpha = st.opacity == 1 ? 1.0 : (double)st.opacity / 255.0;
    } else {
        Str m("paint block ");
        m.appendUInt(st.paint.index);
        m.append(" is not a fill/stroke paint");
        nvg.warn(m);
        out.append(" "); out.append(which); out.append("=\"#000000\"");
        return true;
    }
    if (alpha < 1.0) {
        out.append(" "); out.append(which); out.append("-opacity=\"");
        AppendNum(out, alpha);
        out.append("\"");
    }
    return true;
}

bool SvgBuilder::draw(const Cmd& cmd) {
    Str d;
    if (!nvg.readPath(cmd.index, d)) return false;
    Str line("  <path d=\"");
    line.append(d);
    line.append("\"");
    if (cmd.mode & 2) { if (!paintAttrs("fill", fill, line)) return false; }
    else line.append(" fill=\"none\"");
    if (cmd.mode & 1) {
        if (!paintAttrs("stroke", stroke, line)) return false;
        if (strokeWidth != 1.0) { line.append(" stroke-width=\""); AppendNum(line, strokeWidth); line.append("\""); }
        if (join != 2) {
            line.append(" stroke-linejoin=\"");
            line.append(join >= 1 && join <= 3 ? kJoins[join] : "miter");
            line.append("\"");
        }
        if (cap != 1) {
            line.append(" stroke-linecap=\"");
            line.append(cap >= 1 && cap <= 3 ? kCaps[cap] : "butt");
            line.append("\"");
        }
        if (miter != 4.0) { line.append(" stroke-miterlimit=\""); AppendNum(line, miter); line.append("\""); }
    }
    if (hasTransform) {
        line.append(" transform=\"matrix(");
        appendNums(line, transform, 6, ' ');
        line.append(")\"");
    }
    line.append("/>\n");
    body.append(line);
    return true;
}

void SvgBuilder::run(Str& out) {
    Ctx* ctx = nvg.ctx;
    for (nvg_size i = 0; i < nvg.commands.size(); i++) {
        const Cmd& cmd = nvg.commands[i];
        int op = cmd.op;
        if (op == 0x04 || op == 0x05) {
            PaintState& st = (op == 0x04) ? fill : stroke;
            if (!nvg.readPaint(cmd.index, st.paint)) return;
            st.set = true;
            st.opacity = cmd.opacity;
            st.ramp = -1;
            lastPaint = (op == 0x04) ? 1 : 2;
        } else if (op == 0x06) {
            PaintState* st = lastPaint == 1 ? &fill : (lastPaint == 2 ? &stroke : 0);
            if (!st) nvg.warn(Str("color ramp without a preceding paint"));
            else st->ramp = (int)cmd.index;
        } else if (op == 0x07) {
            if (!draw(cmd)) return;
        } else if (op == 0x08) {
            hasTransform = cmd.hasMatrix;
            if (hasTransform) for (int k = 0; k < 6; k++) transform[k] = cmd.m[k];
        } else if (op == 0x09) {
            strokeWidth = cmd.value;
        } else if (op == 0x0A) {
            join = cmd.join;
            cap = cmd.cap;
        } else if (op == 0x0B) {
            miter = cmd.value;
        }
        if (ctx->failed) return;
    }
    prologue(out, sourceName);
    const double* vb = nvg.viewbox;
    out.append("<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.1\" width=\"");
    AppendNum(out, vb[2]);
    out.append("\" height=\""); AppendNum(out, vb[3]);
    out.append("\" viewBox=\""); AppendNum(out, vb[0]);
    out.append(" "); AppendNum(out, vb[1]);
    out.append(" "); AppendNum(out, vb[2]);
    out.append(" "); AppendNum(out, vb[3]);
    out.append("\">\n");
    if (!defs.empty()) {
        out.append("  <defs>\n");
        out.append(defs);
        out.append("  </defs>\n");
    }
    out.append(body);
    out.append("</svg>\n");
}

/* ====================================================================== */
/* SVGB                                                                   */
/* ====================================================================== */

static const char* const kElements[49] = {
    "svg", "altGlyph", "altGlyphDef", "defs", "desc", "foreignObject", "metadata", "title",
    "font-face-name", "font-face-src", "font-face-uri", "g", "glyphRef", "vkern", "script",
    "switch", "view", "hkern", "a", "font", "font-face", "glyph", "image", "missing-glyph",
    "style", "text", "use", "circle", "ellipse", "line", "path", "polygon", "polyline", "rect",
    "animate", "animateColor", "animateMotion", "animateTransform", "set", "mpath",
    "linearGradient", "radialGradient", "stop", "script", 0, "discard", "solidColor",
    "animation", "audio"
};

static const char* const kDisplay[] = {
    "inline", "block", "list-item", "run-in", "compact", "marker", "table", "inline-table",
    "table-row-group", "table-header-group", "table-footer-group", "table-row",
    "table-column-group", "table-column", "table-cell", "table-caption", "none"
};
static const char* const kFontWeights[] = {
    "normal", "bold", "bolder", "lighter", "100", "200", "300", "400", "500",
    "600", "700", "800", "900", "inherit"
};
static const char* const kVisibility[] = {"visible", "hidden"};
static const char* const kFontStyle[] = {"normal", "italic", "oblique", "inherit"};
static const char* const kTextAnchor[] = {"start", "middle", "end"};
static const char* const kTextDecoration[] = {"none", "underline", "overline", "line-through"};
static const char* const kSpread[] = {"pad", "reflect", "repeat"};
static const char* const kUnits[] = {"userSpaceOnUse", "objectBoundingBox"};
static const char* const kZoom[] = {"disable", "magnify"};
static const char* const kRestart[] = {"always", "whenNotActive", "never"};
static const char* const kCalcMode[] = {"discrete", "linear", "paced", "spline"};

static const char* const kEvents[26] = {
    "focusin", "focusout", "activate", "click", "mousedown", "mouseup", "mouseover",
    "mousemove", "mouseout", "DOMSubtreeModified", "DOMNodeInserted", "DOMNodeRemoved",
    "DOMNodeRemovedFromDocument", "DOMNodeInsertedIntoDocument", "DOMAttrModified",
    "DOMCharacterDataModified", "SVGLoad", "SVGUnload", "SVGAbort", "SVGError", "SVGResize",
    "SVGScroll", "SVGZoom", "begin", "end", "repeat"
};

enum VType {
    T_NONE = 0, T_NUM, T_NUMS, T_NUMS4, T_COORD, T_FLOATS, T_SIZE, T_STR, T_STRS, T_COLOR, T_PAINT,
    T_ENUM8, T_ENUM32, T_TRANSFORM, T_MATRIX, T_PATH, T_POINTS, T_HREF, T_FLAG, T_MS, T_DUR,
    T_REPEAT, T_INT, T_INTQ, T_BEGIN, T_END, T_KEYTIMES, T_TTYPE, T_MOTIONPATH, T_ATTRNAME,
    T_ANIMVALUE, T_VALUES, T_DATA
};

struct AttrDef {
    const char* name;
    int type;
    const char* const* enums;
    int nenums;
    const char* extra;
};

struct AttrRow { u32 id; AttrDef def; };

#define N(id, name, type) {id, {name, type, 0, 0, 0}}
#define E(id, name, type, arr) {id, {name, type, arr, (int)(sizeof(arr) / sizeof(arr[0])), 0}}
#define X(id, name, type, extra) {id, {name, type, 0, 0, extra}}

static const AttrRow kAttrs[] = {
    N(0, "fill", T_PAINT), N(1, "stroke", T_COLOR), N(2, "stroke-width", T_NUM),
    E(3, "visibility", T_ENUM32, kVisibility),
    N(4, "font-family", T_STR), N(5, "font-size", T_NUM),
    E(6, "font-style", T_ENUM32, kFontStyle), E(7, "font-weight", T_ENUM32, kFontWeights),
    N(8, "stroke-dasharray", T_NUMS), E(9, "display", T_ENUM32, kDisplay),
    N(10, "fill-rule", T_STR), N(11, "stroke-linecap", T_STR), N(12, "stroke-linejoin", T_STR),
    N(13, "stroke-dashoffset", T_NUM), N(14, "stroke-miterlimit", T_NUM), N(15, "color", T_COLOR),
    E(16, "text-anchor", T_ENUM32, kTextAnchor), E(17, "text-decoration", T_ENUM32, kTextDecoration),
    N(18, "color-interpolation", T_NONE), N(19, "color-rendering", T_NONE),
    N(20, "letter-spacing", T_NONE), N(21, "word-spacing", T_NONE),
    N(22, "fill-opacity", T_NUM), N(23, "stroke-opacity", T_NUM), N(24, "opacity", T_NUM),
    N(25, "textLength", T_NUM), N(26, "width", T_SIZE), N(27, "height", T_SIZE),
    N(28, "r", T_NUM), N(29, "rx", T_NUM), N(30, "ry", T_NUM), N(31, "horiz-adv-x", T_NUM),
    N(32, "horiz-origin-x", T_NUM), N(33, "horiz-origin-y", T_NUM), N(34, "ascent", T_NUM),
    N(35, "descent", T_NUM), N(36, "alphabetic", T_NUM), N(37, "underline-position", T_NUM),
    N(38, "underline-thickness", T_NUM), N(39, "overline-position", T_NUM),
    N(40, "overline-thickness", T_NUM), N(41, "strikethrough-position", T_NUM),
    N(42, "strikethrough-thickness", T_NUM), N(43, "units-per-em", T_NUM),
    N(44, "word-spacing", T_NONE), N(45, "letter-spacing", T_NONE),
    N(46, "cx", T_NUM), N(47, "cy", T_NUM), N(48, "y", T_COORD), N(49, "x", T_COORD),
    N(50, "y1", T_NUM), N(51, "y2", T_NUM), N(52, "x1", T_NUM), N(53, "x2", T_NUM), N(54, "k", T_NUM),
    N(55, "g1", T_STR), N(56, "g2", T_STR), N(57, "u1", T_STR), N(58, "u2", T_STR),
    N(59, "unicode", T_STR), N(60, "glyph-name", T_STR), N(61, "lang", T_NONE),
    N(62, "text-decoration", T_NONE),
    N(64, "rotate", T_FLOATS), N(65, "cdata", T_NONE), N(66, "transform", T_TRANSFORM),
    N(67, "style", T_NONE),
    N(71, "from", T_ANIMVALUE), N(72, "to", T_ANIMVALUE), N(73, "by", T_ANIMVALUE),
    N(74, "attributeName", T_ATTRNAME), N(75, "pathLength", T_NONE),
    N(76, "version", T_NUM), N(77, "stroke-width", T_NONE), N(78, "points", T_POINTS), N(79, "d", T_PATH),
    N(80, "type", T_TTYPE), N(81, "stop-color", T_COLOR), N(82, "fx", T_NUM), N(83, "fy", T_NUM),
    N(84, "offset", T_NUM), E(85, "spreadMethod", T_ENUM8, kSpread),
    E(86, "gradientUnits", T_ENUM8, kUnits),
    N(87, "stop-opacity", T_NUM), N(88, "viewBox", T_NUMS4), N(89, "baseProfile", T_STR),
    E(90, "zoomAndPan", T_ENUM8, kZoom),
    N(91, "preserveAspectRatio", T_STR), N(92, "id", T_STR), N(93, "xml:base", T_STR),
    N(94, "xml:lang", T_STR), N(95, "xml:space", T_STR),
    X(96, "requiredExtensions", T_STRS, " "), X(97, "requiredFeatures", T_STRS, " "),
    X(98, "systemLanguage", T_STRS, ","), N(101, "media", T_NONE), N(102, "title", T_NONE),
    N(103, "xlink:actuate", T_STR), N(104, "xlink:arcrole", T_NONE), N(105, "xlink:role", T_NONE),
    N(106, "xlink:show", T_STR), N(107, "xlink:title", T_STR), N(108, "xlink:type", T_STR),
    N(109, "xlink:href", T_HREF), N(110, "begin", T_BEGIN), N(111, "dur", T_DUR),
    N(112, "repeatCount", T_REPEAT), N(113, "repeatDur", T_MS), N(114, "end", T_END),
    E(115, "restart", T_ENUM8, kRestart),
    X(116, "accumulate", T_FLAG, "sum"), X(117, "additive", T_FLAG, "sum"),
    N(118, "keySplines", T_NONE), N(119, "keyTimes", T_KEYTIMES),
    E(120, "calcMode", T_ENUM8, kCalcMode), N(121, "path", T_NONE), N(122, "path", T_MOTIONPATH),
    N(123, "gradientTransform", T_MATRIX), N(133, "volume", T_NONE), N(134, "audio-level", T_NONE),
    X(135, "fill", T_FLAG, "freeze"), N(136, "xlink:href", T_DATA), N(163, "values", T_VALUES)
};

#undef N
#undef E
#undef X

static const AttrDef* attrDef(u32 id) {
    for (nvg_size i = 0; i < sizeof(kAttrs) / sizeof(kAttrs[0]); i++)
        if (kAttrs[i].id == id) return &kAttrs[i].def;
    return 0;
}

static const char* transformName(u32 code) {
    switch (code) {
        case 0x1f: return "translate";
        case 0x20: return "rotate";
        case 0x21: return "scale";
        case 0x22: return "skewX";
        case 0x23: return "skewY";
    }
    return 0;
}

struct Node;
struct Attr { Str name; Str value; };
struct Elem {
    const char* name;
    Arr<Attr*> attrs;
    Arr<Node*> children;
    Elem() : name(0) {}
    ~Elem();
};
struct Node {
    Elem* el;     /* NULL for a text node */
    Str text;
    Node() : el(0) {}
    ~Node() { nvgDel(el); }
};
Elem::~Elem() {
    for (nvg_size i = 0; i < attrs.size(); i++) nvgDel(attrs[i]);
    for (nvg_size j = 0; j < children.size(); j++) nvgDel(children[j]);
}

class SvgbFile {
public:
    SvgbFile(const u8* d, nvg_size n, Ctx* c) : r(d, n, c), ctx(c), pos(0), format(0), fixed(false), bgr(false),
        animParams(3), root(0) {
        parseHeader();
        if (ctx->failed) return;
        parseElements();
    }
    ~SvgbFile() { nvgDel(root); }

    Reader r;
    Ctx* ctx;
    nvg_size pos;
    int format;
    bool fixed, bgr;
    Str animTarget;
    int animParams;
    Elem* root;

private:
    void parseHeader();
    void parseElements();

    u32 rd8b()  { return r.rd8(pos++); }
    u32 rd16b() { u32 v = r.rd16(pos); pos += 2; return v; }
    u32 u32v() { u32 v = r.rd32(pos); pos += 4; return v; }
    int s16() { int v = r.rds16(pos); pos += 2; return v; }
    int s32() { int v = r.rds32(pos); pos += 4; return v; }
    bool bytes(nvg_size n) { bool ok = r.check(pos, n); if (ok) pos += n; return ok; }
    double num();
    void nums(nvg_size n, double* out);
    void str(Str& out);
    void color(Str& out);
    void clock(Str& out, double ms);
    bool timing(Str& out, double time, double offset, const Str& target, u32 event);
    bool readValue(u32 id, const AttrDef& def, const char* element, Str& out);
    bool animValue(u32 id, const char* name, const char* element, int type, Str& out);
    void transformValue(bool isFloat, Str& out);
    bool readPath(bool points, Str& out);
    void failAt(const char* a, u64 n, const char* b, u64 hexpos);
};

void SvgbFile::parseHeader() {
    u32 magic = r.rd32(0);
    if (ctx->failed) return;
    if (magic < 0x03fa56ccu || magic > 0x03fa56cfu) {
        Str m("not an SVGB file (unknown magic 0x");
        m.appendHex(magic);
        m.append(")");
        ctx->fail(m);
        return;
    }
    format = (int)(magic - 0x03fa56ccu);
    fixed = format == 1 || format == 2;
    bgr = format < 2;
    pos = 4;
}

double SvgbFile::num() {
    double v;
    if (fixed) v = (double)r.rds32(pos) / 65536.0;
    else v = r.rdf32(pos);
    pos += 4;
    return v;
}

void SvgbFile::nums(nvg_size n, double* out) {
    for (nvg_size i = 0; i < n; i++) {
        out[i] = num();
        if (ctx->failed) return;
    }
}

void SvgbFile::str(Str& out) {
    u32 n = rd8b();
    nvg_size start = pos;
    if (ctx->failed || !bytes(n)) return;
    const unsigned char* b = r.data() + start;
    u32 i = 0;
    while (i + 1 < n) {
        u32 u = (u32)(b[i] | b[i + 1] << 8);
        i += 2;
        if (u >= 0xd800 && u <= 0xdbff) {
            if (i + 1 < n) {
                u32 u2 = (u32)(b[i] | b[i + 1] << 8);
                if (u2 >= 0xdc00 && u2 <= 0xdfff) {
                    i += 2;
                    appendCodePoint(out, 0x10000 + ((u - 0xd800) << 10) + (u2 - 0xdc00));
                    continue;
                }
            }
            appendCodePoint(out, 0xfffd);
        } else {
            appendCodePoint(out, u);   /* lone low surrogates become U+FFFD there */
        }
    }
    if (n % 2) {
        Str m("odd string length ");
        m.appendUInt(n);
        m.append(" at 0x");
        m.appendHex(pos - n - 1);
        ctx->warn(m);
    }
}

void SvgbFile::color(Str& out) {
    u32 v = u32v();
    if (ctx->failed) return;
    if (v == 0x01ffffffu) { out.append("none"); return; }
    if (v == 0x02ffffffu) { out.append("currentColor"); return; }
    if (v >> 24) {
        Str m("color 0x");
        m.appendHex(v);
        m.append(" has unknown flags, using its RGB value");
        ctx->warn(m);
    }
    if (bgr) v = ((v & 0xff) << 16) | (v & 0xff00) | ((v >> 16) & 0xff);
    appendColorHex(out, (int)((v >> 16) & 0xff), (int)((v >> 8) & 0xff), (int)(v & 0xff));
}

void SvgbFile::clock(Str& out, double ms) {
    if (ms == 2147483647.0) { out.append("indefinite"); return; }
    AppendNum(out, ms / 1000);
    out.appendc('s');
}

bool SvgbFile::timing(Str& out, double time, double offset, const Str& target, u32 event) {
    if (event == 0xff) { clock(out, time); return true; }
    if (event >= 26) {
        Str m("unknown animation event ");
        m.appendUInt(event);
        m.append(" at 0x");
        m.appendHex(pos);
        ctx->fail(m);
        return false;
    }
    if (!target.empty() && !target.eq("unid")) { out.append(target); out.appendc('.'); }
    out.append(kEvents[event]);
    if (offset != 0) {
        out.appendc(offset < 0 ? '-' : '+');
        clock(out, offset < 0 ? -offset : offset);
    }
    return true;
}

static void appendEnum(Str& out, const AttrDef& def, u32 v) { out.append(def.enums[v]); }

bool SvgbFile::readValue(u32 id, const AttrDef& def, const char* element, Str& out) {
    double tmp[8];
    bool isText = element && Str(element).eq("text");
    bool isSvg = element && Str(element).eq("svg");
    bool isMotion = element && Str(element).eq("animateMotion");
    bool isMpath = element && Str(element).eq("mpath");
    bool isXform = element && Str(element).eq("animateTransform");
    switch (def.type) {
    case T_NUM: {
        double v = num();
        if (ctx->failed) return false;
        if (id == 25 && v == 0) return false;     /* the encoder writes textLength as 0 */
        AppendNum(out, v);
        return true;
    }
    case T_NUMS: case T_COORD: case T_NUMS4: {
        if (def.type == T_COORD && !isText) { double v = num(); if (ctx->failed) return false; AppendNum(out, v); return true; }
        nvg_size n = def.type == T_NUMS4 ? 4 : rd8b();
        if (ctx->failed) return false;
        for (nvg_size i = 0; i < n; i++) {
            double v = num();
            if (ctx->failed) return false;
            if (i) out.appendc(' ');
            AppendNum(out, v);
        }
        return true;
    }
    case T_FLOATS: {
        if (isMotion) {
            int v = s16();
            if (ctx->failed) return false;
            if (v == -100) out.append("auto");
            else if (v == -200) out.append("auto-reverse");
            else out.appendInt(v);
            return true;
        }
        u32 n = rd8b();
        if (ctx->failed || !r.check(pos, 4 * (nvg_size)n)) return false;
        for (u32 i = 0; i < n; i++) {
            if (i) out.appendc(' ');
            AppendNum(out, r.rdf32(pos + 4 * (nvg_size)i));
        }
        pos += 4 * (nvg_size)n;
        return true;
    }
    case T_SIZE: {
        u32 percent = isSvg ? rd8b() : 0;
        double v = num();
        if (ctx->failed) return false;
        AppendNum(out, v);
        if (percent) out.appendc('%');
        return true;
    }
    case T_STR:
        str(out);
        return !ctx->failed;
    case T_STRS: {
        u32 n = rd8b();
        for (u32 i = 0; i < n && !ctx->failed; i++) {
            if (i) out.append(def.extra);
            str(out);
        }
        return !ctx->failed;
    }
    case T_COLOR:
        color(out);
        return !ctx->failed;
    case T_PAINT: {
        u32 flag = rd8b();
        if (ctx->failed) return false;
        if (flag == 0) { color(out); return !ctx->failed; }
        if (flag == 1) {
            out.append("url(#");
            str(out);
            out.append(")");
            return !ctx->failed;
        }
        Str m("unknown paint flag ");
        m.appendUInt(flag);
        m.append(" at 0x");
        m.appendHex(pos - 1);
        ctx->fail(m);
        return false;
    }
    case T_ENUM8: case T_ENUM32: {
        u32 v = def.type == T_ENUM8 ? rd8b() : u32v();
        if (ctx->failed) return false;
        if (v < (u32)def.nenums) { appendEnum(out, def, v); return true; }
        Str m("unknown value ");
        m.appendUInt(v);
        m.append(" for ");
        m.append(def.name);
        m.append(", attribute dropped");
        ctx->warn(m);
        return false;
    }
    case T_TRANSFORM: case T_MATRIX: {
        nums(6, tmp);
        if (ctx->failed) return false;
        if (def.type == T_TRANSFORM) u32v();
        if (ctx->failed) return false;
        double m6[6] = {tmp[0], tmp[3], tmp[1], tmp[4], tmp[2], tmp[5]};
        out.append("matrix(");
        appendNums(out, m6, 6, ' ');
        out.append(")");
        return true;
    }
    case T_PATH: case T_POINTS:
        return readPath(def.type == T_POINTS, out);
    case T_HREF: {
        Str href;
        str(href);
        if (ctx->failed) return false;
        if (href.at(0) == '#') {
            if (isMpath) rd8b();
            Str id2;
            str(id2);
            if (ctx->failed) return false;
        }
        if (href.empty()) return false;
        out.append(href);
        return true;
    }
    case T_FLAG:
        out.append(def.extra);
        return true;
    case T_MS: {
        int v = s32();
        if (ctx->failed) return false;
        clock(out, (double)v);
        return true;
    }
    case T_DUR: {
        int v = s32();
        rd8b();
        if (ctx->failed) return false;
        clock(out, (double)v);
        return true;
    }
    case T_REPEAT: {
        u32 v = u32v();
        if (ctx->failed) return false;
        if (v == 0xffff) out.append("indefinite");
        else out.appendUInt(v);
        return true;
    }
    case T_INT: {
        int v = s32();
        if (ctx->failed) return false;
        out.appendInt(v);
        return true;
    }
    case T_INTQ: {
        Str m("animation value of unknown meaning at 0x");
        m.appendHex(pos);
        m.append(", written as a number");
        ctx->warn(m);
        int v = s32();
        if (ctx->failed) return false;
        out.appendInt(v);
        return true;
    }
    case T_BEGIN: {
        if (rd8b() == 1) { if (ctx->failed) return false; out.append("indefinite"); return true; }
        if (ctx->failed) return false;
        u32 n = rd8b();
        for (u32 i = 0; i < n && !ctx->failed; i++) {
            int time = s32();
            int offset = s32();
            bytes(4);
            Str ref;
            str(ref);
            bytes(2);
            u32 ev = rd8b();
            if (ctx->failed) return false;
            if (i) out.appendc(';');
            if (!timing(out, (double)time, (double)offset, ref, ev)) return false;
        }
        u32 k = rd8b();
        if (ctx->failed) return false;
        bytes(4 * (nvg_size)k + 9);
        return !ctx->failed;
    }
    case T_END: {
        u32 i = rd8b();
        if (ctx->failed) return false;
        if (i) {
            Str m("unknown end flag ");
            m.appendUInt(i);
            m.append(" at 0x");
            m.appendHex(pos - 1);
            ctx->fail(m);
            return false;
        }
        u32 event = rd8b();
        bytes(4);
        Str endRef;
        str(endRef);
        int v = s32();
        if (ctx->failed) return false;
        if (event == 0xff) clock(out, (double)v);
        else return timing(out, 0, (double)v, endRef, event);
        return true;
    }
    case T_KEYTIMES: {
        u32 n = rd16b();
        for (u32 i = 0; i < n && !ctx->failed; i++) {
            u32 v = rd16b();
            if (ctx->failed) return false;
            double x = (double)v / 255.0 * 100.0;
            double fl = (double)(u64)x;
            double rr = (x - fl) >= 0.5 ? fl + 1 : fl;
            if (i) out.appendc(';');
            AppendNum(out, rr / 100.0);
        }
        return !ctx->failed;
    }
    case T_TTYPE: {
        if (!isXform) break;
        u32 code = rd8b();
        animParams = (int)rd8b();
        if (ctx->failed) return false;
        const char* tn = transformName(code);
        if (!tn) {
            Str m("unknown transform type ");
            m.appendUInt(code);
            m.append(" at 0x");
            m.appendHex(pos - 2);
            ctx->fail(m);
            return false;
        }
        out.append(tn);
        return true;
    }
    case T_MOTIONPATH: {
        Str v;
        if (!readPath(false, v)) return false;
        rd8b();
        if (ctx->failed) return false;
        if (v.empty()) return false;
        out.append(v);
        return true;
    }
    case T_ATTRNAME: {
        u32 i = rd16b();
        if (!isXform) rd8b();
        if (ctx->failed) return false;
        if (i == 0xffff) {
            Str m("the encoder did not record the attributeName of <");
            m.append(element);
            m.append("> at 0x");
            m.appendHex(pos);
            m.append(" (it cannot animate that attribute)");
            ctx->warn(m);
            return false;
        }
        const AttrDef* t = attrDef(i);
        if (!t) {
            Str m("attributeName refers to unknown attribute ");
            m.appendUInt(i);
            ctx->fail(m);
            return false;
        }
        animTarget = Str(t->name);
        out.append(t->name);
        return true;
    }
    case T_ANIMVALUE:
        if (isXform) { transformValue(id == 71, out); return !ctx->failed; }
        return animValue(id, def.name, element, -1, out);
    case T_VALUES: {
        if (isXform) {
            u32 n = rd16b();
            for (u32 i = 0; i < n && !ctx->failed; i++) {
                if (i) out.appendc(';');
                transformValue(false, out);
            }
            return !ctx->failed;
        }
        u32 t = rd8b();
        u32 n = rd16b();
        if (ctx->failed) return false;
        for (u32 i = 0; i < n && !ctx->failed; i++) {
            if (i) out.appendc(';');
            if (!animValue(id, def.name, element, (int)t, out)) {
                if (ctx->failed) return false;
            }
        }
        return !ctx->failed;
    }
    case T_DATA: {
        u32 n = u32v();
        nvg_size start = pos;
        if (ctx->failed || !bytes(n)) return false;
        const unsigned char* b = r.data() + start;
        for (u32 i = 0; i < n; i++) appendCodePoint(out, b[i]);
        return true;
    }
    }
    Str m("cannot decode SVGB attribute ");
    m.appendUInt(id);
    m.append(" (");
    m.append(def.name);
    m.append(") at 0x");
    m.appendHex(pos - 2);
    m.append(": its encoding is not known yet");
    ctx->fail(m);
    return false;
}

/* One animation value: u8 value type (unless given), then the value */
bool SvgbFile::animValue(u32 id, const char* name, const char* element, int type, Str& out) {
    if (type < 0) type = (int)rd8b();
    if (ctx->failed) return false;
    AttrDef d;
    d.name = name; d.enums = 0; d.nenums = 0; d.extra = 0;
    switch (type) {
        case 0: d.type = T_INT; break;
        case 2: d.type = T_COLOR; break;
        case 3: case 0x62: d.type = T_NUM; break;
        case 7: return readPath(animTarget.eq("points"), out);
        case 0x35: d.type = T_ENUM32; d.enums = kDisplay; d.nenums = 17; break;
        case 0x45: d.type = T_ENUM32; d.enums = kVisibility; d.nenums = 2; break;
        case 0x49: case 99: d.type = T_INTQ; break;
        default: {
            Str m("unknown animation value type ");
            m.appendUInt((u32)type);
            m.append(" at 0x");
            m.appendHex(pos - 1);
            m.append(": its encoding is not known yet");
            ctx->fail(m);
            return false;
        }
    }
    return readValue(id, d, element, out);
}

void SvgbFile::transformValue(bool isFloat, Str& out) {
    double v[3];
    if (isFloat) {
        if (!r.check(pos, 12)) return;
        for (int i = 0; i < 3; i++) v[i] = r.rdf32(pos + 4 * (nvg_size)i);
        pos += 12;
    } else {
        nums(3, v);
        if (ctx->failed) return;
    }
    int n = animParams < 3 ? animParams : 3;
    appendNums(out, v, n, ' ');
}

bool SvgbFile::readPath(bool points, Str& out) {
    nvg_size start = pos;
    u32 nseg = rd16b();
    nvg_size segStart = pos;
    if (ctx->failed || !bytes(nseg)) return false;
    u32 ncoord = rd16b();
    if (ctx->failed) return false;
    Arr<double> coords;
    for (u32 i = 0; i < ncoord; i++) {
        double v = num();
        if (ctx->failed) return false;
        coords.push(v);
    }
    if (points) {
        if (coords.size() % 2) {
            Str m("odd number of point coordinates at 0x");
            m.appendHex(start);
            ctx->warn(m);
        }
        for (nvg_size k = 0; k + 1 < coords.size(); k += 2) {
            if (k) out.appendc(' ');
            AppendNum(out, coords[k]);
            out.appendc(',');
            AppendNum(out, coords[k + 1]);
        }
        return true;
    }
    nvg_size c = 0;
    for (u32 i = 0; i < nseg; i++) {
        u32 s = r.data()[segStart + i];
        static const char kLetters[5] = {'M', 'L', 'Q', 'C', 'Z'};
        static const int kCounts[5] = {2, 2, 4, 6, 0};
        if (s > 4) {
            Str m("unknown path segment type ");
            m.appendUInt(s);
            m.append(" at 0x");
            m.appendHex(start);
            ctx->fail(m);
            return false;
        }
        if (c + (nvg_size)kCounts[s] > coords.size()) {
            Str m("path at 0x");
            m.appendHex(start);
            m.append(" has too few coordinates");
            ctx->fail(m);
            return false;
        }
        if (i) out.appendc(' ');
        out.appendc(kLetters[s]);
        for (int k = 0; k < kCounts[s]; k++) {
            if (k) out.appendc(' ');
            AppendNum(out, coords[c + (nvg_size)k]);
        }
        c += (nvg_size)kCounts[s];
    }
    if (c < coords.size()) {
        Str m("path at 0x");
        m.appendHex(start);
        m.append(" has ");
        m.appendUInt(coords.size() - c);
        m.append(" unused coordinates");
        ctx->warn(m);
    }
    return true;
}

void SvgbFile::parseElements() {
    Arr<Elem*> stack;
    int rootCount = 0;
    for (;;) {
        nvg_size at = pos;
        u32 code = rd8b();
        if (ctx->failed) return;
        if (code == 0xff) break;
        if (code == 0xfe) {
            if (!stack.size()) {
                Str m("element end without element at 0x");
                m.appendHex(at);
                ctx->fail(m);
                return;
            }
            stack.pop();
            continue;
        }
        if (code == 0xfd) {
            if (!stack.size()) {
                Str m("text outside of any element at 0x");
                m.appendHex(at);
                ctx->fail(m);
                return;
            }
            Node* nd = nvgNew<Node>();
            if (!nd) { ctx->fail(Str("out of memory")); return; }
            str(nd->text);
            if (ctx->failed) { nvgDel(nd); return; }
            stack[stack.size() - 1]->children.push(nd);
            continue;
        }
        const char* name = code < 49 ? kElements[code] : 0;
        if (!name) {
            Str m("unknown SVGB element ");
            m.appendUInt(code);
            m.append(" at 0x");
            m.appendHex(at);
            ctx->fail(m);
            return;
        }
        if (!stack.size() && rootCount > 0) {
            Str m("second root element <");
            m.append(name);
            m.append("> at 0x");
            m.appendHex(at);
            ctx->fail(m);
            return;
        }
        Elem* el = nvgNew<Elem>();
        if (!el) { ctx->fail(Str("out of memory")); return; }
        el->name = name;
        animTarget.clear();
        animParams = 3;
        for (;;) {
            nvg_size apos = pos;
            u32 id = rd16b();
            if (ctx->failed) { nvgDel(el); return; }
            if (id == 1000) break;
            const AttrDef* def = attrDef(id);
            if (!def) {
                Str m("unknown SVGB attribute ");
                m.appendUInt(id);
                m.append(" at 0x");
                m.appendHex(apos);
                ctx->fail(m);
                nvgDel(el);
                return;
            }
            Str value;
            bool has = readValue(id, *def, name, value);
            if (ctx->failed) { nvgDel(el); return; }
            if (!has) continue;
            Attr* dup = 0;
            for (nvg_size k = 0; k < el->attrs.size(); k++)
                if (el->attrs[k]->name.eq(def->name)) { dup = el->attrs[k]; break; }
            if (dup) {
                Str m("<");
                m.append(name);
                m.append("> at 0x");
                m.appendHex(at);
                m.append(" sets ");
                m.append(def->name);
                m.append(" twice, keeping the last value");
                ctx->warn(m);
                dup->value = value;
            } else {
                Attr* a = nvgNew<Attr>();
                if (!a) { ctx->fail(Str("out of memory")); nvgDel(el); return; }
                a->name = Str(def->name);
                a->value = value;
                el->attrs.push(a);
            }
        }
        if (stack.size()) {
            Node* nd = nvgNew<Node>();
            if (!nd) { ctx->fail(Str("out of memory")); nvgDel(el); return; }
            nd->el = el;
            stack[stack.size() - 1]->children.push(nd);
        } else {
            root = el;
            rootCount++;
        }
        u32 nextByte = r.rd8(pos);
        if (ctx->failed) return;
        if (nextByte == 0xfe) pos++;
        else stack.push(el);
    }
    if (stack.size()) {
        Str m;
        m.appendUInt(stack.size());
        m.append(" element(s) not closed at end of file");
        ctx->warn(m);
    }
    if (pos < r.length()) {
        Str m;
        m.appendUInt(r.length() - pos);
        m.append(" bytes of trailing data ignored");
        ctx->warn(m);
    }
    if (!root) { ctx->fail(Str("SVGB file contains no elements")); return; }
    if (!Str(root->name).eq("svg")) {
        Str m("root element is <");
        m.append(root->name);
        m.append(">, not <svg>");
        ctx->warn(m);
    }
}

/* ---- SVGB -> SVG text ------------------------------------------------- */

static bool hasXlink(const Elem* el) {
    for (nvg_size i = 0; i < el->attrs.size(); i++)
        if (el->attrs[i]->name.startsWith("xlink:")) return true;
    for (nvg_size j = 0; j < el->children.size(); j++)
        if (el->children[j]->el && hasXlink(el->children[j]->el)) return true;
    return false;
}

static void openTag(Str& out, const Elem* el, bool ns, bool xlink) {
    out.appendc('<');
    out.append(el->name);
    if (ns) {
        out.append(" xmlns=\"http://www.w3.org/2000/svg\"");
        if (xlink) out.append(" xmlns:xlink=\"http://www.w3.org/1999/xlink\"");
    }
    for (nvg_size i = 0; i < el->attrs.size(); i++) {
        out.appendc(' ');
        out.append(el->attrs[i]->name);
        out.append("=\"");
        appendEscaped(out, el->attrs[i]->value, true);
        out.appendc('"');
    }
}

static void inlineContent(Str& out, const Elem* el) {
    for (nvg_size i = 0; i < el->children.size(); i++) {
        const Node* c = el->children[i];
        if (c->el) {
            openTag(out, c->el, false, false);
            if (c->el->children.size()) {
                out.appendc('>');
                inlineContent(out, c->el);
                out.append("</"); out.append(c->el->name); out.appendc('>');
            } else {
                out.append("/>");
            }
        } else {
            appendEscaped(out, c->text, false);
        }
    }
}

static void writeElem(Str& out, const Elem* el, const Str& indent, bool ns, bool xlink) {
    out.append(indent);
    if (!el->children.size()) {
        openTag(out, el, ns, xlink);
        out.append("/>\n");
        return;
    }
    bool hasText = false;
    for (nvg_size i = 0; i < el->children.size(); i++) if (!el->children[i]->el) hasText = true;
    openTag(out, el, ns, xlink);
    if (hasText) {
        out.appendc('>');
        inlineContent(out, el);
        out.append("</"); out.append(el->name); out.append(">\n");
        return;
    }
    out.append(">\n");
    Str sub(indent);
    sub.append("  ");
    for (nvg_size j = 0; j < el->children.size(); j++) writeElem(out, el->children[j]->el, sub, false, false);
    out.append(indent);
    out.append("</"); out.append(el->name); out.append(">\n");
}

/* ====================================================================== */
/* Entry point                                                            */
/* ====================================================================== */

bool Decode(const unsigned char* data, nvg_size len, const char* sourceName, Result& out) {
    Ctx* ctx = &out.ctx;
    if (len >= 3 && data[0] == 0x6e && data[1] == 0x76 && data[2] == 0x67) {
        NvgFile nvgf(data, len, ctx);
        if (ctx->failed) return false;
        SvgBuilder b(nvgf, sourceName);
        b.run(out.svg);
        return !ctx->failed;
    }
    if (len >= 4) {
        u32 magic = (u32)data[0] | (u32)data[1] << 8 | (u32)data[2] << 16 | (u32)data[3] << 24;
        if (magic >= 0x03fa56ccu && magic <= 0x03fa56cfu) {
            SvgbFile sf(data, len, ctx);
            if (ctx->failed) return false;
            prologue(out.svg, sourceName);
            bool xl = hasXlink(sf.root);
            writeElem(out.svg, sf.root, Str(""), true, xl);
            return true;
        }
    }
    ctx->fail(Str("not an NVG or SVGB file (unknown signature)"));
    return false;
}

}  /* namespace nvg */
