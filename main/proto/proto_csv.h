#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Pure CSV field parsing, response serialization and the stable wire constants
 * (PROTO01 §4–§8).  No ESP-IDF, no motors/tmc: these are the grammar primitives
 * the dispatcher and handlers compose, and the unit tests exercise directly on
 * the host.
 *
 * Response serialization covers the typed fields the EAF emits — unsigned,
 * signed, enum, bool, text, and (since the temperature sensor) a fixed-decimal
 * float. The float *request* parser and the u64/i32 parsers the mount carries
 * are intentionally absent here.
 */

/* Wire protocol version (CSV). */
#define PROTO_VERSION 3

/* Stable command ids (§5). */
#define PROTO_CMD_HANDSHAKE      0
#define PROTO_CMD_CAPABILITIES   1
#define PROTO_CMD_STATE          2
#define PROTO_CMD_STOP           10
#define PROTO_CMD_RESET          17
#define PROTO_CMD_MOVE           18
#define PROTO_CMD_ENABLE         21
#define PROTO_CMD_BOOTLOADER     22

/* Stable result codes (§6). */
#define PROTO_RESULT_OK                    0
#define PROTO_RESULT_INVALID_REQUEST       1
#define PROTO_RESULT_HANDSHAKE_REQUIRED    2
#define PROTO_RESULT_INCOMPATIBLE_PROTOCOL 3
#define PROTO_RESULT_INTERNAL              4
#define PROTO_RESULT_ERROR_STATE           13
#define PROTO_RESULT_OUT_OF_RANGE          18
#define PROTO_RESULT_BUSY                  20
#define PROTO_RESULT_DISABLED              30
#define PROTO_RESULT_COUNTER_CHANGED       31

/* Maximum request fields a single line may carry.  The EAF's widest request is
 * MOVE with four fields; the splitter caps at this bound so a line with more
 * fields is still caught by the exact-arity check. */
#define PROTO_CSV_MAX_FIELDS 8

/* Field-specific decoded text bounds (§3).  Enforced by both the encoder (a
 * value longer than its bound refuses the response) and the decoder (the decode
 * buffer is sized to the bound). */
#define PROTO_TEXT_MAX_NAME             16
#define PROTO_TEXT_MAX_DEVICE_ID        16
#define PROTO_TEXT_MAX_FIRMWARE_VERSION 32

typedef struct {
    const char *start;
    size_t len;
} proto_csv_field_t;

/* Split a line into comma-separated fields.  Returns the field count, or the
 * cap when more fields exist than fit.  Empty fields (leading/trailing/doubled
 * comma) are preserved with len == 0 and rejected by the parsers. */
int proto_csv_split(const char *line, proto_csv_field_t *fields, size_t max);

/*
 * Strict numeric field parsers.  Each returns false (and writes nothing) on a
 * malformed, out-of-range or overflow value.  Grammar per §6.2: unsigned
 * `[0-9]+`, signed `-?[0-9]+` (no `+`, no exponent, no whitespace).  Leading
 * zeros are permitted; INT64_MIN is a valid int64, not a parse error.
 */
bool proto_csv_field_u32(const proto_csv_field_t *f, uint32_t *out);
bool proto_csv_field_i64(const proto_csv_field_t *f, int64_t *out);
/* Boolean field: exactly the single character "0" or "1" (no leading zeros). */
bool proto_csv_field_bool(const proto_csv_field_t *f, bool *out);

/* Bounded response writer — snprintf-based with truncation detection. */
typedef struct {
    char *buf;
    size_t cap;   /* buffer size including the terminating NUL */
    size_t len;   /* bytes written so far, excluding NUL */
    bool overflow;
} proto_csv_writer_t;

void proto_csv_writer_init(proto_csv_writer_t *w, char *buf, size_t cap);

/* Append formatted text.  Sets `overflow` (and stops writing) on truncation. */
void proto_csv_writer_append(proto_csv_writer_t *w, const char *fmt, ...);

/* Append typed fields, each prefixed with a comma when not the first field. */
void proto_csv_put_u32(proto_csv_writer_t *w, uint32_t v);
void proto_csv_put_i64(proto_csv_writer_t *w, int64_t v);
void proto_csv_put_enum(proto_csv_writer_t *w, int v);
void proto_csv_put_bool(proto_csv_writer_t *w, bool v);
/* Append a float field, rounded to `decimals` decimal places (comma-prefixed). */
void proto_csv_put_f32(proto_csv_writer_t *w, float v, int decimals);
/* Append a text field (comma-prefixed).  The value is validated (UTF-8, no
 * control bytes, decoded length within `max_decoded`) and percent-encodes the
 * reserved bytes.  On violation the writer is marked over-long and the response
 * is refused. */
void proto_csv_put_text(proto_csv_writer_t *w, const char *s, size_t max_decoded);
