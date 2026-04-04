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
static void merge_up(size_t node);

/**
 * @brief Moves a node to the allocated state.
 * @note allocate() also adds the node's size to a.used_space.
 * @note allocate() also records the node inside the offset_to_node[] array.
 * @param node The node to allocate.
 */
static void *allocate(size_t node);

/**
 * @brief Moves a node to the FREE state.
 * @note free_node() also substracts the node's size to a.used_space.
 * @note free_node() will try to merge node with his buddy if possible and recursively up the tree.
 * @param node the node.
 */
static void free_node(size_t node);

/**
 * @brief Finds the offset (in nodes, not bytes) of the node whose allocated address is ptr.
 */
size_t offset(void *ptr);

/**
 * @brief Find the optimal depth for a given size
 * @param size The size of the node we want to find the optimal depth
 * @return The optimal depth
 */
static inline size_t find_optimal_depth(size_t size);

/**
 * @brief push a node on the stack of the given depth
 * @param depth The depth to identify the stack
 * @param node The node to push on the stack
 */
static inline void stack_push(size_t depth, size_t node);

/**
 * @brief pop a node on the stack of the given depth
 * @param depth The depth to identify the stack
 * @return The node we popped out
 */
static inline size_t stack_pop(size_t depth);

/**
 * @brief remove a node on the stack of the given depth
 * @note handles the case where the node is at the middle of the stack
 * @param depth The depth to identify the stack
 * @param node The node to push on the stack
 */
static inline void stack_remove(size_t depth, size_t node);

/**
 * @brief split nodes until the ideal size of node
 * @param node The node to push on the stack
 * @param higherDepth The depth where we begin to split
 * @param optimalDepth The max depth that can store the size of the node
 * @return The optimal node
 */
static inline size_t split_until_ideal_size(size_t node, size_t higherDepth, size_t optimalDepth);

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
    if(size == 0 || size > a.total_size)
        return NULL;

    // What is the best fit for this size
    size_t optimalDepth = find_optimal_depth(size);

    if(a.stacks[optimalDepth].length > 0){
        // we can pop a free node of ideal size bingo
        return allocate(stack_pop(optimalDepth));
    }
    // Let's find a free node of sufficient size on higher stacks.
    if(optimalDepth == 0)
        return NULL;        // we can't...

    size_t higherDepth = optimalDepth - 1;
    while(a.stacks[higherDepth].length == 0){
        if(higherDepth == 0)
            return NULL;        // the tree doesn't have a node of sufficient size.
        higherDepth--;
    }

    // we have found a higher depth that has a free node.
    // let's pop one of the nodes
    size_t node = stack_pop(higherDepth);

    // To optimize used_space, let's split until we reach the ideal size.
    node = split_until_ideal_size(node, higherDepth, optimalDepth);
    // So we have successfully created a branch until optimal size
    return allocate(node);
}

void bfree(void* ptr) {
    assert((char *) ptr >= (char *) a.base && (char *) ptr < (char *) a.base + a.total_size);
    size_t node = a.offset_to_node[offset(ptr)];
    if(a.tree[node].state == ALLOCATED)
        free_node(node);
}

static void init_tree(size_t size){
    a.tree[ROOT].state = FREE;
    a.tree[ROOT].stack_index = 0;

    // let's fill the tree.
    size_t current = ROOT;
    size_t currentSize = size;
    size_t depthLength = 1;     // number of nodes in this depth
    size_t currentDepth = 0;
    while(current < NUM_NODES){
        size_t i;
        for(i = 0; i < depthLength; i++){
            a.tree[current].size = currentSize;
            a.tree[current].offset = i * currentSize;
            a.tree[current].depth = (uint8_t) currentDepth;
            // the state should not be regarder since they are not the son of a split node.
            current++;
        }
        depthLength *= 2;
        currentSize /= 2;
        currentDepth++;
    }
}

static int init_stacks(){
    // Fill the stacks
    a.stacks[0].length = 1;
    a.stacks[0].size = 1;
    a.stacks[0].nodes = malloc(1 * sizeof(size_t));
    if(a.stacks[0].nodes == NULL)
        return -1;
    a.stacks[0].nodes[0] = ROOT;
    size_t i;
    uint16_t *temp;
    size_t num_nodes;       // number of nodes in the current stack
    for(i = 1, num_nodes = 2; i < TREE_DEPTH; i++){
        // The size is (num_nodes / 2) because two buddies are never free at the same time
        temp = malloc((num_nodes / 2) * sizeof(uint16_t));
        if(temp == NULL){
            size_t j;
            for(j = 0; j < i; j++)
                free(a.stacks[j].nodes);
            return -1;
        }
        a.stacks[i].nodes = temp;
        a.stacks[i].size = (num_nodes / 2);
        a.stacks[i].length = 0;
        num_nodes *= 2;
    }
    return 0;
}

static int init_structures(const void* memory_base, size_t size){
    a.base = memory_base;
    a.total_size = size;
    a.used_space = 0;
    
    init_tree(size);
    return init_stacks();
}

static void free_structures() {
    size_t i;
    for(i = 0; i < TREE_DEPTH; i++)
        free(a.stacks[i].nodes);
}

static void merge_up(size_t node){
    size_t current = node;
    uint8_t currentDepth = a.tree[node].depth;
    while(!IS_ROOT(current)){
        // so here current is FREE but not in the stack, so if we can't merge, we have to put it in the stack.
        if(a.tree[current].state != FREE)
            return;

        size_t buddy;
        if(current & 1UL)
            buddy = current + 1;
        else
            buddy = current - 1;

        if(a.tree[buddy].state != FREE){
            // so here we cannot merge_up, but `node` is not on the stack and has to be pushed
            stack_push(currentDepth, current);
            return;
        }
        // we need to pop buddy out of the stack
        stack_remove(currentDepth, buddy);

        size_t parent = PARENT(current);
        a.tree[parent].state = FREE;
        current = parent;
        currentDepth--;
    }

    stack_push(0, ROOT);
    return;
}

size_t offset(void *ptr){
    ptrdiff_t delta = ((char *) ptr - (char *) a.base);
    size_t offset = delta / MIN_ALLOC_SIZE;
    return offset;
}

static void *allocate(size_t node){
    a.tree[node].state = ALLOCATED;
    a.used_space += a.tree[node].size;
    void *address = (char *) a.base + a.tree[node].offset;
    a.offset_to_node[a.tree[node].offset / MIN_ALLOC_SIZE] = node;
    return address;
}

static void free_node(size_t node){
    a.used_space -= a.tree[node].size;
    a.tree[node].state = FREE;
    merge_up(node);    // attempt merge_up will manage the stack itself, because it depends if node is merged or not
    return;
}

static inline size_t find_optimal_depth(size_t size){
    size_t optimalDepth = 0;
    size_t optimalSize = MAX_ALLOC_SIZE;
    while(optimalSize / 2 >= size && (optimalDepth + 1) < TREE_DEPTH){
        optimalDepth++;
        optimalSize /= 2;
    }
    return optimalDepth;
}

static inline void stack_push(size_t depth, size_t node){
    a.tree[node].stack_index = a.stacks[depth].length;
    a.stacks[depth].nodes[(a.stacks[depth].length)++] = (uint16_t) node;
}

static inline size_t stack_pop(size_t depth){
    return a.stacks[depth].nodes[--(a.stacks[depth].length)];
}

static inline void stack_remove(size_t depth, size_t node){
    size_t index = a.tree[node].stack_index;
    size_t last_node = a.stacks[depth].nodes[a.stacks[depth].length - 1];

    a.stacks[depth].nodes[index] = last_node;
    a.tree[last_node].stack_index = index;
    a.stacks[depth].length--;
}

static inline size_t split_until_ideal_size(size_t node, size_t higherDepth, size_t optimalDepth){
    size_t currentNode = node;
    size_t down = (uint8_t) higherDepth;
    while(down != optimalDepth){
        a.tree[currentNode].state = SPLIT;
        // let's make the right node free and append it to its stack.
        a.tree[RIGHT(currentNode)].state = FREE;
        a.tree[RIGHT(currentNode)].stack_index = a.stacks[down + 1].length;
        a.stacks[down + 1].nodes[(a.stacks[down + 1].length)++] = (uint16_t) RIGHT(currentNode);
        currentNode = LEFT(currentNode);
        down++;
    }
    return currentNode;
}
