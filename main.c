/* Fast_Str by Hugo Coto
 *
 * Fast comparison at the cost of bigger memory usage.
 *
 * This is a work in progress
 *
 */

#include <assert.h>
#include <err.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// PUBLIC API START

typedef char *Fast_Str;

// constructors
Fast_Str fstr_from_cstr(const char *str);
Fast_Str fstr_from_memory(const void *mem_addr, uint32_t size_bytes);

// utils
void fstr_sort(Fast_Str *base, size_t num_of_elems);

// helpers
int fstr_cmp(const Fast_Str s0, const Fast_Str s1);
int fstr_cmp_ptrs(const Fast_Str *s0, const Fast_Str *s1);

// PUBLIC API END

// internal type
typedef struct Fast_Str_Header Fast_Str_Header;

struct Fast_Str_Header {
        uint32_t size;
        uint32_t capacity;
};

static inline uint32_t
uint32_max(uint32_t a, uint32_t b)
{
        return a >= b ? a : b;
}

static inline uint32_t
load_be32(const void *p)
{
        uint32_t v;
        memcpy(&v, p, sizeof(v));
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        return __builtin_bswap32(v);
#else
        return v;
#endif
}

Fast_Str
fstr_from_memory(const void *mem_addr, uint32_t size_bytes)
{
        // this alloc at least 4 bytes or size + 1. The last byte is always
        // zero, so Fast_Str can be used as a C zero-terminated string (char*)
        assert(mem_addr != NULL);
        assert(size_bytes < UINT32_MAX); // so I can safely add 1
        uint32_t capacity       = uint32_max(sizeof(uint32_t), size_bytes + 1);
        Fast_Str_Header *header = calloc(1, sizeof(Fast_Str_Header) + (size_t) capacity);
        assert(header != NULL);
        header->size     = size_bytes;
        header->capacity = capacity;
        Fast_Str content = (Fast_Str) &header[1];
        // not sure what to do if this fails. Let thing it's not going to fail
        if (memcpy(content, mem_addr, size_bytes) != content) abort();
        return content;
}

Fast_Str
fstr_from_cstr(const char *str)
{
        assert(str != NULL);
        uint32_t len = strlen(str);
        return fstr_from_memory(str, len);
}

int
fstr_cmp(const Fast_Str s0, const Fast_Str s1)
{
        // checks:
        // - 1: size is the same
        // - 2: first 32 bits are the same
        // - 3: the rest of the memory is the same
        Fast_Str_Header *s0h = &((Fast_Str_Header *) s0)[-1];
        Fast_Str_Header *s1h = &((Fast_Str_Header *) s1)[-1];
        if (s0h->size != s1h->size) {
                return (s0h->size > s1h->size) - (s0h->size < s1h->size);
        }

        uint32_t s0i = load_be32(s0); // big-e so they are sorted alphabetically
        uint32_t s1i = load_be32(s1);
        if (s0i != s1i) return (s0i > s1i) - (s0i < s1i);
        if (s0h->size <= sizeof(uint32_t)) return 0;
        return memcmp(s0 + sizeof(uint32_t),
                      s1 + sizeof(uint32_t),
                      s0h->size - sizeof(uint32_t));
}

int
fstr_cmp_ptrs(const Fast_Str *s0, const Fast_Str *s1)
{
        return fstr_cmp(*s0, *s1);
}

static int
qsort_fstr_cmp_ptrs(const void *s0, const void *s1)
{
        return fstr_cmp_ptrs(s0, s1);
}

void
fstr_sort(Fast_Str *base, size_t num_of_elems)
{
        qsort(base, num_of_elems, sizeof(Fast_Str), qsort_fstr_cmp_ptrs);
}

int
main(int argc, char **argv)
{
        char buf[1024];
        char *c;
        Fast_Str list[1024];
        int list_len = 0;

        while (list_len < (int) (sizeof list / sizeof *list) &&
               fgets(buf, sizeof buf, stdin) != NULL) {
                if ((c = strchr(buf, '\n'))) *c = 0;

                list[list_len++] = fstr_from_cstr(buf);
        }

        fstr_sort(list, list_len);
        for (int i = 0; i < list_len; i++) {
                printf("Entry %d: %s\n", i, list[i]);
        }

        return 0;
        (void) argc, (void) argv;
}
