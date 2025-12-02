// indexer.c
// Robust, POSIX-friendly inverted index implementation for the mini search engine.
//
// Features / fixes compared to earlier version:
// - Avoids using dirent->d_type (unreliable on some macOS filesystems) by using stat()
// - Checks return values of malloc/realloc and reports errors
// - Uses PATH_MAX for safe path buffers
// - Clear memory-management and safer handling of empty directories
// - Same public API as indexer.h

#define _POSIX_C_SOURCE 200809L
#include "indexer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <limits.h>
#include <errno.h>

// ---------- Configuration ----------
#define HASH_SIZE 10007    // table size (prime-ish)
#define MAX_TOKEN_LEN 256

// ---------- Internal data structures ----------
typedef struct Posting {
    int doc_id;
    int freq;
    struct Posting *next;
} Posting;

typedef struct IndexEntry {
    char *word;                // malloc'ed string
    Posting *postings;         // linked list of postings
    struct IndexEntry *next;   // for bucket chaining
} IndexEntry;

typedef struct {
    char **filenames; // array of malloc'ed strings (full paths)
    int n_docs;
} DocStore;

// Global index structures
static IndexEntry *hashtable[HASH_SIZE];
static DocStore docstore = { NULL, 0 };

// ---------- Utilities ----------
static unsigned long hash_str(const char *s) {
    // djb2 hash
    unsigned long h = 5381;
    unsigned char c;
    while ((c = (unsigned char)*s++)) {
        h = ((h << 5) + h) + c;
    }
    return h % HASH_SIZE;
}

static char *strdup_safe(const char *s) {
    if (!s) return NULL;
    char *d = malloc(strlen(s) + 1);
    if (!d) return NULL;
    strcpy(d, s);
    return d;
}

// ---------- Tokenization ----------
static void normalize_and_tokenize(const char *text,
        void (*emit_token)(const char*, void*), void *ctx)
{
    if (!text) return;
    size_t n = strlen(text);
    char *buf = malloc(n + 1);
    if (!buf) return;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = text[i];
        if (isalnum(c)) buf[i] = (char)tolower(c);
        else buf[i] = ' ';
    }
    buf[n] = '\0';

    char *saveptr = NULL;
    char *tok = strtok_r(buf, " \t\r\n", &saveptr);
    while (tok) {
        if (tok[0] != '\0') emit_token(tok, ctx);
        tok = strtok_r(NULL, " \t\r\n", &saveptr);
    }
    free(buf);
}

// ---------- Index operations ----------
static IndexEntry *find_index_entry(const char *word) {
    unsigned long h = hash_str(word);
    for (IndexEntry *e = hashtable[h]; e; e = e->next) {
        if (strcmp(e->word, word) == 0) return e;
    }
    return NULL;
}

static IndexEntry *create_index_entry(const char *word) {
    unsigned long h = hash_str(word);
    IndexEntry *e = malloc(sizeof(IndexEntry));
    if (!e) return NULL;
    e->word = strdup_safe(word);
    if (!e->word) { free(e); return NULL; }
    e->postings = NULL;
    // insert at bucket head
    e->next = hashtable[h];
    hashtable[h] = e;
    return e;
}

static void posting_add_or_inc(IndexEntry *e, int doc_id) {
    Posting *p = e->postings;
    while (p) {
        if (p->doc_id == doc_id) { p->freq += 1; return; }
        p = p->next;
    }
    // create new posting (insert at head)
    Posting *np = malloc(sizeof(Posting));
    if (!np) return; // allocation failure -> skip (best-effort)
    np->doc_id = doc_id;
    np->freq = 1;
    np->next = e->postings;
    e->postings = np;
}

// ---------- Emit callback for tokenization ----------
typedef struct {
    int current_doc_id;
} EmitCtx;

static void emit_token_for_doc(const char *tok, void *vctx) {
    EmitCtx *ctx = (EmitCtx*)vctx;
    int doc_id = ctx->current_doc_id;
    IndexEntry *entry = find_index_entry(tok);
    if (!entry) entry = create_index_entry(tok);
    if (entry) posting_add_or_inc(entry, doc_id);
}

// ---------- Read entire file into buffer ----------
static char *read_file_into_buffer(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    rewind(f);
    char *buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t r = fread(buf, 1, (size_t)sz, f);
    buf[r] = '\0';
    fclose(f);
    return buf;
}

// ---------- Free index ----------
static void free_index_entries(void) {
    for (int i = 0; i < HASH_SIZE; ++i) {
        IndexEntry *e = hashtable[i];
        while (e) {
            IndexEntry *next_e = e->next;
            free(e->word);
            Posting *p = e->postings;
            while (p) {
                Posting *pn = p->next;
                free(p);
                p = pn;
            }
            free(e);
            e = next_e;
        }
        hashtable[i] = NULL;
    }
}

// ---------- Public API implementation ----------
int indexer_init(void) {
    memset(hashtable, 0, sizeof(hashtable));
    docstore.filenames = NULL;
    docstore.n_docs = 0;
    return 0;
}

void indexer_destroy(void) {
    free_index_entries();
    if (docstore.filenames) {
        for (int i = 0; i < docstore.n_docs; ++i) free(docstore.filenames[i]);
        free(docstore.filenames);
        docstore.filenames = NULL;
        docstore.n_docs = 0;
    }
}

int indexer_build(const char *dirpath) {
    // clear previous index and docstore first
    free_index_entries();
    if (docstore.filenames) {
        for (int i = 0; i < docstore.n_docs; ++i) free(docstore.filenames[i]);
        free(docstore.filenames);
        docstore.filenames = NULL;
        docstore.n_docs = 0;
    }

    if (!dirpath) dirpath = ".";

    DIR *d = opendir(dirpath);
    if (!d) {
        // report error to caller
        fprintf(stderr, "indexer_build: opendir('%s') failed: %s\n", dirpath, strerror(errno));
        return -1;
    }

    struct dirent *ent;
    int cap = 16;
    char **names = malloc(sizeof(char*) * cap);
    if (!names) { closedir(d); return -1; }
    int n = 0;

    // collect .txt files (use stat to ensure not directories)
    while ((ent = readdir(d)) != NULL) {
        const char *name = ent->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;

        // build full path
        char fullpath[PATH_MAX];
        if ((size_t)snprintf(fullpath, sizeof(fullpath), "%s/%s", dirpath, name) >= sizeof(fullpath)) {
            // path too long; skip
            continue;
        }

        struct stat st;
        if (stat(fullpath, &st) != 0) continue; // can't stat; skip
        if (S_ISDIR(st.st_mode)) continue;     // skip directories

        size_t L = strlen(name);
        if (L > 4 && strcmp(name + L - 4, ".txt") == 0) {
            if (n >= cap) {
                int newcap = cap * 2;
                char **tmp = realloc(names, sizeof(char*) * newcap);
                if (!tmp) {
                    // allocation failure: cleanup and return
                    for (int i = 0; i < n; ++i) free(names[i]);
                    free(names);
                    closedir(d);
                    return -1;
                }
                names = tmp;
                cap = newcap;
            }
            // save a malloc'ed copy of fullpath
            char *dup = strdup_safe(fullpath);
            if (!dup) {
                // allocation failure: cleanup
                for (int i = 0; i < n; ++i) free(names[i]);
                free(names);
                closedir(d);
                return -1;
            }
            names[n++] = dup;
        }
    }
    closedir(d);

    if (n == 0) {
        // no files found: not an error, but leave index empty
        free(names);
        docstore.filenames = NULL;
        docstore.n_docs = 0;
        return 0;
    }

    // move names into docstore
    docstore.filenames = malloc(sizeof(char*) * n);
    if (!docstore.filenames) {
        for (int i = 0; i < n; ++i) free(names[i]);
        free(names);
        return -1;
    }
    for (int i = 0; i < n; ++i) docstore.filenames[i] = names[i];
    docstore.n_docs = n;
    free(names);

    // read each file, tokenize, and add to index
    for (int i = 0; i < docstore.n_docs; ++i) {
        char *buf = read_file_into_buffer(docstore.filenames[i]);
        if (!buf) {
            // warn but continue indexing other files
            fprintf(stderr, "indexer_build: warning: failed to read %s\n", docstore.filenames[i]);
            continue;
        }
        EmitCtx ctx = { .current_doc_id = i };
        normalize_and_tokenize(buf, emit_token_for_doc, &ctx);
        free(buf);
    }

    return 0;
}

int indexer_search(const char *word, DocResult **results_out) {
    if (!word || !results_out) return -1;
    *results_out = NULL;

    // sanitize token: lowercase and take alnum prefix
    char token[MAX_TOKEN_LEN];
    size_t len = strlen(word);
    if (len >= sizeof(token)) len = sizeof(token) - 1;
    size_t j = 0;
    for (size_t i = 0; i < len && j + 1 < sizeof(token); ++i) {
        unsigned char c = (unsigned char)word[i];
        if (isalnum(c)) token[j++] = (char)tolower(c);
        else break;
    }
    token[j] = '\0';
    if (token[0] == '\0') return 0;

    IndexEntry *entry = find_index_entry(token);
    if (!entry) return 0;

    // count postings
    int count = 0;
    Posting *p = entry->postings;
    while (p) { ++count; p = p->next; }

    if (count == 0) return 0;

    DocResult *arr = malloc(sizeof(DocResult) * count);
    if (!arr) return -1;

    int idx = 0;
    p = entry->postings;
    while (p) {
        arr[idx].doc_id = p->doc_id;
        arr[idx].freq = p->freq;
        arr[idx].filename = docstore.filenames[p->doc_id]; // pointer into docstore
        ++idx;
        p = p->next;
    }

    *results_out = arr;
    return count;
}

void indexer_free_results(DocResult *results) {
    if (results) free(results);
}
