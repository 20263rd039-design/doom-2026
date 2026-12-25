// Runs independent pieces of work on all processor cores.
#include <dispatch/dispatch.h>
#include "mac_host.h"

static void run (void* work, size_t i)
{
    ((void (*) (int))work) ((int)i);
}

void Mac_Parallel (int count, void (*work) (int index))
{
    dispatch_apply_f (count, DISPATCH_APPLY_AUTO, (void*)work, run);
}
