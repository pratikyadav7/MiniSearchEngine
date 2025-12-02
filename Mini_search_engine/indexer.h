// indexer.h
#ifndef INDEXER_H
#define INDEXER_H

// A search result for a document
typedef struct {
    int doc_id;       // internal document id (0..N-1)
    char *filename;   // pointer to stored filename (do NOT free this pointer)
    int freq;         // frequency of the term in that document
} DocResult;

// API
// initialize internal structures; return 0 on success
int indexer_init(void);

// build the index from all .txt files in directory `dirpath`
// returns 0 on success
int indexer_build(const char *dirpath);

// search for single token `word`. On success, returns number of results (>0).
// Allocates *results array (caller must free via indexer_free_results).
// If no documents found, returns 0 and *results = NULL.
int indexer_search(const char *word, DocResult **results_out);

// free results returned by indexer_search
void indexer_free_results(DocResult *results);

// free/destroy indexer internal memory
void indexer_destroy(void);

#endif // INDEXER_H
