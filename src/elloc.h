#pragma once
#include <stddef.h>
#include <stdbool.h>
#include <limits.h>
#include <unistd.h>
#include <stdalign.h>
#include <stdint.h>
#include <pthread.h>

#include "rb_tree.h"

#define CHUNK_SIZE sizeof(rb_tree)

typedef struct metadata {
    size_t total_number_of_chunks;
    size_t total_size;

    rb_tree *first_chunk;
    rb_tree *last_chunk;

    void *heap_start;
    void *heap_end;
} metadata;

extern metadata mtda;
extern rb_tree *root;

char *elloc(long long int given_size);
int efree(char *location);
char *_elloc(long long int given_size);
int _efree(char *location);
int extend_heap(size_t needed);
void split_chunk(rb_tree *chunk, size_t size);
int merge_chunk(rb_tree *chunk);
rb_tree *get_next_chunk(rb_tree *chunk);
rb_tree *get_past_chunk(rb_tree *chunk);
size_t get_chunk_size(rb_tree *chunk);
