/* vi: set sw=8 ts=8: (internal/tests/test_parse.c) */

#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "../scj_at.h"
#include "../scj_free.h"
#include "../scj_len.h"
#include "../scj_map_get.h"
#include "../scj_parse.h"
#include "../../scjson.h"

static void test_parse_scalar(void)
{
        scjson j;

        j = _scj_parse("\"hello\"");
        assert(j->type == SCJ_STRING);
        assert(strcmp(j->value.string, "hello") == 0);
        _scj_free(j);

        j = _scj_parse("42");
        assert(j->type == SCJ_NUMBER);
        assert(j->value.number == 42);
        _scj_free(j);

        j = _scj_parse("true");
        assert(j->type == SCJ_BOOL && j->value.boolean == 1);
        _scj_free(j);

        j = _scj_parse("false");
        assert(j->type == SCJ_BOOL && j->value.boolean == 0);
        _scj_free(j);

        j = _scj_parse("null");
        assert(j->type == SCJ_NULL);
        _scj_free(j);
}

static void test_parse_array(void)
{
        scjson j = _scj_parse("[1, 2, 3]");
        assert(j != NULL);
        assert(j->type == SCJ_ARRAY);
        assert(_scj_len(j) == 3);

        assert(_scj_at(j, 0)->type == SCJ_NUMBER &&
               _scj_at(j, 0)->value.number == 1);

        assert(_scj_at(j, 1)->type == SCJ_NUMBER &&
               _scj_at(j, 1)->value.number == 2);

        assert(_scj_at(j, 2)->type == SCJ_NUMBER &&
               _scj_at(j, 2)->value.number == 3);

        _scj_free(j);
}

static void test_parse_object(void)
{
        scjson j = _scj_parse("{\"a\":1,\"b\":true,\"c\":\"x\"}");
        assert(j->type == SCJ_OBJECT);
        assert(_scj_len(j) == 3);

        assert(_scj_map_get(j, "a")->type == SCJ_NUMBER &&
               _scj_map_get(j, "a")->value.number == 1);

        assert(_scj_map_get(j, "b")->type == SCJ_BOOL &&
               _scj_map_get(j, "b")->value.boolean == 1);

        assert(_scj_map_get(j, "c")->type == SCJ_STRING &&
               strcmp(_scj_map_get(j, "c")->value.string, "x") == 0);

        _scj_free(j);
}

static void test_parse_nested(void)
{
        scjson j = _scj_parse("{\"arr\":[1,2],\"obj\":{\"x\":10}}");

        scjson arr = _scj_map_get(j, "arr");
        scjson obj = _scj_map_get(j, "obj");

        assert(arr->type == SCJ_ARRAY && _scj_len(arr) == 2);
        assert(_scj_at(arr, 0)->value.number == 1);
        assert(_scj_at(arr, 1)->value.number == 2);

        assert(obj->type == SCJ_OBJECT && _scj_len(obj) == 1);
        assert(_scj_map_get(obj, "x")->value.number == 10);

        _scj_free(j);
}

static void test_parse_escapes(void)
{
        scjson j;

        j = _scj_parse("\"hello\\nworld\"");
        assert(j->error.type == SCJ_OK && j->type == SCJ_STRING);
        assert(strcmp(j->value.string, "hello\nworld") == 0);
        assert(strlen(j->value.string) == 11);
        _scj_free(j);

        j = _scj_parse("\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"");
        assert(j->error.type == SCJ_OK && j->type == SCJ_STRING);
        assert(strcmp(j->value.string, "\"\\/\b\f\n\r\t") == 0);
        _scj_free(j);

        j = _scj_parse("\"\\u0041\\u00e9\\u4E2D\\uD83D\\uDE00\"");
        assert(j->error.type == SCJ_OK && j->type == SCJ_STRING);
        assert(strcmp(j->value.string, "A\xC3\xA9\xE4\xB8\xAD\xF0\x9F\x98\x80") == 0);
        _scj_free(j);

        /* Escapes in object keys must also be decoded */
        j = _scj_parse("{\"a\\nb\":1}");
        assert(j->error.type == SCJ_OK && j->type == SCJ_OBJECT);
        assert(_scj_map_get(j, "a\nb") != NULL);
        assert(_scj_map_get(j, "a\nb")->value.number == 1);
        _scj_free(j);
}

static void test_parse_numbers(void)
{
        scjson j;

        j = _scj_parse("1.5e3");
        assert(j->error.type == SCJ_OK && j->type == SCJ_NUMBER);
        assert(j->value.number == 1500.0);
        _scj_free(j);

        j = _scj_parse("[1.5e3, 2E-2, -0.5, 0, 1e+2]");
        assert(j->error.type == SCJ_OK && j->type == SCJ_ARRAY);
        assert(_scj_len(j) == 5);
        assert(_scj_at(j, 0)->value.number == 1500.0);
        assert(_scj_at(j, 1)->value.number == 0.02);
        assert(_scj_at(j, 2)->value.number == -0.5);
        assert(_scj_at(j, 3)->value.number == 0.0);
        assert(_scj_at(j, 4)->value.number == 100.0);
        _scj_free(j);
}

static void test_parse_errors(void)
{
        const char* invalid[] = {
                "\"unterminated",
                "\"abc\\",
                "\"\\x\"",
                "\"a\nb\"",
                "\"\\u12\"",
                "\"\\u123g\"",
                "\"\\uD800\"",
                "\"\\uDC00\"",
                "\"\\uD800\\u0041\"",
                "\"\\u0000\"",
                "+1",
                "-",
                "01",
                "-01",
                "00",
                ".5",
                "1.",
                "1.e2",
                "1e",
                "1e+",
                "1E-",
                "true false",
                "123 abc",
                "{} []",
                "\"ok\" 1",
                "{\"k\\x\":1}",
                NULL
        };

        for (int i = 0; invalid[i] != NULL; i++) {
                scjson j = _scj_parse(invalid[i]);
                assert(j != NULL);
                assert(j->error.type != SCJ_OK);
                _scj_free(j);
        }

        /* Trailing whitespace must remain valid */
        scjson ok = _scj_parse("  true \t\r\n ");
        assert(ok != NULL && ok->error.type == SCJ_OK);
        assert(ok->type == SCJ_BOOL && ok->value.boolean == 1);
        _scj_free(ok);

        /* Trailing error location points to start of trailing token */
        scjson tr = _scj_parse("true false");
        assert(tr != NULL && tr->error.type == SCJ_ERR_UNEXPECTED_TOKEN);
        assert(tr->error.loc.line == 1);
        assert(tr->error.loc.column == 6);
        assert(tr->error.loc.position == 5);
        _scj_free(tr);
}

void test_parse(void)
{
        test_parse_scalar();
        test_parse_array();
        test_parse_object();
        test_parse_nested();
        test_parse_escapes();
        test_parse_numbers();
        test_parse_errors();
}
