#pragma once
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>

enum Color {BLACK, RED, COLOR_ERROR};
enum Side {RIGHT, LEFT, SIDE_ERROR};

typedef struct rb_tree rb_tree;
typedef struct rb_tree {
    size_t size;
    size_t past_size;
    bool is_used;

    enum Color color;

    rb_tree *parent;
    rb_tree *left;
    rb_tree *right;
} rb_tree;

rb_tree *_find(size_t value);
rb_tree *find(size_t value);
void insert(void *chunk_start, size_t value, size_t past_size);
void delete(rb_tree *z);