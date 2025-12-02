// search.c
#define _POSIX_C_SOURCE 200809L
#include <stdlib.h>
#include "search.h"

// comparator for qsort: descending freq, tie-break by doc_id ascending
static int cmp_desc_freq(const void *pa, const void *pb) {
    const DocResult *a = (const DocResult*)pa;
    const DocResult *b = (const DocResult*)pb;
    if (b->freq != a->freq) return b->freq - a->freq;
    return a->doc_id - b->doc_id;
}

void rank_results_by_freq(DocResult *results, int count) {
    if (!results || count <= 1) return;
    qsort(results, (size_t)count, sizeof(DocResult), cmp_desc_freq);
}
