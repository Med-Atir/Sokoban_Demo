#ifndef SOKOBAN_CORE_STACK_H
#define SOKOBAN_CORE_STACK_H

#include <stdbool.h>
#include "core/grid.h"

typedef struct MvtCellule {
    Directions dir;
    bool pushed_box;
    struct MvtCellule *next;
} MvtCellule;

typedef struct {
    MvtCellule *top;
    int count;
} MvtPile;

/**
 * Initialize an empty move stack.
 */
void stack_init(MvtPile *pile);

/**
 * Free all nodes in the stack and reset count to 0.
 */
void stack_clear(MvtPile *pile);

/**
 * Push a move onto the top of the stack.
 */
bool stack_push(MvtPile *pile, Directions dir, bool pushed_box);

/**
 * Pop the top move from the stack.
 */
bool stack_pop(MvtPile *pile, Directions *out_dir, bool *out_pushed);

/**
 * Inspect the top move without removing it.
 */
bool stack_peek(const MvtPile *pile, Directions *out_dir, bool *out_pushed);

/**
 * Check if the stack is empty.
 */
bool stack_is_empty(const MvtPile *pile);

/**
 * Return number of moves currently stored in the stack.
 */
int stack_size(const MvtPile *pile);

/**
 * Export stack history in chronological order (bottom -> top) as a
 * newly allocated string of 'U', 'D', 'L', 'R' characters.
 * Caller must free() the returned string.
 */
char *stack_to_string(const MvtPile *pile);

#endif /* SOKOBAN_CORE_STACK_H */
