/* vi: set sw=8 ts=8: (internal/tests/test_map_set.c) */

#include <assert.h>

#include "../scj_free.h"
#include "../scj_map_init.h"
#include "../scj_map_set.h"
#include "../scj_new.h"

void test_map_set(void)
{
        scjson obj;

        obj = _scj_new();
        obj->type = SCJ_OBJECT;

        _scj_map_init(obj);

        _scj_map_set(obj, "name", NULL);

        assert(obj->value.object.map.count == 1);

        _scj_free(obj);
}
