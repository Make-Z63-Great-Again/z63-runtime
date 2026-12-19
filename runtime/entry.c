#include "z63rt_platform_abi.h"
#include "z63_mem.h"

z63_status_t z63rt_runtime_start(const z63rt_loader_t *loader, z63rt_session_t *session)
{
    z63rt_image_t image;
    z63rt_platform_t platform;
    z63_runtime_t runtime;
    z63_boot_report_t report;
    size_t length = 0;
    uintptr_t entry;
    z63_status_t status;

    if (!loader || !session || loader->abi != Z63RT_LOADER_ABI ||
        loader->size != sizeof(*loader) || !session->boot_in_progress)
        return Z63_ERR_INVALID;

    if (loader->log_write) loader->log_write(1, "runtime", "port read");
    if (!loader->port_path ||
        loader->read(loader->ctx, loader->port_path, loader->file, loader->file_cap, &length)
            != Z63_OK || length > loader->file_cap ||
        !z63rt_validate_image(loader->file, length, Z63RT_PORT_IMAGE, &loader->identity, &image))
        return Z63_ERR_INVALID;
    entry = z63rt_map_checked(loader, Z63RT_PORT_IMAGE, loader->file, &image);
    if (!entry)
        return Z63_ERR_DENIED;
    memset(&platform, 0, sizeof(platform));
    platform.abi = Z63RT_PLATFORM_ABI;
    platform.size = sizeof(platform);
    status = ((z63rt_port_entry)entry)(loader, &platform);
    if (status != Z63_OK)
        return status;
    if (platform.abi != Z63RT_PLATFORM_ABI || platform.size != sizeof(platform) ||
        !z63rt_text_contains(entry - image.entry, image.text.size,
                             (uintptr_t)platform.execute))
        return Z63_ERR_UNSUPPORTED;

    size_t slots = loader->module_slots ? loader->module_slots : 1;
    size_t pool_size = loader->module_pool_size ? loader->module_pool_size :
                       (loader->module_cap && slots <= SIZE_MAX / loader->module_cap ? slots * loader->module_cap : 0);
    if (!loader->module_image || !loader->module_cap || !pool_size ||
        pool_size % Z63RT_PAGE ||
        (uintptr_t)loader->module_image % Z63RT_PAGE ||
        loader->module_cap % Z63RT_PAGE ||
        slots > SIZE_MAX / loader->module_cap ||
        loader->check_mapping(loader->ctx, (uintptr_t)loader->module_image,
                              pool_size, 6) != 1)
        return Z63_ERR_DENIED;

    if (loader->module_state &&
        ((uintptr_t)loader->module_state % _Alignof(z63_module_instance_t) ||
         slots > loader->module_state_capacity / sizeof(z63_module_instance_t)))
        return Z63_ERR_DENIED;

    const z63_boot_ops_t fs = {.ctx = loader->ctx, .exists = loader->exists, .read = loader->read};
    z63_runtime_init(&runtime, loader->identity.digest, platform.caps, &platform.host, NULL, 0);
    const z63_orchestrator_cfg_t cfg = {
        .boot_ops = &fs, .runtime = &runtime, .exec_fn = platform.execute,
        .exec_user_ctx = (void *)loader,
        .file_buf = loader->file, .file_buf_cap = loader->file_cap,
        .image_buf = loader->module_image, .image_buf_cap = loader->module_cap,
        .image_slots = slots, .instances = loader->module_state,
        .image_pool_size = loader->module_pool_size
    };
    if (loader->log_write) loader->log_write(1, "runtime", "modules");
    status = z63_orchestrator_run_modules(&cfg, &report, Z63RT_ROOT);
    if (status != Z63_OK)
        return status;
    session->modules_loaded = (uint32_t)report.loaded_ok;
    session->modules_failed = (uint32_t)report.failed;
    if (report.crash_simulated || !report.loaded_ok)
        return Z63_ERR_DENIED;
    if (platform.publish) {
        if (!z63rt_text_contains(entry - image.entry, image.text.size,
                                 (uintptr_t)platform.publish))
            return Z63_ERR_DENIED;
        return platform.publish();
    }
    return Z63_OK;
}
