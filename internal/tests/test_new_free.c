/* vi: set sw=8 ts=8: (internal/tests/test_new_free.c) */

#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "../scj_free.h"
#include "../scj_new.h"
#include "../scj_new_typed.h"
#include "../../scjson.h"

static void test_new_not_null(void)
{
        scjson j = _scj_new();
        assert(j != NULL);

        _scj_free(j);
}

static void test_new_initial_state(void)
{
        scjson j = _scj_new();
        assert(j != NULL);

        assert(j->type == SCJ_NULL);

        assert(j->value.object.map.buckets == NULL);
        assert(j->value.object.map.count == 0);
        assert(j->value.object.map.capacity == 0);

        assert(j->value.array.items == NULL);
        assert(j->value.array.count == 0);
        assert(j->value.array.capacity == 0);

        assert(j->value.string == NULL);
        assert(j->value.number == 0);
        assert(j->value.boolean == 0);

        _scj_free(j);
}

static void test_new_error_state(void)
{
        scjson j = _scj_new();
        assert(j != NULL);

        assert(j->error.type == SCJ_OK);
        assert(j->error.message == NULL);

        _scj_free(j);
}

static void test_free_null_safety(void)
{
        _scj_free(NULL);
}

static void test_free_object_chain(void)
{
        scjson root = _scj_new();
        assert(root != NULL);

        scjson child = _scj_new();
        scjson leaf  = _scj_new();

        root->type = SCJ_OBJECT;
        root->value.object.map.capacity = 1;
        root->value.object.map.buckets = calloc(1, sizeof(scj_node*));
        assert(root->value.object.map.buckets != NULL);

        scj_node* n = malloc(sizeof(scj_node));
        assert(n != NULL);

        n->key   = strdup("a");
        n->value = child;
        n->next  = NULL;

        root->value.object.map.buckets[0] = n;
        root->value.object.map.count = 1;

        child->type = SCJ_OBJECT;
        child->value.object.map.capacity = 1;
        child->value.object.map.buckets = calloc(1, sizeof(scj_node*));

        scj_node* n2 = malloc(sizeof(scj_node));
        assert(n2 != NULL);

        n2->key   = strdup("b");
        n2->value = leaf;
        n2->next  = NULL;

        child->value.object.map.buckets[0] = n2;
        child->value.object.map.count = 1;

        _scj_free(root);
}

static void test_free_array_chain(void)
{
        scjson arr = _scj_new();
        assert(arr != NULL);

        arr->type = SCJ_ARRAY;
        arr->value.array.capacity = 2;
        arr->value.array.items = calloc(2, sizeof(scjson));
        assert(arr->value.array.items != NULL);

        scjson a = _scj_new();
        scjson b = _scj_new();

        arr->value.array.items[0] = a;
        arr->value.array.items[1] = b;
        arr->value.array.count = 2;

        _scj_free(arr);
}

static scjson make_typed(scj_type type, ...)
{
        va_list args;
        va_start(args, type);
        scjson value = _scj_vnew_typed(type, args);
        va_end(args);
        return value;
}

static void test_new_typed(void)
{
        char text[] = "hello";
        scjson s = make_typed(SCJ_STRING, (const char*)text);
        text[0] = 'H'; /* The new string must own a copy. */
        scjson n = make_typed(SCJ_NUMBER, 42.0);
        scjson b = make_typed(SCJ_BOOL, 1);

        assert(s != NULL);
        assert(n != NULL);
        assert(b != NULL);

        assert(s->type == SCJ_STRING);
        assert(strcmp(s->value.string, "hello") == 0);

        assert(n->type == SCJ_NUMBER);
        assert(n->value.number == 42.0);

        assert(b->type == SCJ_BOOL);
        assert(b->value.boolean == 1);

        _scj_free(s);
        _scj_free(n);
        _scj_free(b);
}

void test_new_free(void)
{
        test_new_not_null();
        test_new_initial_state();
        test_new_error_state();
        test_free_null_safety();
        test_free_object_chain();
        test_free_array_chain();
        test_new_typed();
}
