#include "elloc.h"

metadata mtda = {
    .total_number_of_chunks = 0,
    .total_size = 0,
    .first_chunk = NULL,
    .last_chunk = NULL,
    .heap_start = NULL,
    .heap_end = NULL,
};

static pthread_mutex_t elloc_lock = PTHREAD_MUTEX_INITIALIZER;

static char *elloc_unlocked(long long given_size) { return _elloc(given_size); }
static int efree_unlocked(char *location) { return _efree(location); }

char *elloc(long long given_size) {
    pthread_mutex_lock(&elloc_lock);
    char *p = elloc_unlocked(given_size);
    pthread_mutex_unlock(&elloc_lock);
    return p;
}

int efree(char *location) {
    pthread_mutex_lock(&elloc_lock);
    int r = efree_unlocked(location);
    pthread_mutex_unlock(&elloc_lock);
    return r;
}

char *_elloc(long long int given_size) {
    if (given_size <= 0)
        return NULL;

    size_t size = (size_t)given_size;

    if (size < 16)
        size = 16;

    size_t alignment = alignof(max_align_t);

    size = ((size + alignment - 1) / alignment) * alignment;

    if (size > INT_MAX - CHUNK_SIZE)
        return NULL;

    if (mtda.total_size > INT_MAX - size - CHUNK_SIZE)
        return NULL;

    if (mtda.heap_start == NULL) {
        char *brk = sbrk(0);

        if (brk == (void *)-1)
            return NULL;

        size_t offset =
            (alignment -
             ((uintptr_t)brk + CHUNK_SIZE) % alignment)
            % alignment;

        if (offset != 0) {
            if (sbrk(offset) == (void *)-1)
                return NULL;
        }

        mtda.heap_start = sbrk(0);

        if (sbrk(size + CHUNK_SIZE) == (void *)-1)
            return NULL;

        mtda.total_size =
            size + CHUNK_SIZE + offset;

        mtda.total_number_of_chunks = 1;

        mtda.heap_end = sbrk(0);

        rb_tree *chunk =
            (rb_tree *)mtda.heap_start;

        insert(chunk, size, 0);
    
        mtda.first_chunk = chunk;
        mtda.last_chunk = chunk;
    }

    while (1) {
        rb_tree *chunk = find(size);

        if (chunk != NULL) {
            delete(chunk);
            split_chunk(chunk, size);
            chunk->is_used = true;

            return (char *)chunk + CHUNK_SIZE;
        }

        if (!extend_heap(size)) return NULL;
    }
}

int _efree(char *location) {
    /*
     * 0 = success
     * 1 = invalid pointer
     * 2 = already freed
     */

    if (location == NULL)
        return 1;

    char *chunk_address =
        location - CHUNK_SIZE;

    if (chunk_address < (char *)mtda.heap_start ||
        chunk_address >= (char *)mtda.heap_end)
        return 1;

    rb_tree *chunk =
        (rb_tree *)chunk_address;

    if (!chunk->is_used)
        return 2;

    chunk->is_used = false;

    insert(chunk, chunk->size, chunk->past_size);
    mtda.total_number_of_chunks += merge_chunk(chunk);

    return 0;
}


rb_tree *get_next_chunk(rb_tree *chunk) {
    char *next_chunk_address =
        (char *)chunk +
        chunk->size +
        CHUNK_SIZE;

    if (next_chunk_address >=
        (char *)mtda.heap_end)
        return NULL;

    return (rb_tree *)next_chunk_address;
}


rb_tree *get_past_chunk(rb_tree *chunk) {
    if (chunk->past_size == 0)
        return NULL;

    char *past_chunk_address =
        (char *)chunk -
        chunk->past_size -
        CHUNK_SIZE;

    if (past_chunk_address <
        (char *)mtda.heap_start)
        return NULL;

    return (rb_tree *)past_chunk_address;
}


int extend_heap(size_t needed) {
    /*
     * Don't call before heap initialization.
     */

    size_t grow = mtda.total_size;

    if (grow < needed + CHUNK_SIZE) grow = needed + CHUNK_SIZE;
    if (mtda.total_size > INT_MAX - grow) return 0;

    char *old = sbrk(grow);
    if (old == (void *)-1 || old != (char *)mtda.heap_end) return 0;

    rb_tree *new_chunk = (rb_tree *)old;
    size_t past_size = mtda.last_chunk ? mtda.last_chunk->size : 0;

    insert(new_chunk, grow - CHUNK_SIZE, past_size);

    mtda.last_chunk = new_chunk;
    mtda.total_number_of_chunks++;
    mtda.heap_end = sbrk(0);

    mtda.total_size = (char *)mtda.heap_end - (char *)mtda.heap_start;
    mtda.total_number_of_chunks += merge_chunk(new_chunk);

    return 1;
}


int merge_chunk(rb_tree *a) {
    /*
     * -2 = two merges
     * -1 = one merge
     *  0 = no merge
     */

    if (a == NULL || a->is_used)
        return 0;

    int merge_stats = 0;

    rb_tree *b = get_next_chunk(a);

    if (b != NULL && !b->is_used) {
        delete(a);
        delete(b);

        a->size +=
            b->size +
            CHUNK_SIZE;

        rb_tree *c = get_next_chunk(a);

        if (c != NULL)
            c->past_size = a->size;

        if (mtda.last_chunk == b)
            mtda.last_chunk = a;

        insert(a, a->size, a->past_size);

        merge_stats--;
    }

    rb_tree *d = get_past_chunk(a);

    if (d == NULL || d->is_used)
        return merge_stats;

    return merge_chunk(d) + merge_stats;
}


void split_chunk(rb_tree *chunk, size_t size) {
    if (chunk == NULL)
        return;

    if (chunk->size == size)
        return;

    if (chunk->size - size <= CHUNK_SIZE)
        return;

    size_t old_size = chunk->size;

    rb_tree *new_chunk =
        (rb_tree *)(
            (char *)chunk +
            size +
            CHUNK_SIZE
        );

    size_t new_size =
        old_size - size - CHUNK_SIZE;

    chunk->size = size;
    insert(new_chunk, new_size, chunk->size);

    rb_tree *next_chunk = get_next_chunk(new_chunk);

    if (next_chunk != NULL)
        next_chunk->past_size = new_chunk->size;

    mtda.total_number_of_chunks++;

    if (mtda.last_chunk == chunk)
        mtda.last_chunk = new_chunk;
}

size_t get_chunk_size(rb_tree *chunk) {
    rb_tree *next_chunk =
        get_next_chunk(chunk);

    if (next_chunk != NULL) {

        return (size_t)(
            (char *)next_chunk -
            (char *)chunk -
            CHUNK_SIZE
        );
    }

    return (size_t)(
        (char *)mtda.heap_end -
        (char *)chunk -
        CHUNK_SIZE
    );
}