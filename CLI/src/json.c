#include "fl_json.h"

#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct fl_json {
    fl_json_type type;
    bool boolean;
    bool is_uint;
    uint64_t uval;
    double num;
    char *str;
    size_t len;
    size_t capacity;
    fl_json **items;
    char **keys;
};

typedef struct {
    const char *s;
    size_t len;
    size_t pos;
    int depth;
    char *error;
    size_t error_size;
} parser;

static void perror_set(parser *p, const char *fmt, ...)
{
    if (p->error == NULL || p->error_size == 0 || p->error[0] != '\0') return;
    int written = snprintf(p->error, p->error_size, "byte %zu: ", p->pos);
    if (written < 0 || (size_t)written >= p->error_size) return;
    va_list args;
    va_start(args, fmt);
    vsnprintf(p->error + written, p->error_size - (size_t)written, fmt, args);
    va_end(args);
}

static fl_json *node_new(fl_json_type type)
{
    fl_json *node = calloc(1, sizeof *node);
    if (node != NULL) node->type = type;
    return node;
}

static void node_free(fl_json *node)
{
    if (node == NULL) return;
    free(node->str);
    if (node->keys != NULL) {
        for (size_t i = 0; i < node->len; ++i) free(node->keys[i]);
        free(node->keys);
    }
    if (node->items != NULL) {
        for (size_t i = 0; i < node->len; ++i) fl_json_free(node->items[i]);
        free(node->items);
    }
    free(node);
}

void fl_json_free(fl_json *value)
{
    node_free(value);
}

static void skip_ws(parser *p)
{
    while (p->pos < p->len) {
        const char c = p->s[p->pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') p->pos++;
        else break;
    }
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool append_byte(char **buffer, size_t *len, size_t *cap, unsigned char byte,
                        parser *p)
{
    if (*len + 1 >= *cap) {
        const size_t next = *cap == 0 ? 32 : *cap * 2;
        char *grown = realloc(*buffer, next);
        if (grown == NULL) {
            perror_set(p, "out of memory");
            return false;
        }
        *buffer = grown;
        *cap = next;
    }
    (*buffer)[(*len)++] = (char)byte;
    return true;
}

static bool append_utf8(char **buffer, size_t *len, size_t *cap, unsigned cp, parser *p)
{
    if (cp <= 0x7F) {
        return append_byte(buffer, len, cap, (unsigned char)cp, p);
    }
    if (cp <= 0x7FF) {
        return append_byte(buffer, len, cap, (unsigned char)(0xC0 | (cp >> 6)), p) &&
               append_byte(buffer, len, cap, (unsigned char)(0x80 | (cp & 0x3F)), p);
    }
    if (cp <= 0xFFFF) {
        return append_byte(buffer, len, cap, (unsigned char)(0xE0 | (cp >> 12)), p) &&
               append_byte(buffer, len, cap, (unsigned char)(0x80 | ((cp >> 6) & 0x3F)), p) &&
               append_byte(buffer, len, cap, (unsigned char)(0x80 | (cp & 0x3F)), p);
    }
    return append_byte(buffer, len, cap, (unsigned char)(0xF0 | (cp >> 18)), p) &&
           append_byte(buffer, len, cap, (unsigned char)(0x80 | ((cp >> 12) & 0x3F)), p) &&
           append_byte(buffer, len, cap, (unsigned char)(0x80 | ((cp >> 6) & 0x3F)), p) &&
           append_byte(buffer, len, cap, (unsigned char)(0x80 | (cp & 0x3F)), p);
}

static bool parse_hex4(parser *p, unsigned *out)
{
    if (p->pos + 4 > p->len) {
        perror_set(p, "incomplete unicode escape");
        return false;
    }
    unsigned value = 0;
    for (int i = 0; i < 4; ++i) {
        const int digit = hex_digit(p->s[p->pos++]);
        if (digit < 0) {
            perror_set(p, "invalid unicode escape");
            return false;
        }
        value = (value << 4) | (unsigned)digit;
    }
    *out = value;
    return true;
}

static bool parse_string(parser *p, char **out, size_t *out_len)
{
    if (p->pos >= p->len || p->s[p->pos] != '"') {
        perror_set(p, "expected a string");
        return false;
    }
    p->pos++;
    char *buffer = NULL;
    size_t len = 0, cap = 0;
    while (p->pos < p->len) {
        const unsigned char c = (unsigned char)p->s[p->pos++];
        if (c == '"') {
            if (!append_byte(&buffer, &len, &cap, 0, p)) {
                free(buffer);
                return false;
            }
            *out = buffer;
            if (out_len != NULL) *out_len = len - 1;
            return true;
        }
        if (c < 0x20) {
            perror_set(p, "unescaped control character in string");
            free(buffer);
            return false;
        }
        if (c != '\\') {
            if (!append_byte(&buffer, &len, &cap, c, p)) {
                free(buffer);
                return false;
            }
            continue;
        }
        if (p->pos >= p->len) {
            perror_set(p, "unterminated escape");
            free(buffer);
            return false;
        }
        const char esc = p->s[p->pos++];
        switch (esc) {
        case '"': case '\\': case '/':
            if (!append_byte(&buffer, &len, &cap, (unsigned char)esc, p)) {
                free(buffer);
                return false;
            }
            break;
        case 'b':
            if (!append_byte(&buffer, &len, &cap, '\b', p)) return false;
            break;
        case 'f':
            if (!append_byte(&buffer, &len, &cap, '\f', p)) return false;
            break;
        case 'n':
            if (!append_byte(&buffer, &len, &cap, '\n', p)) return false;
            break;
        case 'r':
            if (!append_byte(&buffer, &len, &cap, '\r', p)) return false;
            break;
        case 't':
            if (!append_byte(&buffer, &len, &cap, '\t', p)) return false;
            break;
        case 'u': {
            unsigned cp = 0;
            if (!parse_hex4(p, &cp)) {
                free(buffer);
                return false;
            }
            if (cp >= 0xD800 && cp <= 0xDBFF) {
                if (p->pos + 2 > p->len || p->s[p->pos] != '\\' ||
                    p->s[p->pos + 1] != 'u') {
                    perror_set(p, "unpaired high surrogate");
                    free(buffer);
                    return false;
                }
                p->pos += 2;
                unsigned low = 0;
                if (!parse_hex4(p, &low) || low < 0xDC00 || low > 0xDFFF) {
                    perror_set(p, "invalid low surrogate");
                    free(buffer);
                    return false;
                }
                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
            } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                perror_set(p, "unpaired low surrogate");
                free(buffer);
                return false;
            }
            if (!append_utf8(&buffer, &len, &cap, cp, p)) {
                free(buffer);
                return false;
            }
            break;
        }
        default:
            perror_set(p, "invalid escape sequence");
            free(buffer);
            return false;
        }
    }
    perror_set(p, "unterminated string");
    free(buffer);
    return false;
}

static fl_json *parse_value(parser *p);

static bool append_member(fl_json *node, char *key, fl_json *value, parser *p)
{
    if (node->len == node->capacity) {
        const size_t next = node->capacity == 0 ? 8 : node->capacity * 2;
        fl_json **items = realloc(node->items, next * sizeof *items);
        if (items == NULL) {
            perror_set(p, "out of memory");
            return false;
        }
        node->items = items;
        if (node->type == FL_JSON_OBJECT) {
            char **keys = realloc(node->keys, next * sizeof *keys);
            if (keys == NULL) {
                perror_set(p, "out of memory");
                return false;
            }
            node->keys = keys;
        }
        node->capacity = next;
    }
    node->items[node->len] = value;
    if (node->type == FL_JSON_OBJECT) node->keys[node->len] = key;
    node->len++;
    return true;
}

static fl_json *parse_object(parser *p)
{
    p->pos++;
    p->depth++;
    fl_json *node = node_new(FL_JSON_OBJECT);
    if (node == NULL) {
        perror_set(p, "out of memory");
        p->depth--;
        return NULL;
    }
    skip_ws(p);
    if (p->pos < p->len && p->s[p->pos] == '}') {
        p->pos++;
        p->depth--;
        return node;
    }
    for (;;) {
        skip_ws(p);
        char *key = NULL;
        size_t key_length;
        if (!parse_string(p, &key, &key_length)) goto fail;
        if (memchr(key, '\0', key_length) != NULL) {
            perror_set(p, "NUL in object key");
            free(key);
            goto fail;
        }
        for (size_t i = 0; i < node->len; ++i) {
            if (strcmp(node->keys[i], key) == 0) {
                perror_set(p, "duplicate object key");
                free(key);
                goto fail;
            }
        }
        skip_ws(p);
        if (p->pos >= p->len || p->s[p->pos] != ':') {
            perror_set(p, "expected ':' after object key");
            free(key);
            goto fail;
        }
        p->pos++;
        fl_json *value = parse_value(p);
        if (value == NULL) {
            free(key);
            goto fail;
        }
        if (!append_member(node, key, value, p)) {
            free(key);
            fl_json_free(value);
            goto fail;
        }
        skip_ws(p);
        if (p->pos < p->len && p->s[p->pos] == ',') {
            p->pos++;
            continue;
        }
        if (p->pos < p->len && p->s[p->pos] == '}') {
            p->pos++;
            p->depth--;
            return node;
        }
        perror_set(p, "expected ',' or '}' in object");
        goto fail;
    }
fail:
    fl_json_free(node);
    p->depth--;
    return NULL;
}

static fl_json *parse_array(parser *p)
{
    p->pos++;
    p->depth++;
    fl_json *node = node_new(FL_JSON_ARRAY);
    if (node == NULL) {
        perror_set(p, "out of memory");
        p->depth--;
        return NULL;
    }
    skip_ws(p);
    if (p->pos < p->len && p->s[p->pos] == ']') {
        p->pos++;
        p->depth--;
        return node;
    }
    for (;;) {
        fl_json *value = parse_value(p);
        if (value == NULL) goto fail;
        if (!append_member(node, NULL, value, p)) {
            fl_json_free(value);
            goto fail;
        }
        skip_ws(p);
        if (p->pos < p->len && p->s[p->pos] == ',') {
            p->pos++;
            continue;
        }
        if (p->pos < p->len && p->s[p->pos] == ']') {
            p->pos++;
            p->depth--;
            return node;
        }
        perror_set(p, "expected ',' or ']' in array");
        goto fail;
    }
fail:
    fl_json_free(node);
    p->depth--;
    return NULL;
}

static fl_json *parse_number(parser *p)
{
    const size_t start = p->pos;
    bool is_fraction = false;
    if (p->pos < p->len && p->s[p->pos] == '-') p->pos++;
    if (p->pos >= p->len) {
        perror_set(p, "invalid number");
        return NULL;
    }
    if (p->s[p->pos] == '0') {
        p->pos++;
        if (p->pos < p->len && p->s[p->pos] >= '0' && p->s[p->pos] <= '9') {
            perror_set(p, "leading zero in number");
            return NULL;
        }
    } else if (p->s[p->pos] >= '1' && p->s[p->pos] <= '9') {
        while (p->pos < p->len && p->s[p->pos] >= '0' && p->s[p->pos] <= '9') p->pos++;
    } else {
        perror_set(p, "invalid number");
        return NULL;
    }
    if (p->pos < p->len && p->s[p->pos] == '.') {
        is_fraction = true;
        p->pos++;
        if (p->pos >= p->len || p->s[p->pos] < '0' || p->s[p->pos] > '9') {
            perror_set(p, "invalid fraction in number");
            return NULL;
        }
        while (p->pos < p->len && p->s[p->pos] >= '0' && p->s[p->pos] <= '9') p->pos++;
    }
    bool has_exponent = false;
    if (p->pos < p->len && (p->s[p->pos] == 'e' || p->s[p->pos] == 'E')) {
        has_exponent = true;
        p->pos++;
        if (p->pos < p->len && (p->s[p->pos] == '+' || p->s[p->pos] == '-')) p->pos++;
        if (p->pos >= p->len || p->s[p->pos] < '0' || p->s[p->pos] > '9') {
            perror_set(p, "invalid exponent in number");
            return NULL;
        }
        while (p->pos < p->len && p->s[p->pos] >= '0' && p->s[p->pos] <= '9') p->pos++;
    }
    const size_t n = p->pos - start;
    if (n == 0 || n >= 128) {
        perror_set(p, "number is too long");
        return NULL;
    }
    char token[128];
    memcpy(token, p->s + start, n);
    token[n] = '\0';
    errno = 0;
    char *end = NULL;
    const double value = strtod(token, &end);
    if (errno == ERANGE || !isfinite(value) || end != token + n) {
        perror_set(p, "number is out of range");
        return NULL;
    }
    fl_json *node = node_new(FL_JSON_NUMBER);
    if (node == NULL) {
        perror_set(p, "out of memory");
        return NULL;
    }
    node->num = value;
    if (!is_fraction && !has_exponent && token[0] != '-') {
        uint64_t u = 0;
        bool fits = true;
        for (size_t i = 0; i < n; ++i) {
            const unsigned digit = (unsigned)(token[i] - '0');
            if (u > (UINT64_MAX - digit) / 10) {
                fits = false;
                break;
            }
            u = u * 10 + digit;
        }
        if (fits) {
            node->is_uint = true;
            node->uval = u;
        }
    }
    return node;
}

static fl_json *parse_literal(parser *p, const char *word, fl_json_type type, bool boolean)
{
    const size_t n = strlen(word);
    if (p->len - p->pos < n || memcmp(p->s + p->pos, word, n) != 0) {
        perror_set(p, "invalid literal");
        return NULL;
    }
    p->pos += n;
    fl_json *node = node_new(type);
    if (node == NULL) {
        perror_set(p, "out of memory");
        return NULL;
    }
    node->boolean = boolean;
    return node;
}

static fl_json *parse_value(parser *p)
{
    skip_ws(p);
    if (p->pos >= p->len) {
        perror_set(p, "unexpected end of JSON");
        return NULL;
    }
    if (p->depth > 64) {
        perror_set(p, "JSON nesting is too deep");
        return NULL;
    }
    const unsigned char c = (unsigned char)p->s[p->pos];
    if (c == '{') return parse_object(p);
    if (c == '[') return parse_array(p);
    if (c == '"') {
        char *text = NULL;
        size_t len = 0;
        if (!parse_string(p, &text, &len)) return NULL;
        fl_json *node = node_new(FL_JSON_STRING);
        if (node == NULL) {
            perror_set(p, "out of memory");
            free(text);
            return NULL;
        }
        node->str = text;
        node->len = len;
        return node;
    }
    if (c == 't') return parse_literal(p, "true", FL_JSON_BOOL, true);
    if (c == 'f') return parse_literal(p, "false", FL_JSON_BOOL, false);
    if (c == 'n') return parse_literal(p, "null", FL_JSON_NULL, false);
    if (c == '-' || (c >= '0' && c <= '9')) return parse_number(p);
    perror_set(p, "unexpected character");
    return NULL;
}

fl_json *fl_json_parse(const char *text, size_t length, char *error, size_t error_size)
{
    if (error != NULL && error_size > 0) error[0] = '\0';
    parser p = {.s = text, .len = length, .pos = 0, .depth = 0,
                .error = error, .error_size = error_size};
    fl_json *value = parse_value(&p);
    if (value == NULL) return NULL;
    skip_ws(&p);
    if (p.pos != p.len) {
        perror_set(&p, "trailing characters after JSON value");
        fl_json_free(value);
        return NULL;
    }
    return value;
}

fl_json_type fl_json_typeof(const fl_json *value)
{
    return value == NULL ? FL_JSON_NULL : value->type;
}

const fl_json *fl_json_obj_get(const fl_json *object, const char *key)
{
    if (object == NULL || object->type != FL_JSON_OBJECT || key == NULL) return NULL;
    for (size_t i = 0; i < object->len; ++i) {
        if (strcmp(object->keys[i], key) == 0) return object->items[i];
    }
    return NULL;
}

size_t fl_json_object_size(const fl_json *object)
{
    return object != NULL && object->type == FL_JSON_OBJECT ? object->len : 0;
}

const char *fl_json_object_key(const fl_json *object, size_t index)
{
    if (object == NULL || object->type != FL_JSON_OBJECT || index >= object->len) return NULL;
    return object->keys[index];
}

const fl_json *fl_json_object_value(const fl_json *object, size_t index)
{
    if (object == NULL || object->type != FL_JSON_OBJECT || index >= object->len) return NULL;
    return object->items[index];
}

size_t fl_json_array_size(const fl_json *array)
{
    return array != NULL && array->type == FL_JSON_ARRAY ? array->len : 0;
}

const fl_json *fl_json_array_get(const fl_json *array, size_t index)
{
    if (array == NULL || array->type != FL_JSON_ARRAY || index >= array->len) return NULL;
    return array->items[index];
}

const char *fl_json_string(const fl_json *value)
{
    return value != NULL && value->type == FL_JSON_STRING ? value->str : NULL;
}

bool fl_json_bool(const fl_json *value, bool *out)
{
    if (value == NULL || value->type != FL_JSON_BOOL || out == NULL) return false;
    *out = value->boolean;
    return true;
}

bool fl_json_number(const fl_json *value, double *out)
{
    if (value == NULL || value->type != FL_JSON_NUMBER || out == NULL) return false;
    *out = value->num;
    return true;
}

bool fl_json_uint(const fl_json *value, uint64_t *out)
{
    if (value == NULL || value->type != FL_JSON_NUMBER || !value->is_uint || out == NULL) {
        return false;
    }
    *out = value->uval;
    return true;
}
