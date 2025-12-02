// search.h
#ifndef SEARCH_H
#define SEARCH_H

#include "indexer.h"

// Rank results by descending frequency (in-place).
// results: array returned by indexer_search
// count: number of entries in results
void rank_results_by_freq(DocResult *results, int count);

#endif // SEARCH_H
