#define _POSIX_C_SOURCE 200809L
#define INCLUDE_FSTR_IMPLEMENTATION
#include "fstr.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
read_stdin_pool(Fast_Str_Pool *pool)
{
        char *line     = NULL;
        size_t linecap = 0;
        ssize_t nread;

        while ((nread = getline(&line, &linecap, stdin)) != -1) {
                if (nread > 0 && line[nread - 1] == '\n') nread--;
                if ((size_t) nread >= UINT32_MAX - 3) {
                        fprintf(stderr, "line too long\n");
                        free(line);
                        return -1;
                }
                fstr_pool_add_memory(pool, line, (uint32_t) nread);
        }
        int io_err = ferror(stdin);
        if (io_err) perror("stdin");
        free(line);
        return io_err ? -1 : 0;
}

static int
write_pool_out(const Fast_Str_Pool *pool, int with_prefix)
{
        size_t n              = fstr_pool_len(pool);
        const Fast_Str *items = fstr_pool_data(pool);
        for (size_t i = 0; i < n; i++) {
                if (with_prefix && printf("Entry %zu: ", i) < 0) goto fail;
                uint32_t len = fstr_len(items[i]);
                if (len > 0 && fwrite(items[i], 1, len, stdout) != len) goto fail;
                if (putchar('\n') == EOF) goto fail;
        }
        if (fflush(stdout) != 0 || ferror(stdout)) goto fail;
        return 0;
fail:
        perror("stdout");
        return -1;
}

int
main(int argc, char **argv)
{
        if (argc == 1) {
                Fast_Str_Pool *pool = fstr_pool_create();
                if (read_stdin_pool(pool) != 0) {
                        fstr_pool_free(pool);
                        return 1;
                }
                fstr_pool_sort(pool);
                int status = write_pool_out(pool, 1) == 0 ? 0 : 1;
                fstr_pool_free(pool);
                return status;
        }

        const char *pattern = NULL;
        int has_max_err     = 0;
        uint32_t max_errors = 0;

        if (argc == 2) {
                pattern = argv[1];
        } else if (argc == 4 && strcmp(argv[1], "-e") == 0) {
                const char *arg = argv[2];
                if (arg[0] < '0' || arg[0] > '9') {
                        fprintf(stderr, "invalid max_errors: %s\n", arg);
                        return 1;
                }
                errno           = 0;
                char *end       = NULL;
                unsigned long v = strtoul(arg, &end, 10);
                if (errno != 0 || *end != '\0' || v > UINT32_MAX) {
                        fprintf(stderr, "invalid max_errors: %s\n", arg);
                        return 1;
                }
                has_max_err = 1;
                max_errors  = (uint32_t) v;
                pattern     = argv[3];
        } else {
                fprintf(stderr, "usage: %s [[-e <max_errors>] <pattern>]\n", argv[0]);
                return 1;
        }

        if (!has_max_err) max_errors = (uint32_t) (strlen(pattern) / 2);

        Fast_Str_Pool *pool = fstr_pool_create();
        if (read_stdin_pool(pool) != 0) {
                fstr_pool_free(pool);
                return 1;
        }

        Fast_Str_Pattern *pat   = fstr_pattern_from_cstr(pattern);
        Fast_Str_Pool *filtered = fstr_pool_filter_fuzzy(pat, pool, max_errors);
        fstr_pool_free(pool);
        fstr_pool_sort_fuzzy(pat, filtered);

        int status = write_pool_out(filtered, 0) == 0 ? 0 : 1;

        fstr_pool_free(filtered);
        fstr_pattern_free(pat);
        return status;
}
