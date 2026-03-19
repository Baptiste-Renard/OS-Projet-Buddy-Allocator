#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "binary_buddy.h"

#include <assert.h> 
#include <stddef.h>
#include <stdlib.h>

#define LEFT(x) (2 * (x) + 1)
#define RIGHT(x) (2 * ((x) + 1))
#define PARENT(x) (((x) - 1) / 2)   // be carefull not to use it on the root.
#define IS_ROOT(x) ((x) == 0)
#define ROOT 0

/*
* Initalize the structures needed for the buddy allocator.
* Returns 0 on success, -1 on failure.
*/
static int init_structures(const void* memory_base, size_t size);

static void free_structures();

/**
 * @brief Merges node with his buddy if possible, and recursively up the tree.
 * @note node must be FREE but not on the stack as it might not need if merged.
 */
static void attempt_merge(size_t node);

static void *allocate(size_t node);

static void free_node(size_t node);

/**
 * @brief Finds the index of a.free_arr for a memory address.
 */
size_t to_index(void *ptr);

//static size_t size_of_node(size_t node);

// ------------------- START PROTECTED CODE -------------------

Allocator a;

void* init_buddy(size_t size){
    void* memory_base = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (memory_base == MAP_FAILED) {
        perror("mmap");
        return NULL;
    }
    
    if (init_structures(memory_base, size) != 0) { 
        munmap(memory_base, size);
        return NULL;
    }
    
    return memory_base;
}

int free_buddy() {
    free_structures();
    return munmap((void*)a.base, a.total_size);
}

size_t get_used_space(){
    return a.used_space;
}

// ------------------- END PROTECTED CODE -------------------

void* balloc(size_t size) {
    // what is the ideal depth for this size?
    size_t depth = 0;
    size_t nodeSize = MAX_ALLOC_SIZE;
    while(nodeSize / 2 >= size){
        depth++;
        nodeSize /= 2;
    }
    if(a.stacks[depth].length > 0){
        // we have a free node
        size_t node = a.stacks[depth].nodes[--(a.stacks[depth].length)];
        if(a.tree[node].state != FREE)
            fprintf(stderr, "new_balloc unexpected\n");
        allocate(node);
        return (char *) a.base + a.tree[node].offset;
    }
    // so let's find a free node higher in the tree.
    if(depth == 0)
        return NULL;    // we can't :(

    size_t depthSearch;
    for(depthSearch = depth - 1; a.stacks[depthSearch].length == 0; depthSearch--)
        ;
    // so we have found a depth higher which has a free node.
    size_t node = a.stacks[depthSearch].nodes[--(a.stacks[depthSearch].length)];    // pop this node
    // we have to split it and maybe its sons
    size_t currentNode = node;
    size_t down = depthSearch;
    while(down != depth){
        a.tree[currentNode].state = SPLIT;
        free_node(RIGHT(currentNode));
        currentNode = LEFT(currentNode);
    }
    // so current Node is the optimal size, we make it allocated
    return allocate(currentNode);
}

void bfree(void* ptr) {
    size_t node = a.free_arr[to_index(ptr)];
    free_node(node);
}

static int init_structures(const void* memory_base, size_t size){
    a.base = memory_base;
    a.total_size = size;
    a.used_space = 0;
    a.tree[ROOT].state = FREE;  // root is free

    // let's fill the tree.
    size_t current = ROOT;
    size_t currentSize = size;
    size_t depthLength = 1;     // number of nodes in this depth
    size_t currentDepth = 0;
    while(currentDepth < TREE_DEPTH){
        size_t i;
        for(i = 0; i < depthLength; i++){
            a.tree[current].size = currentSize;
            a.tree[current].offset = i * currentSize;
            a.tree[current].depth = currentDepth;
            // the state should not be regarder since they are not the son of a split node.
            current++;
        }
        depthLength *= 2;
        currentSize /= 2;
        currentDepth++;
    }

    // Fill the stacks
    size_t i;
    size_t *temp;
    size_t num_nodes = 1;
    for(i = 0; i < TREE_DEPTH; i++){
        temp = malloc(num_nodes * sizeof(size_t));
        if(temp == NULL){
            size_t j;
            for(j = 0; j < i; j++)
                free(a.stacks[j].nodes);
            fprintf(stderr, "can't fill stacks\n");
            return -1;
        }
        a.stacks[i].nodes = temp;
        a.stacks[i].size = num_nodes;
        a.stacks[i].length = 0;
        num_nodes *= 2;
    }
    a.stacks[0].length = 1;

    return 0;   
}

static void free_structures() {
    size_t i;
    for(i = 0; i < TREE_DEPTH; i++)
        free(a.stacks[i].nodes);
}

static void attempt_merge(size_t node){
    size_t current = node;
    size_t currentDepth = a.tree[node].depth;
    while(!IS_ROOT(current)){
        // so here current is FREE but not in the stack which is weird, so if we can't merge, we have to put it in the stack.
        if(a.tree[current].state != FREE)
            return;
        size_t buddy;
        if(current & 1UL)
            buddy = current + 1;
        else
            buddy = current - 1;
        if(a.tree[buddy].state != FREE){
            // so here we cannot merge, but `node` is not on the stack and has to be pushed
            a.stacks[currentDepth].nodes[a.stacks[currentDepth].length++] = current;
            return;
        }
        // we need to pop node and his buddy of of the stack right?
        size_t parent = PARENT(current);
        a.tree[parent].state = FREE;
        current = parent;
        currentDepth--;
    }
    return;
}

size_t to_index(void *ptr){
    ptrdiff_t delta = ((char *) ptr - (char *) a.base);
    size_t offset = delta / MIN_ALLOC_SIZE;
    return offset;
}

static void *allocate(size_t node){ 
    assert(a.tree[node].state == FREE);
    a.tree[node].state = ALLOCATED;
    a.used_space += a.tree[node].size;
    void *address = (char *) a.base + a.tree[node].offset;
    a.free_arr[to_index(address)] = node;
    return address;
}

static void free_node(size_t node){
    a.used_space -= a.tree[node].size;
    a.tree[node].state = FREE;
    attempt_merge(node);    // attempt merge will manage the stack itself, because it depends if node is merged or not
    return;
}