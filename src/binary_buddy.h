#ifndef BINARY_BUDDY_H
#define BINARY_BUDDY_H

typedef enum{
    FREE,
    ALLOCATED,
    SPLIT
}Node_state;

typedef struct node_t{
    Node_state state;
    size_t size;
    size_t user_size;
    const void *base;
    struct node_t *parent;
    struct node_t *left;
    struct node_t *right;
}Node;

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
    Node *root;
// Add some fields here

} Allocator; // Cannot modify the name of this struct, but you can add fields to it

#endif // BINARY_BUDDY_H
