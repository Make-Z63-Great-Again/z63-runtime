#ifndef Z63RT_PLATFORM_ABI_H
#define Z63RT_PLATFORM_ABI_H

#include "z63rt_loader_abi.h"
#include "../runtime/orchestrator.h"

#define Z63RT_PLATFORM_ABI 2u

typedef struct z63rt_platform {
    uint32_t abi;
    uint32_t size;
    uint64_t caps;
    z63_host_ops_t host;
    /* Seal verified .zmod text RX and keep all other pages NX. A successful
     * resident execution keeps this slot sealed for the session. A failed
     * initialization restores it to RW/NX for reuse after withdrawing all
     * references. If restoration fails, return Z63_EXEC_SIMULATE_CRASH.
     *
     * Any native UI provider must scope registration to the initializing
     * UI_MENU module and keep the instance pinned until dispatch drains. */
    z63_module_exec_fn execute;
    /* Optional one-shot publication after resident modules have been pinned. */
    z63_status_t (*publish)(void);
} z63rt_platform_t;

/* Prepare services. Stock hooks must not be installed during preparation. */
typedef z63_status_t (*z63rt_port_entry)(const z63rt_loader_t *, z63rt_platform_t *);

#endif
