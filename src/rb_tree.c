#include "rb_tree.h"
#define is_NIL(a) (a == NULL)
#define is_root(a) (!is_NIL(a) && a->parent == NULL)

static rb_tree *root = NULL;

enum Color get_sibling_color(rb_tree *node) {
    if (node->parent->left == node) {
        if (node->parent->right == NULL) return BLACK;
        return node->parent->right->color;
    } 
    
    if (node->parent->left == NULL) return BLACK;
    return node->parent->left->color;
}

void recolor_sibling(rb_tree *parent, enum Color color) {
    if (is_root(parent)) return;
    if (parent->parent->left == parent)
        parent->parent->right->color = color;
    else
        parent->parent->left->color = color;
}

enum Side get_side_of(rb_tree *node, rb_tree *parent) {
    if (is_root(node)) return SIDE_ERROR;

    if (parent->right == node) return RIGHT;
    return LEFT;
}

enum Color get_color_of(rb_tree *node) {
    if (is_NIL(node)) return BLACK;

    return node->color;
}

void transplant(rb_tree *first, rb_tree *second) {
    if (is_root(first)) root = second;
    else if (first->parent->left == first) first->parent->left = second;
    else first->parent->right = second;

    if (is_NIL(second)) return;
    second->parent = first->parent;
}

rb_tree *minimum_node_from(rb_tree *node) {
    rb_tree *min = node;

    while (!is_NIL(min->left)) {
        min = min->left;
    }

    return min;
}

rb_tree *_find(size_t value) {
    /*It returns the parent of the NIL where a value should be placed*/
    if (root == NULL) return NULL;

    rb_tree *current = root;
    rb_tree *parent = root;

    while (!is_NIL(current)) {
        parent = current;
        if (current->size > value)
            current = current->left;
        else
            current = current->right;
    }

    return parent;
}

rb_tree *find(size_t value) {
    rb_tree *cur = root, *best = NULL;
    while (cur) {
        if (cur->size >= value) {
            best = cur;
            if (cur->size == value) break;
            cur = cur->left;
        } else {
            cur = cur->right;
        }
    }
    return best;
}

void left_rotation(rb_tree *x) {
    rb_tree *y = x->right;
    x->right = y->left;

    if (!is_NIL(y->left))
        y->left->parent = x;

    y->parent = x->parent;

    if (is_root(x)) 
        root = y;
    else if (x == x->parent->left) 
        x->parent->left = y;
    else 
        x->parent->right = y;
    
    y->left = x;
    x->parent = y;
}

void right_rotation(rb_tree *y) {
    rb_tree *x = y->left;
    y->left = x->right;

    if (!is_NIL(x->right))
        x->right->parent = y;
    
    x->parent = y->parent;

    if (is_root(y))
        root = x;
    else if (y == y->parent->right) 
        y->parent->right = x;
    else 
        y->parent->left = x;
    
    x->right = y;
    y->parent = x;
}

void insert(void *chunk_start, size_t value, size_t past_size) {
    rb_tree *node = (rb_tree *) chunk_start;

    node->size = value;
    node->past_size = past_size;
    node->is_used = false;

    node->color = RED;

    node->parent = NULL;
    node->left = NULL;
    node->right = NULL;

    if (root == NULL) {
        node->color = BLACK;
        root = node;
        return;
    }

    rb_tree *parent = _find(value);
    node->parent = parent;

    if (parent->size > node->size) 
        parent->left = node;
    else 
        parent->right = node;

    if (parent->color == BLACK) return;

    while (!is_root(parent) && parent->color == RED) {
        enum Color uncle_color = get_sibling_color(parent);

        // Red unlce is the same for each side, so we handle it here, and black uncle is
        // handled in the switch-case
        if (uncle_color == RED) {
            parent->color = BLACK;
            recolor_sibling(parent, BLACK);
            parent->parent->color = RED;
    
            node = parent->parent;
            if (!is_root(node)) parent = node->parent;
            continue;
        } 

        enum Side parent_side = get_side_of(parent, parent->parent);
        enum Side node_side = get_side_of(node, parent);
        if (node_side == SIDE_ERROR) goto ERROR;

        switch (parent_side)
        {
        case LEFT:
            if (node_side == RIGHT) {
                left_rotation(parent);

                node = parent;
                parent = parent->parent;
            }
            
            parent->color = BLACK;
            parent->parent->color = RED;
            right_rotation(parent->parent);
            break;
        
        case RIGHT:
            if (node_side == LEFT) {
                right_rotation(parent);

                node = parent;
                parent = parent->parent;
            }
            
            parent->color = BLACK;
            parent->parent->color = RED;
            left_rotation(parent->parent);
            break;

        case SIDE_ERROR: goto ERROR;
        
        default: goto ERROR;  
        }
    }

    root->color = BLACK;
    return;

    ERROR:
    printf("Error occured, node: (%p, %zu), parent: (%p, %zu)\n", node, node->size, parent, parent->size);
}


void delete(rb_tree *z) {
    if (z == NULL) {
        printf("Invalid node was passed to delete\n");
        return;
    }

    rb_tree *y = z;
    enum Color y_original_color = y->color;
    rb_tree *x, *x_parent;

    if (z->left == NULL) {
        x = z->right;
        x_parent = z->parent;
        transplant(z, z->right);
    } else if (z->right == NULL) {
        x = z->left;
        x_parent = z->parent;
        transplant(z, z->left);
    } else {
        y = z->right;
        while (y->left != NULL)
            y = y->left;

        y_original_color = y->color;
        x = y->right;

        if (y->parent == z) {
            x_parent = y;
        } else {
            x_parent = y->parent;
            transplant(y, y->right);
            y->right = z->right;
            y->right->parent = y;
        }

        transplant(z, y);
        y->left = z->left;
        y->left->parent = y;
        y->color = z->color;
    }

    if (y_original_color == RED) return;

    while (x != root && get_color_of(x) == BLACK) {
        if (x == x_parent->left) {
            rb_tree *w = x_parent->right;

            if (w->color == RED) {
                w->color = BLACK;
                x_parent->color = RED;
                left_rotation(x_parent);
                w = x_parent->right;
            }

            if (get_color_of(w->left) == BLACK &&
                get_color_of(w->right) == BLACK) {
                w->color = RED;
                x = x_parent;
                x_parent = x->parent;
            } else {
                if (get_color_of(w->right) == BLACK) {
                    w->left->color = BLACK;
                    w->color = RED;
                    right_rotation(w);
                    w = x_parent->right;
                }
                w->color = x_parent->color;
                x_parent->color = BLACK;
                w->right->color = BLACK;
                left_rotation(x_parent);
                x = root;
                break;
            }
        } else {
            rb_tree *w = x_parent->left;

            if (w->color == RED) {
                w->color = BLACK;
                x_parent->color = RED;
                right_rotation(x_parent);
                w = x_parent->left;
            }

            if (get_color_of(w->left) == BLACK &&
                get_color_of(w->right) == BLACK) {
                w->color = RED;
                x = x_parent;
                x_parent = x->parent;
            } else {
                if (get_color_of(w->left) == BLACK) {
                    w->right->color = BLACK;
                    w->color = RED;
                    left_rotation(w);
                    w = x_parent->left;
                }
                w->color = x_parent->color;
                x_parent->color = BLACK;
                w->left->color = BLACK;
                right_rotation(x_parent);
                x = root;
                break;
            }
        }
    }

    if (x != NULL) x->color = BLACK;
}
