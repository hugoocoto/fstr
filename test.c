#undef NDEBUG
#define INCLUDE_FSTR_IMPLEMENTATION
#include "fstr.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t
lcs_oracle(const char *p, uint32_t m, const char *t, uint32_t n)
{
        uint32_t *prev = (uint32_t *) calloc((size_t) m + 1, sizeof(*prev));
        uint32_t *cur  = (uint32_t *) calloc((size_t) m + 1, sizeof(*cur));
        assert(prev != NULL && cur != NULL);

        for (uint32_t j = 1; j <= n; j++) {
                cur[0] = 0;
                for (uint32_t i = 1; i <= m; i++) {
                        if (p[i - 1] == t[j - 1]) {
                                cur[i] = prev[i - 1] + 1;
                        } else {
                                cur[i] = prev[i] > cur[i - 1] ? prev[i] : cur[i - 1];
                        }
                }
                uint32_t *tmp = prev;
                prev          = cur;
                cur           = tmp;
        }

        uint32_t res = prev[m];
        free(prev);
        free(cur);
        return res;
}

static uint32_t
xorshift32(uint32_t *s)
{
        uint32_t x = *s;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        return *s = x;
}

static Fast_Str_Match
check_match(const char *pat_cstr, const char *txt_cstr, const char *want_sub)
{
        Fast_Str_Pattern *pat = fstr_pattern_from_cstr(pat_cstr);
        Fast_Str t            = fstr_from_cstr(txt_cstr);
        Fast_Str w            = fstr_from_cstr(want_sub);
        Fast_Str_Match r      = fstr_match(pat, t);
        Fast_Str sub          = fstr_from_memory(t + r.start, r.end - r.start);

        assert(r.start <= r.end && r.end <= fstr_len(t));
        assert(fstr_cmp(sub, w) == 0);

        fstr_free(sub);
        fstr_free(w);
        fstr_free(t);
        fstr_pattern_free(pat);
        return r;
}

static void
test_single_fstr(void)
{
        Fast_Str a = fstr_from_cstr("apple");
        Fast_Str b = fstr_from_cstr("pear");
        Fast_Str c = fstr_from_memory("apple", 5);
        Fast_Str d = fstr_clone(a);
        Fast_Str e = fstr_from_memory("a\0b", 3);

        assert(fstr_len(a) == 5);
        assert(fstr_len(e) == 3);
        assert(fstr_cmp(b, a) < 0); // shorter sorts first
        assert(fstr_cmp(a, c) == 0);
        assert(fstr_cmp(a, d) == 0);
        assert(memcmp(e, "a\0b", 3) == 0);

        fstr_free(e);
        fstr_free(d);
        fstr_free(c);
        fstr_free(b);
        fstr_free(a);
        fstr_free(NULL);
}

static void
test_pool_ops(void)
{
        const char *words[] = { "zzzzz", "foil", "c___o___i___l" };
        const void *mems[]  = { "coil", "c_o_i_l" };
        const uint32_t sz[] = { 4, 7 };

        Fast_Str s_boil  = fstr_from_cstr("boil");
        Fast_Str s_foal  = fstr_from_cstr("foal");
        Fast_Str fstrs[] = { s_boil, s_foal };

        Fast_Str_Pool *pool = fstr_pool_create();
        fstr_pool_add_many_cstr(pool, words, 3);
        fstr_pool_add_many_memory(pool, mems, sz, 2);
        fstr_pool_add_many_fstr(pool, fstrs, 2);
        fstr_free(s_boil);
        fstr_free(s_foal);
        assert(fstr_pool_len(pool) == 7);

        // Detach a pool string via fstr_clone and verify it outlives the pool
        Fast_Str detached = fstr_clone(fstr_pool_get(pool, 3));
        assert(strcmp(detached, "coil") == 0);

        Fast_Str_Pattern *pat   = fstr_pattern_from_fstr(detached);
        Fast_Str_Pool *filtered = fstr_pool_filter_fuzzy(pat, pool, 1);
        assert(fstr_pool_len(filtered) == 5);

        fstr_pool_sort_fuzzy(pat, filtered);
        const Fast_Str *data = fstr_pool_data(filtered);
        assert(strcmp(data[0], "coil") == 0);
        assert(strcmp(data[1], "c_o_i_l") == 0);
        assert(strcmp(data[2], "c___o___i___l") == 0);
        assert(strcmp(data[3], "boil") == 0);
        assert(strcmp(data[4], "foil") == 0);

        // Chained filter after sort confirms masks/sizes/strs stay in sync
        Fast_Str_Pool *exact_only = fstr_pool_filter_fuzzy(pat, filtered, 0);
        assert(fstr_pool_len(exact_only) == 3);
        fstr_pool_free(exact_only);
        fstr_pool_free(filtered);

        // Edge cases: empty pool, 0 matches, all matches, exact sort, pattern_from_memory
        Fast_Str_Pool *empty = fstr_pool_create();
        Fast_Str_Pool *ef    = fstr_pool_filter_fuzzy(pat, empty, 1);
        assert(fstr_pool_len(ef) == 0);
        fstr_pool_free(ef);
        fstr_pool_free(empty);

        Fast_Str_Pattern *qp = fstr_pattern_from_memory("qqqq", 4);
        Fast_Str_Pool *z     = fstr_pool_filter_fuzzy(qp, pool, 0);
        assert(fstr_pool_len(z) == 0);
        fstr_pool_free(z);
        fstr_pattern_free(qp);

        Fast_Str_Pool *all = fstr_pool_filter_fuzzy(pat, pool, 100);
        assert(fstr_pool_len(all) == 7);
        fstr_pool_sort(all);
        assert(strcmp(fstr_pool_get(all, 0), "boil") == 0);
        assert(strcmp(fstr_pool_get(all, 1), "coil") == 0);
        fstr_pool_free(all);

        fstr_pattern_free(pat);
        fstr_pool_free(pool);

        // Self-aliased batch additions crossing realloc boundary (64 -> 128 -> 256)
        Fast_Str_Pool *dup = fstr_pool_create();
        for (int i = 0; i < 64; i++) {
                char tmp[16];
                snprintf(tmp, sizeof(tmp), "item_%02d", i);
                fstr_pool_add_cstr(dup, tmp);
        }
        fstr_pool_add_many_fstr(dup, fstr_pool_data(dup), fstr_pool_len(dup));
        assert(fstr_pool_len(dup) == 128);
        assert(strcmp(fstr_pool_get(dup, 0), fstr_pool_get(dup, 64)) == 0);
        assert(strcmp(fstr_pool_get(dup, 63), fstr_pool_get(dup, 127)) == 0);

        fstr_pool_add_many_cstr(dup, fstr_pool_data(dup), fstr_pool_len(dup));
        assert(fstr_pool_len(dup) == 256);
        assert(strcmp(fstr_pool_get(dup, 0), fstr_pool_get(dup, 128)) == 0);

        size_t dn              = fstr_pool_len(dup);
        const void **ptrs_copy = (const void **) malloc(dn * sizeof(*ptrs_copy));
        assert(ptrs_copy != NULL);
        for (size_t i = 0; i < dn; i++) ptrs_copy[i] = fstr_pool_get(dup, i);
        fstr_pool_add_many_memory(dup, ptrs_copy, dup->sizes, dn);
        free(ptrs_copy);
        assert(fstr_pool_len(dup) == 512);
        assert(strcmp(fstr_pool_get(dup, 63), fstr_pool_get(dup, 319)) == 0);
        fstr_pool_free(dup);

        // Still valid after pool is freed
        assert(strcmp(detached, "coil") == 0);
        fstr_free(detached);
}

static void
test_fuzzy_and_oracle(void)
{
        Fast_Str_Match r_exact = check_match("coil", "coil", "coil");
        Fast_Str_Match r_gap1  = check_match("coil", "c_o_i_l", "c_o_i_l");
        Fast_Str_Match r_gap3  = check_match("coil", "c___o___i___l", "c___o___i___l");
        Fast_Str_Match r_typo  = check_match("coil", "foil", "foil");
        assert(r_exact.score > r_gap1.score);
        assert(r_gap1.score > r_gap3.score);
        assert(r_gap3.score > r_typo.score);

        // Codex regression: separate match-ending state finds optimal score 200 ("abaa")
        Fast_Str_Match r_consec = check_match("aaa", "aabbabaa", "abaa");
        assert(r_consec.score == 200);

        check_match("fam", "fstr_approx_match", "fstr_approx_m");
        check_match("faprz_mch", "fstr_approx_match", "fstr_approx_match");
        check_match("abcde", "xxabXcdeyy", "abXcde");
        check_match("coat", "xxcotxx", "cot");
        check_match("coils", "xxcoilxx", "coil");
        check_match("coil", "oil", "oil");
        check_match("", "anything", "");
        check_match("abc", "", "");

        uint32_t seed      = 0x12345678U;
        uint32_t lengths[] = { 1, 2, 15, 63, 64, 65, 127, 128, 129, 256, 270 };
        for (size_t i = 0; i < sizeof(lengths) / sizeof(*lengths); i++) {
                uint32_t m = lengths[i];
                for (int trial = 0; trial < 10; trial++) {
                        uint32_t n = xorshift32(&seed) % (m * 2 + 20);
                        uint32_t a = (trial % 3 == 0) ? 2 : (trial % 3 == 1 ? 4 : 26);
                        char *pbuf = (char *) malloc(m + 1);
                        char *tbuf = (char *) malloc(n + 1);
                        assert(pbuf != NULL && tbuf != NULL);
                        for (uint32_t k = 0; k < m; k++) pbuf[k] = (char) ('a' + xorshift32(&seed) % a);
                        for (uint32_t k = 0; k < n; k++) tbuf[k] = (char) ('a' + xorshift32(&seed) % a);

                        Fast_Str_Pattern *pat = fstr_pattern_from_memory(pbuf, m);
                        Fast_Str t            = fstr_from_memory(tbuf, n);
                        uint32_t got          = fstr_lcs_(pat, t, n);
                        uint32_t want         = lcs_oracle(pbuf, m, tbuf, n);
                        assert(got == want);

                        uint64_t tmask = 0;
                        for (uint32_t k = 0; k < n; k++) {
                                tmask |= 1ULL << fstr_mask_bit_[(unsigned char) t[k]];
                        }
                        uint64_t missing = pat->char_mask & ~tmask;
                        uint32_t werr    = 0;
                        while (missing != 0) {
                                werr += pat->bit_weight[fstr_ctz64_(missing)];
                                missing &= missing - 1;
                        }
                        assert(werr <= m - want);

                        Fast_Str_Match r = fstr_match(pat, t);
                        assert(r.start <= r.end && r.end <= n);
                        assert(fstr_score_(pat, t, n) == r.score);

                        fstr_free(t);
                        fstr_pattern_free(pat);
                        free(tbuf);
                        free(pbuf);
                }
        }
}

int
main(void)
{
        test_single_fstr();
        test_pool_ops();
        test_fuzzy_and_oracle();
        printf("all tests passed\n");
        return 0;
}
