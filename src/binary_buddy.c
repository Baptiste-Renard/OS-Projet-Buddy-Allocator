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
static void merge_rec(size_t node);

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
 * @brief Gets the depth of a node given it's index in the array.
 * @param node The node.
 * @param size_ptr A pointer to store the node's size, put NULL if not necessary.
 * @param offset_ptr A pointer to store the node's offset (in bytes) if necessary.
 * @return The node's depth.
 */
size_t node_depth(size_t node, size_t *size_ptr, size_t *offset_ptr);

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
    if(size > a.total_size)
        return NULL;

    // What is the best fit for this size
    size_t optimalDepth = 0;
    size_t optimalSize = MAX_ALLOC_SIZE;
    while(optimalSize / 2 >= size && (optimalDepth + 1) < TREE_DEPTH){
        optimalDepth++;
        optimalSize /= 2;
    }
    if(a.stacks[optimalDepth].length > 0){
        // we can pop a free node of ideal size bingo
        size_t node = a.stacks[optimalDepth].nodes[--(a.stacks[optimalDepth].length)];
        return allocate(node);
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
    size_t node = a.stacks[higherDepth].nodes[--(a.stacks[higherDepth].length)];    // pop this node
    
    // To optimize used_space, let's split until we reach the ideal size.
    size_t currentNode = node;
    size_t down = higherDepth;
    while(down != optimalDepth){
        a.tree[currentNode].state = SPLIT;
        // let's make the right node free and append it to its stack.
        a.tree[RIGHT(currentNode)].state = FREE;
        a.tree[RIGHT(currentNode)].stack = a.stacks[down + 1].length;
        a.stacks[down + 1].nodes[(a.stacks[down + 1].length)++] = RIGHT(currentNode);
        currentNode = LEFT(currentNode);
        down++;
    }
    // So we have successfully created a branch until optimal size
    return allocate(currentNode);
}

void bfree(void* ptr) {
    assert((char *) ptr >= (char *) a.base && (char *) ptr < (char *) a.base + a.total_size);
    size_t node = a.offset_to_node[offset(ptr)];
    if(a.tree[node].state == ALLOCATED)
        free_node(node);
}

static int init_structures(const void* memory_base, size_t size){
    a.base = memory_base;
    a.total_size = size;
    a.used_space = 0;
    a.tree[ROOT].state = FREE;
    a.tree[ROOT].stack = 0;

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
            a.tree[current].depth = currentDepth;
            // the state should not be regarder since they are not the son of a split node.
            current++;
        }
        depthLength *= 2;
        currentSize /= 2;
        currentDepth++;
    }

    // Fill the stacks
    a.stacks[0].length = 1;
    a.stacks[0].size = 1;
    a.stacks[0].nodes = malloc(1 * sizeof(size_t));
    if(a.stacks[0].nodes == NULL)
        return -1;
    a.stacks[0].nodes[0] = ROOT;
    size_t i;
    size_t *temp;
    size_t num_nodes;       // number of nodes in the current stack
    for(i = 1, num_nodes = 2; i < TREE_DEPTH; i++){
        // The size is (num_nodes / 2) because two buddies are never free at the same time
        temp = malloc((num_nodes / 2) * sizeof(size_t));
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

static void free_structures() {
    size_t i;
    for(i = 0; i < TREE_DEPTH; i++)
        free(a.stacks[i].nodes);
}

static void merge_rec(size_t node){
    size_t current = node;
    size_t currentDepth = a.tree[node].depth;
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
            // so here we cannot merge_rec, but `node` is not on the stack and has to be pushed
            a.tree[current].stack = a.stacks[currentDepth].length;
            a.stacks[currentDepth].nodes[(a.stacks[currentDepth].length)++] = current;
            return;
        }
        // we need to pop buddy out of the stack /!\ it might be in the middle.
        size_t swapsindex = a.stacks[currentDepth].length - 1;  // take the last element for swapping
        size_t buddysindex = a.tree[buddy].stack;
        if(swapsindex != buddysindex){
            // budy is in the middle of the stack. We should swap with the last element.
            size_t swap = a.stacks[currentDepth].nodes[swapsindex];
            a.stacks[currentDepth].nodes[buddysindex] = swap;   // swap takes buddy's spot
            a.tree[swap].stack = buddysindex; 
        }
        a.stacks[currentDepth].length--;
        size_t parent = PARENT(current);
        a.tree[parent].state = FREE;
        current = parent;
        currentDepth--;
    }
    a.tree[ROOT].stack = 0;
    a.stacks[0].nodes[a.stacks[0].length++] = ROOT;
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
    merge_rec(node);    // attempt merge_rec will manage the stack itself, because it depends if node is merged or not
    return;
}

size_t node_depth(size_t node, size_t *size_ptr, size_t *offset_ptr){
    size_t a = node + 1;
    size_t size = MAX_ALLOC_SIZE;
    size_t depth = 0;
    while(a >>=1 ){
        size /= 2;
        depth++;
    }
    if(size_ptr != NULL)
        *size_ptr = size;
    if(offset_ptr != NULL){
        size_t first = (1 << depth) - 1;    // This is the first of node at this depth.
        *offset_ptr = (node - first) * size;
    }
    return depth;
}