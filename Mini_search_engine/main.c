// main.c
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "indexer.h"
#include "search.h"

#define DEFAULT_DOC_DIR "./docs"
#define PROMPT "search> "
#define MAX_TOKEN_LEN 256

// trim newline and leading/trailing spaces
static void trim_newline(char *s) {
    if (!s) return;
    size_t n = strlen(s);
    if (n == 0) return;
    if (s[n-1] == '\n') s[n-1] = '\0';
    // trim leading
    char *p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    // trim trailing
    n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n-1])) { s[n-1] = '\0'; n--; }
}

// sanitize token: keep alnum prefix, lowercase
static void sanitize_token(char *out, const char *in) {
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < MAX_TOKEN_LEN; ++i) {
        unsigned char c = in[i];
        if (isalnum(c)) out[j++] = (char)tolower(c);
        else break;
    }
    out[j] = '\0';
}


int main(int argc, char **argv) {
    const char *docdir = DEFAULT_DOC_DIR;
    if (argc >= 2) docdir = argv[1];

    printf("Mini Search Engine (minimal CLI)\n");
    printf("Index directory: %s\n", docdir);
    printf("Commands: <single-word> to search, :reindex to rebuild, :q or :quit to exit\n\n");

    if (indexer_init() != 0) {
        fprintf(stderr, "indexer_init failed\n");
        return EXIT_FAILURE;
    }
    if (indexer_build(docdir) != 0) {
        fprintf(stderr, "indexer_build failed on '%s'\n", docdir);
        // continue; maybe empty docs
    }

    char *line = NULL;
    size_t len = 0;
    ssize_t nread;

    while (1) {
        printf(PROMPT);
        fflush(stdout);
        nread = getline(&line, &len, stdin);
        if (nread == -1) {
            putchar('\n'); // handle ctrl-d
            break;
        }
        trim_newline(line);
        if (strlen(line) == 0) continue;

        if (strcmp(line, ":q") == 0 || strcmp(line, ":quit") == 0) break;
        if (strcmp(line, ":reindex") == 0) {
            printf("Rebuilding index from '%s' ...\n", docdir);
            if (indexer_build(docdir) != 0) {
                fprintf(stderr, "Reindex failed.\n");
            } else {
                printf("Reindex complete.\n");
            }
            continue;
        }

        char token[MAX_TOKEN_LEN];
        sanitize_token(token, line);
        if (token[0] == '\0') {
            printf("No valid token extracted (use letters/digits only).\n");
            continue;
        }

        DocResult *results = NULL;
        int count = indexer_search(token, &results);
        if (count < 0) {
            fprintf(stderr, "Search error\n");
            continue;
        }
        if (count == 0) {
            printf("No documents found for '%s'\n", token);
            continue;
        }

        // sort by frequency descending
        // new: use the search module
        rank_results_by_freq(results, count);


        printf("Found %d document(s) for '%s':\n", count, token);
        for (int i = 0; i < count; ++i) {
            printf("  %2d) %s   (freq=%d)\n", i + 1, results[i].filename, results[i].freq);
        }

        indexer_free_results(results);
    }

    free(line);
    indexer_destroy();
    printf("Goodbye.\n");
    return EXIT_SUCCESS;
}
