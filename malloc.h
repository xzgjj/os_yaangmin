#ifndef MALLOC_H
#define MALLOC_H

#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Windows compatibility */
#if defined(_WIN32) || defined(_WIN64)
#include <malloc.h>
/* Windows has _aligned_malloc but not aligned_alloc */
#define aligned_alloc(alignment, size) _aligned_malloc(size, alignment)
#define aligned_free _aligned_free
#else
/* Linux/macOS: aligned_alloc is C11 standard (available in stdlib.h) */
/* No action needed - aligned_alloc is declared in stdlib.h */
#endif

#ifdef __cplusplus
}
#endif

#endif /* MALLOC_H */