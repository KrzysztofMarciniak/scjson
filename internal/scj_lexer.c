/* vi: set sw=8 ts=8: (internal/scj_lexer.c) */
/* scj_lexer.c */
#include "scj_lexer.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* -------------------- Helpers -------------------- */
static char peek(scj_lexer* l) {
        if (!l || l->pos >= l->len) return '\0';
        return l->src[l->pos];
}

static char advance(scj_lexer* l) {
        if (!l) return '\0';
        char c = peek(l);
        if (c == '\0') return '\0';

        l->pos++;
        if (c == '\n') {
                l->line++;
                l->column = 1;
        } else {
                l->column++;
        }
        return c;
}

static void skip_ws(scj_lexer* l) {
        while (l && (peek(l) == ' ' || peek(l) == '\t' || peek(l) == '\r' ||
                     peek(l) == '\n')) {
                advance(l);
        }
}

/* -------------------- Lexer initialization -------------------- */
void scj_lexer_init(scj_lexer* l, const char* input) {
        if (!l || !input) return;
        l->src      = input;
        l->pos      = 0;
        l->len      = strlen(input);
        l->line     = 1;
        l->column   = 1;
        l->pushback = 0;
}

/* -------------------- Pushback support -------------------- */
void scj_lexer_pushback(scj_lexer* l, scj_token t) {
        if (!l) return;
        l->pushback = 1;
        l->pb_token = t;
}

/* -------------------- Lexing functions -------------------- */
static int is_hex_digit(char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
               (c >= 'A' && c <= 'F');
}

static scj_token lex_string(scj_lexer* l) {
        scj_token t = scj_token_init();
        if (!l || peek(l) != '"') {
                t.type = SCJ_T_ERROR;
                return t;
        }

        t.line     = l->line;
        t.column   = l->column;
        t.position = l->pos;

        advance(l);  // skip opening quote
        size_t start = l->pos;

        while (l->pos < l->len) {
                unsigned char c = (unsigned char)l->src[l->pos];

                if (c == '"') break;
                if (c < 0x20) {
                        t.type = SCJ_T_ERROR;
                        return t;
                }
                if (c == '\\') {
                        advance(l);
                        if (l->pos >= l->len) {
                                t.type = SCJ_T_ERROR;
                                return t;
                        }
                        char esc = peek(l);
                        switch (esc) {
                                case '"':
                                case '\\':
                                case '/':
                                case 'b':
                                case 'f':
                                case 'n':
                                case 'r':
                                case 't':
                                        advance(l);
                                        break;
                                case 'u':
                                        advance(l);
                                        for (int i = 0; i < 4; i++) {
                                                if (l->pos >= l->len ||
                                                    !is_hex_digit(
                                                        l->src[l->pos])) {
                                                        t.type = SCJ_T_ERROR;
                                                        return t;
                                                }
                                                advance(l);
                                        }
                                        break;
                                default:
                                        t.type = SCJ_T_ERROR;
                                        return t;
                        }
                        continue;
                }

                advance(l);
        }

        if (peek(l) != '"') {
                t.type = SCJ_T_ERROR;
                return t;
        }

        size_t end = l->pos;
        advance(l);  // skip closing quote

        t.type  = SCJ_T_STRING;
        t.start = l->src + start;
        t.len   = end - start;

        return t;
}

static int match_kw(scj_lexer* l, const char* kw) {
        size_t i = 0;
        while (kw[i]) {
                if (l->pos + i >= l->len || l->src[l->pos + i] != kw[i])
                        return 0;
                i++;
        }
        return 1;
}

static scj_token lex_keyword(scj_lexer* l) {
        scj_token t = scj_token_init();
        t.start     = l->src + l->pos;
        t.line      = l->line;
        t.column    = l->column;
        t.position  = l->pos;

        if (match_kw(l, "true")) {
                t.type = SCJ_T_TRUE;
                t.len  = 4;
                l->pos += 4;
                l->column += 4;
        } else if (match_kw(l, "false")) {
                t.type = SCJ_T_FALSE;
                t.len  = 5;
                l->pos += 5;
                l->column += 5;
        } else if (match_kw(l, "null")) {
                t.type = SCJ_T_NULL;
                t.len  = 4;
                l->pos += 4;
                l->column += 4;
        } else {
                t.type = SCJ_T_ERROR;
                t.len  = 0;
        }

        return t;
}

static scj_token lex_number(scj_lexer* l) {
        scj_token t  = scj_token_init();
        t.line       = l->line;
        t.column     = l->column;
        t.position   = l->pos;
        size_t start = l->pos;

        if (peek(l) == '-') advance(l);

        char c = peek(l);
        if (c == '0') {
                advance(l);
                if (isdigit((unsigned char)peek(l))) {
                        t.type = SCJ_T_ERROR;
                        return t;
                }
        } else if (c >= '1' && c <= '9') {
                while (isdigit((unsigned char)peek(l))) advance(l);
        } else {
                t.type = SCJ_T_ERROR;
                return t;
        }

        if (peek(l) == '.') {
                advance(l);
                if (!isdigit((unsigned char)peek(l))) {
                        t.type = SCJ_T_ERROR;
                        return t;
                }
                while (isdigit((unsigned char)peek(l))) advance(l);
        }

        if (peek(l) == 'e' || peek(l) == 'E') {
                advance(l);
                if (peek(l) == '+' || peek(l) == '-') advance(l);
                if (!isdigit((unsigned char)peek(l))) {
                        t.type = SCJ_T_ERROR;
                        return t;
                }
                while (isdigit((unsigned char)peek(l))) advance(l);
        }

        size_t len = l->pos - start;
        char stack_buf[64];
        char* buf = stack_buf;
        if (len >= sizeof(stack_buf)) {
                buf = (char*)malloc(len + 1);
                if (!buf) {
                        t.type = SCJ_T_ERROR;
                        return t;
                }
        }
        memcpy(buf, l->src + start, len);
        buf[len] = '\0';

        char* endptr = NULL;
        double val   = strtod(buf, &endptr);
        int ok       = (endptr == buf + len);
        if (buf != stack_buf) free(buf);

        if (!ok) {
                t.type = SCJ_T_ERROR;
                return t;
        }

        t.type   = SCJ_T_NUMBER;
        t.start  = l->src + start;
        t.len    = len;
        t.number = val;

        return t;
}

/* -------------------- Public lexer interface -------------------- */
scj_token scj_lexer_next(scj_lexer* l) {
        if (!l) return (scj_token){.type = SCJ_T_ERROR};

        if (l->pushback) {
                l->pushback = 0;
                return l->pb_token;
        }

        skip_ws(l);

        scj_token t = scj_token_init();
        t.line      = l->line;
        t.column    = l->column;
        t.position  = l->pos;

        char c = peek(l);
        if (c == '\0') {
                t.type = SCJ_T_EOF;
                return t;
        }

        switch (c) {
                case '{':
                        advance(l);
                        t.type = SCJ_T_LBRACE;
                        return t;
                case '}':
                        advance(l);
                        t.type = SCJ_T_RBRACE;
                        return t;
                case '[':
                        advance(l);
                        t.type = SCJ_T_LBRACK;
                        return t;
                case ']':
                        advance(l);
                        t.type = SCJ_T_RBRACK;
                        return t;
                case ':':
                        advance(l);
                        t.type = SCJ_T_COLON;
                        return t;
                case ',':
                        advance(l);
                        t.type = SCJ_T_COMMA;
                        return t;
                case '"':
                        return lex_string(l);
        }

        if (isalpha((unsigned char)c)) return lex_keyword(l);
        if (isdigit((unsigned char)c) || c == '-') return lex_number(l);

        advance(l);
        t.type = SCJ_T_ERROR;
        return t;
}
