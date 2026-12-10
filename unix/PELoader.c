#include "PELoader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "peloader/winnt_types.h"
#include "peloader/pe_linker.h"
#include "peloader/ntoskernel.h"

struct qaac_pe_loader {
    struct pe_image *images;
    size_t count;
};

static int loader_verbose(void)
{
    const char *value = getenv("QAAC_PELOADER_DEBUG");
    return value && *value && strcmp(value, "0") != 0;
}

static void set_error(char *error, size_t error_size, const char *message)
{
    if (error && error_size)
        snprintf(error, error_size, "%s", message);
}

qaac_pe_loader *qaac_pe_loader_create(void)
{
    return calloc(1, sizeof(struct qaac_pe_loader));
}

void qaac_pe_loader_destroy(qaac_pe_loader *loader)
{
    if (!loader)
        return;
    free(loader->images);
    free(loader);
}

int qaac_pe_loader_load(qaac_pe_loader *loader,
                        const char *directory,
                        const char * const *modules,
                        size_t module_count,
                        char *error,
                        size_t error_size)
{
    size_t i;

    if (!loader || !directory || !modules || !module_count) {
        set_error(error, error_size, "invalid PE loader arguments");
        return 0;
    }

    loader->images = calloc(module_count, sizeof(struct pe_image));
    loader->count = module_count;
    if (!loader->images) {
        set_error(error, error_size, "out of memory");
        return 0;
    }

    for (i = 0; i < module_count; ++i) {
        char path[4096];
        struct pe_image *image = &loader->images[i];
        memset(image, 0, sizeof *image);
        snprintf(image->name, sizeof(image->name), "%s", modules[i]);

        if (directory[0] && directory[strlen(directory) - 1] != '/')
            snprintf(path, sizeof(path), "%s/%s", directory, modules[i]);
        else
            snprintf(path, sizeof(path), "%s%s", directory, modules[i]);

        if (!pe_load_library(path, &image->image, &image->size)) {
            if (error && error_size)
                snprintf(error, error_size, "failed to map %s", path);
            return 0;
        }
    }

    int rc = link_pe_images(loader->images, module_count);
    if (rc != 0) {
        if (error && error_size)
            snprintf(error, error_size, "failed to link PE images (error %d)", rc);
        return 0;
    }

    return 1;
}

int qaac_pe_loader_call_entrypoints(qaac_pe_loader *loader,
                                    char *error,
                                    size_t error_size)
{
    size_t i;

    if (!loader || !loader->images) {
        set_error(error, error_size, "PE loader is not initialized");
        return 0;
    }

    for (i = 0; i < loader->count; ++i) {
        struct pe_image *image = &loader->images[i];
        if (!image->entry)
            continue;

        int verbose = loader_verbose();
        if (verbose)
            fprintf(stderr, "peloader: calling %s entry point at %p\n",
                    image->name, (void *)image->entry);
        BOOL ok = image->entry(image->image, DLL_PROCESS_ATTACH, NULL);
        if (verbose)
            fprintf(stderr, "peloader: %s entry point returned %d\n",
                    image->name, (int)ok);
        if (!ok) {
            if (error && error_size)
                snprintf(error, error_size, "%s DllMain failed", image->name);
            return 0;
        }
    }

    return 1;
}

void *qaac_pe_loader_lookup(qaac_pe_loader *loader,
                            const char *dll,
                            const char *name)
{
    void *result = NULL;
    (void)loader;
    if (get_export_ex(dll, name, &result) != 0)
        return NULL;
    return result;
}
