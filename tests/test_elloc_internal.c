#include <criterion/criterion.h>
#include "../src/elloc.h"

static void expect_free_chunk(rb_tree *chunk, rb_tree *left, rb_tree *right, rb_tree *parent, enum Color color) {
    cr_expect_eq(chunk->is_used, false);
    cr_expect_eq(chunk->left, left);
    cr_expect_eq(chunk->right, right);
    cr_expect_eq(chunk->parent, parent);
    cr_expect_eq(chunk->color, color);
}

static void expect_used_chunk(rb_tree *chunk, size_t min_size, size_t past_size) {
    cr_expect_eq(chunk->is_used, true);
    cr_expect_geq(chunk->size, min_size);
    cr_expect_eq(chunk->past_size, past_size);
}

static rb_tree *chunk_of(void *ptr) {
    return (rb_tree *) ((char *)ptr - sizeof(rb_tree));
}

static rb_tree *chunk_after(void *ptr) {
    rb_tree *chunk = chunk_of(ptr);

    return (rb_tree *) ((char *)chunk + chunk->size + sizeof(rb_tree));
}

Test(test_internal_elloc, test_chunk_one_allocation) {
    void *first = elloc(5);

    rb_tree *chunk = chunk_of(first);
    size_t size = chunk->size;

    expect_used_chunk(chunk, 5, 0);

    cr_expect_null(find(1));

    cr_assert_eq(efree(first), 0);

    expect_free_chunk(chunk, NULL, NULL, NULL, BLACK);

    cr_expect_eq(chunk->size, size);
    cr_expect_eq(find(1), chunk);
}

Test(test_internal_elloc, test_chunk_two_allocation) {
    void *first = elloc(10);
    void *second = elloc(10);

    rb_tree *first_chunk = chunk_of(first);
    rb_tree *second_chunk = chunk_of(second);

    size_t first_size = first_chunk->size;
    size_t second_size = second_chunk->size;

    expect_used_chunk(first_chunk, 10, 0);
    expect_used_chunk(second_chunk, 10, first_size);

    cr_expect_eq(chunk_after(first), second_chunk);

    cr_expect_null(find(1));

    cr_assert_eq(efree(first), 0);

    expect_free_chunk(first_chunk, NULL, NULL, NULL, BLACK);

    cr_expect_eq(first_chunk->size, first_size);


    cr_assert_eq(efree(second), 0);

    expect_free_chunk(first_chunk, NULL, NULL, NULL, BLACK);

    cr_expect_eq(first_chunk->size, first_size + second_size + sizeof(rb_tree));
    cr_expect_eq(find(1), first_chunk);
}

Test(test_internal_elloc, test_chunk_three_allocation) {
    void *first = elloc(10);
    void *second = elloc(8);
    void *third = elloc(12);

    rb_tree *first_chunk = chunk_of(first);
    rb_tree *second_chunk = chunk_of(second);
    rb_tree *third_chunk = chunk_of(third);
    rb_tree *fourth_chunk = chunk_after(third);

    size_t first_size = first_chunk->size;
    size_t second_size = second_chunk->size;
    size_t third_size = third_chunk->size;
    size_t fourth_size = fourth_chunk->size;

    expect_used_chunk(first_chunk, 10, 0);
    expect_used_chunk(second_chunk, 8, first_size);
    expect_used_chunk(third_chunk, 12, second_size);

    cr_expect_eq(chunk_after(first), second_chunk);
    cr_expect_eq(chunk_after(second), third_chunk);

    expect_free_chunk(fourth_chunk, NULL, NULL, NULL, BLACK);

    cr_expect_eq(fourth_chunk->past_size, third_size);
    cr_expect_eq(find(1), fourth_chunk);

    cr_assert_eq(efree(first), 0);

    expect_free_chunk(fourth_chunk, NULL, first_chunk, NULL, BLACK);
    expect_free_chunk(first_chunk, NULL, NULL, fourth_chunk, RED);

    cr_assert_eq(efree(second), 0);
    cr_expect_eq(first_chunk->size, first_size + second_size + sizeof(rb_tree));
    cr_expect_eq(third_chunk->past_size, first_chunk->size);

    expect_free_chunk(fourth_chunk, NULL, first_chunk, NULL, BLACK);
    expect_free_chunk(first_chunk, NULL, NULL, fourth_chunk, RED);

    cr_assert_eq(efree(third), 0);

    expect_free_chunk(first_chunk, NULL, NULL, NULL, BLACK);

    cr_expect_eq(first_chunk->size,
                 first_size + second_size + third_size + fourth_size + 3 * sizeof(rb_tree));
    cr_expect_eq(find(1), first_chunk);
}

Test(test_internal_elloc, test_chunk_four_allocation) {
    void *first = elloc(10);
    void *second = elloc(8);
    void *third = elloc(12);
    void *fourth = elloc(18);

    rb_tree *first_chunk = chunk_of(first);
    rb_tree *second_chunk = chunk_of(second);
    rb_tree *third_chunk = chunk_of(third);
    rb_tree *fourth_chunk = chunk_of(fourth);
    rb_tree *fifth_chunk = chunk_after(fourth);

    size_t first_size = first_chunk->size;
    size_t second_size = second_chunk->size;
    size_t third_size = third_chunk->size;
    size_t fourth_size = fourth_chunk->size;
    size_t fifth_size = fifth_chunk->size;

    expect_used_chunk(first_chunk, 10, 0);
    expect_used_chunk(second_chunk, 8, first_size);
    expect_used_chunk(third_chunk, 12, second_size);
    expect_used_chunk(fourth_chunk, 18, third_size);

    cr_expect_eq(chunk_after(first), second_chunk);
    cr_expect_eq(chunk_after(second), third_chunk);
    cr_expect_eq(chunk_after(third), fourth_chunk);

    expect_free_chunk(fifth_chunk, NULL, NULL, NULL, BLACK);

    cr_expect_eq(fifth_chunk->past_size, fourth_size);
    cr_expect_eq(find(1), fifth_chunk);

    cr_assert_eq(efree(first), 0);
    cr_assert_eq(efree(second), 0);
    cr_expect_eq(first_chunk->size, first_size + second_size + sizeof(rb_tree));
    cr_expect_eq(third_chunk->past_size, first_chunk->size);

    expect_free_chunk(fifth_chunk, first_chunk, NULL, NULL, BLACK);
    expect_free_chunk(first_chunk, NULL, NULL, fifth_chunk, RED);

    cr_assert_eq(efree(third), 0);
    cr_assert_eq(efree(fourth), 0);

    expect_free_chunk(first_chunk, NULL, NULL, NULL, BLACK);

    cr_expect_eq(first_chunk->size,
                 first_size + second_size + third_size + fourth_size + fifth_size + 4 * sizeof(rb_tree));
    cr_expect_eq(find(1), first_chunk);
}