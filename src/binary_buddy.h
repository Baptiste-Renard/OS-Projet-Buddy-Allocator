#ifndef BINARY_BUDDY_H
#define BINARY_BUDDY_H

#include <stdint.h>

#define TREE_DEPTH ((MAX_ALLOC_SIZE_BITS - MIN_ALLOC_SIZE_BITS) + 1)
#define NUM_NODES ((1UL << TREE_DEPTH) - 1)
#define NUM_ADDRESSES ((1UL << (TREE_DEPTH - 1)))

typedef enum{
    FREE,
    ALLOCATED,
    SPLIT
}State;

typedef struct{
    uint8_t state;
    size_t size;
    size_t offset;
    uint32_t stack_index;   // Where is it in the stack (only if it is free)
    uint8_t depth;
    /* A node's size, offset and depth are direct consequences of it's index.
     * We could reduce the amount of memory reads. Decreasing each node's size
     * this would improve the locality principle. But can we calculate those
     * values rapidly?
     */
}Node;

// Stacks of max size
typedef struct{
    uint32_t size;  // size of the stack.
    uint32_t *nodes;  // array of the nodes (elements of the stack)
    uint32_t length;    // current length of the stack.
}Stack;

// ------------------- START PROTECTED CODE -------------------
#include <stddef.h>
#include "buddy_size.h"

/*
* Initialize the buddy allocator with a memory region of given size.
* Returns a pointer to the base of the memory region on success, NULL on failure.
*/
void* init_buddy(size_t size);

/*
* Release the memory region used by the buddy allocator.
* Returns 0 on success, -1 on failure.
*/
int free_buddy();

/*
* Allocate a memory chunk of given size.
* Returns a pointer to the allocated chunk, NULL on failure.
*/
void* balloc(size_t size);

/*
* Deallocate a previously allocated memory chunk.
*/
void bfree(void* ptr);

/*
* Get the total used space in bytes in the allocator.
*/
size_t get_used_space();

typedef struct {
    // The 3 fields below are protected
    const void* base; // Base address of the memory region
    size_t used_space; // Total used space in the allocator
    size_t total_size; // Total size of the memory region

// ------------------- END PROTECTED CODE -------------------
    // The tree is implemented as an array, similar to a heap.
    Node tree[NUM_NODES];
    /*
     * If a node is ALLOCATED, he is the only ALLOCATED node with this offset.
     * We can use this to rapidly find what is the ALLOCATED node for an offset.
     * Be careful this offset is not in bytes, it is the node's byte offset / MIN_ALLOC_SIZE.
     * It is easier to visualise this with a complete binary tree and look at the last depth.
     */
    uint32_t offset_to_node[NUM_ADDRESSES];
    // For each depth (each size), have a stack of FREE nodes.
    Stack stacks[TREE_DEPTH];
} Allocator; // Cannot modify the name of this struct, but you can add fields to it

#endif // BINARY_BUDDY_H
