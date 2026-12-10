#ifndef QAAC_UNIX_PELOADER_H
#define QAAC_UNIX_PELOADER_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct qaac_pe_loader qaac_pe_loader;

qaac_pe_loader *qaac_pe_loader_create(void);
void qaac_pe_loader_destroy(qaac_pe_loader *loader);
int qaac_pe_loader_load(qaac_pe_loader *loader,
                        const char *directory,
                        const char * const *modules,
                        size_t module_count,
                        char *error,
                        size_t error_size);
int qaac_pe_loader_call_entrypoints(qaac_pe_loader *loader,
                                    char *error,
                                    size_t error_size);
void *qaac_pe_loader_lookup(qaac_pe_loader *loader,
                            const char *dll,
                            const char *name);

#ifdef __cplusplus
}
#endif

#endif
