#define _POSIX_C_SOURCE 200809L
#include "scj_parse.h"

#include <stdlib.h>
#include <string.h>

#include "../scjson.h"
#include "scj_add.h"
#include "scj_at.h"
#include "scj_free.h"
#include "scj_len.h"
#include "scj_lexer.h"
#include "scj_map_set.h"
#include "scj_new.h"

static scjson parse_value(scj_lexer* l);
static scjson parse_array(scj_lexer* l);
static scjson parse_object(scj_lexer* l);

static void set_error(scjson j, scj_error type, const char* msg, scj_lexer* l) {
        if (!j) return;
        j->error.type    = type;
        j->error.message = msg ? msg : "parse error";
        if (l) {
                j->error.loc.line     = l->line;
                j->error.loc.column   = l->column;
                j->error.loc.position = l->pos;
        }
}

static int hex_value(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
}

static int parse_hex4(const char* s, unsigned int* out) {
        unsigned int val = 0;
        for (int i = 0; i < 4; i++) {
                int h = hex_value(s[i]);
                if (h < 0) return 0;
                val = (val << 4) | (unsigned int)h;
        }
        *out = val;
        return 1;
}

static void append_utf8(char* out, size_t* w, unsigned int cp) {
        if (cp <= 0x7F) {
                out[(*w)++] = (char)cp;
        } else if (cp <= 0x7FF) {
                out[(*w)++] = (char)(0xC0 | (cp >> 6));
                out[(*w)++] = (char)(0x80 | (cp & 0x3F));
        } else if (cp <= 0xFFFF) {
                out[(*w)++] = (char)(0xE0 | (cp >> 12));
                out[(*w)++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                out[(*w)++] = (char)(0x80 | (cp & 0x3F));
        } else {
                out[(*w)++] = (char)(0xF0 | (cp >> 18));
                out[(*w)++] = (char)(0x80 | ((cp >> 12) & 0x3F));
                out[(*w)++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                out[(*w)++] = (char)(0x80 | (cp & 0x3F));
        }
}

static char* decode_json_string(const char* src, size_t len, scj_error* err) {
        char* out = malloc(len + 1);
        if (!out) {
                if (err) *err = SCJ_ERR_ALLOC;
                return NULL;
        }

        size_t w = 0;
        for (size_t i = 0; i < len; i++) {
                unsigned char c = (unsigned char)src[i];
                if (c < 0x20) {
                        free(out);
                        if (err) *err = SCJ_ERR_INVALID_STRING;
                        return NULL;
                }
                if (c != '\\') {
                        out[w++] = (char)c;
                        continue;
                }

                if (i + 1 >= len) {
                        free(out);
                        if (err) *err = SCJ_ERR_INVALID_STRING;
                        return NULL;
                }

                char esc = src[++i];
                switch (esc) {
                        case '"':
                        case '\\':
                        case '/':
                                out[w++] = esc;
                                break;
                        case 'b':
                                out[w++] = '\b';
                                break;
                        case 'f':
                                out[w++] = '\f';
                                break;
                        case 'n':
                                out[w++] = '\n';
                                break;
                        case 'r':
                                out[w++] = '\r';
                                break;
                        case 't':
                                out[w++] = '\t';
                                break;
                        case 'u': {
                                unsigned int cp = 0;
                                if (i + 4 >= len ||
                                    !parse_hex4(src + i + 1, &cp)) {
                                        free(out);
                                        if (err) *err = SCJ_ERR_INVALID_STRING;
                                        return NULL;
                                }
                                i += 4;

                                if (cp >= 0xD800 && cp <= 0xDBFF) {
                                        unsigned int low = 0;
                                        if (i + 6 >= len ||
                                            src[i + 1] != '\\' ||
                                            src[i + 2] != 'u' ||
                                            !parse_hex4(src + i + 3, &low) ||
                                            low < 0xDC00 || low > 0xDFFF) {
                                                free(out);
                                                if (err)
                                                        *err =
                                                            SCJ_ERR_INVALID_STRING;
                                                return NULL;
                                        }
                                        cp = 0x10000 + ((cp - 0xD800) << 10) +
                                             (low - 0xDC00);
                                        i += 6;
                                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                                        free(out);
                                        if (err) *err = SCJ_ERR_INVALID_STRING;
                                        return NULL;
                                }

                                if (cp == 0) {
                                        free(out);
                                        if (err) *err = SCJ_ERR_INVALID_STRING;
                                        return NULL;
                                }

                                append_utf8(out, &w, cp);
                                break;
                        }
                        default:
                                free(out);
                                if (err) *err = SCJ_ERR_INVALID_STRING;
                                return NULL;
                }
        }

        out[w] = '\0';
        if (err) *err = SCJ_OK;
        return out;
}

static scjson parse_value(scj_lexer* l) {
        scjson j = scj_new();
        if (!j) return NULL;

        if (!l) {
                set_error(j, SCJ_ERR_PARSE, "Lexer is NULL", NULL);
                return j;
        }

        scj_token t = scj_lexer_next(l);

        switch (t.type) {
                case SCJ_T_STRING: {
                        scj_error err   = SCJ_OK;
                        j->type         = SCJ_STRING;
                        j->value.string = decode_json_string(t.start, t.len,
                                                             &err);
                        if (!j->value.string)
                                set_error(j, err,
                                          err == SCJ_ERR_ALLOC
                                                  ? "Failed to allocate string"
                                                  : "Invalid string escape",
                                          l);
                        return j;
                }

                case SCJ_T_NUMBER:
                        j->type         = SCJ_NUMBER;
                        j->value.number = t.number;
                        return j;

                case SCJ_T_TRUE:
                        j->type          = SCJ_BOOL;
                        j->value.boolean = 1;
                        return j;

                case SCJ_T_FALSE:
                        j->type          = SCJ_BOOL;
                        j->value.boolean = 0;
                        return j;

                case SCJ_T_NULL:
                        j->type = SCJ_NULL;
                        return j;

                case SCJ_T_LBRACK:
                        scj_free(j);
                        return parse_array(l);

                case SCJ_T_LBRACE:
                        scj_free(j);
                        return parse_object(l);

                default:
                        set_error(j, SCJ_ERR_UNEXPECTED_TOKEN,
                                  "Unexpected token", l);
                        return j;
        }
}

static scjson parse_array(scj_lexer* l) {
        scjson arr = scj_new();
        if (!arr) return NULL;

        arr->type                 = SCJ_ARRAY;
        arr->value.array.items    = NULL;
        arr->value.array.count    = 0;
        arr->value.array.capacity = 0;

        scj_token t = scj_lexer_next(l);
        if (t.type == SCJ_T_RBRACK) return arr;

        scj_lexer_pushback(l, t);

        while (1) {
                scjson val = parse_value(l);
                if (!val) {
                        set_error(arr, SCJ_ERR_PARSE,
                                  "Failed to parse array value", l);
                        return arr;
                }

                if (val->error.type != SCJ_OK) {
                        scj_free(arr);
                        return val;
                }

                _scj_add(arr, val);
                if (arr->error.type != SCJ_OK) {
                        scj_free(val);
                        return arr;
                }

                t = scj_lexer_next(l);
                if (t.type == SCJ_T_COMMA) continue;
                if (t.type == SCJ_T_RBRACK) break;

                set_error(arr, SCJ_ERR_UNEXPECTED_TOKEN, "Expected ',' or ']'",
                          l);
                return arr;
        }

        return arr;
}

static scjson parse_object(scj_lexer* l) {
        scjson obj = scj_new();
        if (!obj) return NULL;

        obj->type                      = SCJ_OBJECT;
        obj->value.object.map.buckets  = NULL;
        obj->value.object.map.count    = 0;
        obj->value.object.map.capacity = 0;

        scj_token t = scj_lexer_next(l);
        if (t.type == SCJ_T_RBRACE) return obj;

        scj_lexer_pushback(l, t);

        while (1) {
                t = scj_lexer_next(l);
                if (t.type != SCJ_T_STRING) {
                        set_error(obj, SCJ_ERR_INVALID_KEY,
                                  "Expected string key", l);
                        return obj;
                }

                scj_error err = SCJ_OK;
                char* key     = decode_json_string(t.start, t.len, &err);
                if (!key) {
                        set_error(obj, err,
                                  err == SCJ_ERR_ALLOC
                                          ? "Failed to allocate key"
                                          : "Invalid string escape in key",
                                  l);
                        return obj;
                }

                t = scj_lexer_next(l);
                if (t.type != SCJ_T_COLON) {
                        free(key);
                        set_error(obj, SCJ_ERR_UNEXPECTED_TOKEN,
                                  "Expected ':' after key", l);
                        return obj;
                }

                scjson val = parse_value(l);
                if (!val) {
                        free(key);
                        set_error(obj, SCJ_ERR_PARSE,
                                  "Failed to parse value for key", l);
                        return obj;
                }

                if (val->error.type != SCJ_OK) {
                        free(key);
                        scj_free(obj);
                        return val;
                }

                _scj_map_set(obj, key, val);
                if (obj->error.type != SCJ_OK) {
                        free(key);
                        scj_free(val);
                        return obj;
                }

                free(key);

                t = scj_lexer_next(l);
                if (t.type == SCJ_T_COMMA) continue;
                if (t.type == SCJ_T_RBRACE) break;

                set_error(obj, SCJ_ERR_UNEXPECTED_TOKEN, "Expected ',' or '}'",
                          l);
                return obj;
        }

        return obj;
}

scjson _scj_parse(const char* text) {
        scjson root = scj_new();
        if (!root) return NULL;

        if (!text) {
                set_error(root, SCJ_ERR_INVALID_VALUE, "Input text is NULL",
                          NULL);
                return root;
        }

        scj_lexer* l = scj_lexer_new(text);
        if (!l) {
                set_error(root, SCJ_ERR_ALLOC, "Failed to allocate lexer",
                          NULL);
                return root;
        }

        scjson node = parse_value(l);

        if (!node) {
                scj_lexer_free(&l);
                set_error(root, SCJ_ERR_PARSE, "Failed to parse JSON", NULL);
                return root;
        }

        if (node->error.type != SCJ_OK) {
                scj_lexer_free(&l);
                scj_free(root);
                return node;
        }

        scj_token trailing = scj_lexer_next(l);
        if (trailing.type != SCJ_T_EOF) {
                scj_free(node);
                root->error.type         = SCJ_ERR_UNEXPECTED_TOKEN;
                root->error.message      = "Unexpected trailing content";
                root->error.loc.line     = trailing.line;
                root->error.loc.column   = trailing.column;
                root->error.loc.position = trailing.position;
                scj_lexer_free(&l);
                return root;
        }

        scj_lexer_free(&l);

        *root = *node;
        free(node);

        return root;
}
