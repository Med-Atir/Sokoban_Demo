#include "core/stack.h"

#include <stdlib.h>

void stack_init(MvtPile *pile) {
    if (!pile) {
        return;
    }
    pile->top = NULL;
    pile->count = 0;
}

void stack_clear(MvtPile *pile) {
    if (!pile) {
        return;
    }
    MvtCellule *cur = pile->top;
    while (cur) {
        MvtCellule *next = cur->next;
        free(cur);
        cur = next;
    }
    pile->top = NULL;
    pile->count = 0;
}

bool stack_push(MvtPile *pile, Directions dir, bool pushed_box) {
    if (!pile || dir == DIR_NONE) {
        return false;
    }
    MvtCellule *node = (MvtCellule *)malloc(sizeof(MvtCellule));
    if (!node) {
        return false;
    }
    node->dir = dir;
    node->pushed_box = pushed_box;
    node->next = pile->top;
    pile->top = node;
    pile->count++;
    return true;
}

bool stack_pop(MvtPile *pile, Directions *out_dir, bool *out_pushed) {
    if (!pile || !pile->top) {
        return false;
    }
    MvtCellule *node = pile->top;
    if (out_dir) {
        *out_dir = node->dir;
    }
    if (out_pushed) {
        *out_pushed = node->pushed_box;
    }
    pile->top = node->next;
    pile->count--;
    free(node);
    return true;
}

bool stack_peek(const MvtPile *pile, Directions *out_dir, bool *out_pushed) {
    if (!pile || !pile->top) {
        return false;
    }
    if (out_dir) {
        *out_dir = pile->top->dir;
    }
    if (out_pushed) {
        *out_pushed = pile->top->pushed_box;
    }
    return true;
}

bool stack_is_empty(const MvtPile *pile) {
    return !pile || pile->top == NULL;
}

int stack_size(const MvtPile *pile) {
    return pile ? pile->count : 0;
}

char *stack_to_string(const MvtPile *pile) {
    if (!pile || pile->count <= 0) {
        char *empty = (char *)malloc(1);
        if (empty) {
            empty[0] = '\0';
        }
        return empty;
    }

    int len = pile->count;
    char *str = (char *)malloc((size_t)len + 1);
    if (!str) {
        return NULL;
    }
    str[len] = '\0';

    /* Stack top is the most recent move, so fill backwards from len-1 to 0 */
    int idx = len - 1;
    const MvtCellule *cur = pile->top;
    while (cur && idx >= 0) {
        str[idx--] = dir_to_char(cur->dir);
        cur = cur->next;
    }
    return str;
}
