/* Proto — proto_csv.c — pure CSV parsing and serialization (no ESP-IDF). */
#include "proto_csv.h"

#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Numeric fields are short (int64/u32 at 20 chars); anything longer is either
 * overflow or garbage, so it is rejected before the conversion runs. */
#define PROTO_CSV_MAX_NUM 24

/* ── field splitting ─────────────────────────────────────────────── */

int proto_csv_split(const char *line, proto_csv_field_t *fields, size_t max) {
    if (line == NULL || fields == NULL || max == 0) {
        return -1;
    }

    size_t count = 0;
    const char *s = line;

    for (;;) {
        const char *start = s;
        while (*s != '\0' && *s != ',') {
            s++;
        }
        if (count >= max) {
            return (int) max; /* capped: more fields exist but do not fit */
        }
        /* An empty field (leading/trailing/doubled comma) is represented with
         * len == 0 so cmd/id can still be recovered when it appears in the
         * payload; the field parsers reject it. */
        fields[count].start = start;
        fields[count].len = (size_t) (s - start);
        count++;

        if (*s == '\0') {
            return (int) count;
        }
        s++; /* skip the comma */
    }
}

/* Copy a field into a NUL-terminated buffer; reject an over-long field. */
static bool field_to_buf(const proto_csv_field_t *f, char *buf, size_t cap) {
    if (f == NULL || f->len == 0 || f->len + 1 > cap) {
        return false;
    }
    memcpy(buf, f->start, f->len);
    buf[f->len] = '\0';
    return true;
}

/* ── numeric parsing ─────────────────────────────────────────────── */

bool proto_csv_field_u32(const proto_csv_field_t *f, uint32_t *out) {
    if (f == NULL || out == NULL || f->len == 0 || f->len > PROTO_CSV_MAX_NUM) {
        return false;
    }
    /* strtoul would skip a leading sign or whitespace; reject those first. */
    if (f->start[0] < '0' || f->start[0] > '9') {
        return false;
    }
    char buf[PROTO_CSV_MAX_NUM + 1];
    if (!field_to_buf(f, buf, sizeof(buf))) {
        return false;
    }
    char *end = NULL;
    errno = 0;
    unsigned long v = strtoul(buf, &end, 10);
    if (end != buf + f->len || errno == ERANGE || v > UINT32_MAX) {
        return false;
    }
    *out = (uint32_t) v;
    return true;
}

bool proto_csv_field_i64(const proto_csv_field_t *f, int64_t *out) {
    if (f == NULL || out == NULL || f->len == 0 || f->len > PROTO_CSV_MAX_NUM) {
        return false;
    }
    /* Reject '+' and leading whitespace (strtoll would accept/skip them). */
    char c0 = f->start[0];
    if (c0 != '-' && (c0 < '0' || c0 > '9')) {
        return false;
    }
    char buf[PROTO_CSV_MAX_NUM + 1];
    if (!field_to_buf(f, buf, sizeof(buf))) {
        return false;
    }
    char *end = NULL;
    errno = 0;
    long long v = strtoll(buf, &end, 10);
    if (end != buf + f->len || errno == ERANGE) {
        return false;
    }
    *out = (int64_t) v;
    return true;
}

bool proto_csv_field_bool(const proto_csv_field_t *f, bool *out) {
    if (f == NULL || out == NULL || f->len != 1) {
        return false;
    }
    if (f->start[0] == '0') {
        *out = false;
        return true;
    }
    if (f->start[0] == '1') {
        *out = true;
        return true;
    }
    return false;
}

/* ── UTF-8 validation (used by the response text encoder) ────────── */

static bool utf8_cont(const char *s, size_t len, size_t *i) {
    if (*i >= len) return false;
    unsigned char c = (unsigned char) s[*i];
    if (c < 0x80 || c > 0xBF) return false;
    (*i)++;
    return true;
}

/* Validate a byte sequence as well-formed UTF-8 (RFC 3629), rejecting overlong
 * encodings, surrogates and code points above U+10FFFF. */
static bool utf8_valid(const char *s, size_t len) {
    size_t i = 0;
    while (i < len) {
        unsigned char c = (unsigned char) s[i++];
        if (c < 0x80) continue;
        if (c >= 0xC2 && c <= 0xDF) {
            if (!utf8_cont(s, len, &i)) return false;
        } else if (c == 0xE0) { /* reject overlong 3-byte (U+0000-U+07FF) */
            if (i >= len || (unsigned char) s[i] < 0xA0 || (unsigned char) s[i] > 0xBF) return false;
            i++;
            if (!utf8_cont(s, len, &i)) return false;
        } else if (c >= 0xE1 && c <= 0xEC) {
            if (!utf8_cont(s, len, &i) || !utf8_cont(s, len, &i)) return false;
        } else if (c == 0xED) { /* reject surrogates U+D800-U+DFFF */
            if (i >= len || (unsigned char) s[i] < 0x80 || (unsigned char) s[i] > 0x9F) return false;
            i++;
            if (!utf8_cont(s, len, &i)) return false;
        } else if (c >= 0xEE && c <= 0xEF) {
            if (!utf8_cont(s, len, &i) || !utf8_cont(s, len, &i)) return false;
        } else if (c == 0xF0) { /* reject overlong 4-byte (U+0000-U+FFFF) */
            if (i >= len || (unsigned char) s[i] < 0x90 || (unsigned char) s[i] > 0xBF) return false;
            i++;
            if (!utf8_cont(s, len, &i) || !utf8_cont(s, len, &i)) return false;
        } else if (c >= 0xF1 && c <= 0xF3) {
            if (!utf8_cont(s, len, &i) || !utf8_cont(s, len, &i) || !utf8_cont(s, len, &i)) return false;
        } else if (c == 0xF4) { /* reject above U+10FFFF */
            if (i >= len || (unsigned char) s[i] < 0x80 || (unsigned char) s[i] > 0x8F) return false;
            i++;
            if (!utf8_cont(s, len, &i) || !utf8_cont(s, len, &i)) return false;
        } else {
            return false; /* 0x80-0xC1, 0xF5-0xFF */
        }
    }
    return true;
}

/* ── response writer ─────────────────────────────────────────────── */

void proto_csv_writer_init(proto_csv_writer_t *w, char *buf, size_t cap) {
    w->buf = buf;
    w->cap = cap;
    w->len = 0;
    w->overflow = false;
    if (cap > 0) {
        buf[0] = '\0';
    }
}

void proto_csv_writer_append(proto_csv_writer_t *w, const char *fmt, ...) {
    if (w == NULL || w->overflow || w->len >= w->cap) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(w->buf + w->len, w->cap - w->len, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t) n >= w->cap - w->len) {
        w->overflow = true;
        return;
    }
    w->len += (size_t) n;
}

static void proto_csv_comma(proto_csv_writer_t *w) {
    if (w->len > 0) {
        proto_csv_writer_append(w, ",");
    }
}

void proto_csv_put_u32(proto_csv_writer_t *w, uint32_t v) {
    proto_csv_comma(w);
    proto_csv_writer_append(w, "%lu", (unsigned long) v);
}

void proto_csv_put_i64(proto_csv_writer_t *w, int64_t v) {
    proto_csv_comma(w);
    proto_csv_writer_append(w, "%lld", (long long) v);
}

void proto_csv_put_enum(proto_csv_writer_t *w, int v) {
    proto_csv_comma(w);
    proto_csv_writer_append(w, "%d", v);
}

void proto_csv_put_bool(proto_csv_writer_t *w, bool v) {
    proto_csv_comma(w);
    proto_csv_writer_append(w, "%d", v ? 1 : 0);
}

void proto_csv_put_f32(proto_csv_writer_t *w, float v, int decimals) {
    proto_csv_comma(w);
    proto_csv_writer_append(w, "%.*f", decimals, (double) v);
}

void proto_csv_put_text(proto_csv_writer_t *w, const char *s, size_t max_decoded) {
    /* Mandatory text fields are never null or empty; refuse the response. */
    if (s == NULL || s[0] == '\0') {
        w->overflow = true;
        return;
    }
    proto_csv_comma(w);

    size_t len = strlen(s);
    if (len > max_decoded) {
        w->overflow = true;
        return;
    }
    /* Control bytes are never legal in a text field. */
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char) s[i];
        if (c < 0x20 || c == 0x7F) {
            w->overflow = true;
            return;
        }
    }
    if (!utf8_valid(s, len)) {
        w->overflow = true;
        return;
    }

    /* Percent-encode the reserved bytes so a text value can never inject a
     * separator.  CR/LF are control bytes and are already rejected above. */
    for (const char *p = s; *p != '\0'; p++) {
        switch ((unsigned char) *p) {
        case ',': proto_csv_writer_append(w, "%%2C"); break;
        case '%': proto_csv_writer_append(w, "%%25"); break;
        default:  proto_csv_writer_append(w, "%c", *p); break;
        }
    }
}
