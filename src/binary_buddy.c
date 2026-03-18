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

static void attempt_merge(size_t node);

static void *allocate(size_t node);

static size_t free(void *ptr);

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
    if(a.stacks[depth].size > 0){
        // we have a free node
        size_t node = a.stacks[depth].nodes[--(a.stacks[depth].size)];
        if(a.tree[node].state != FREE)
            fprintf(stderr, "new_balloc unexpected\n");
        a.tree[node].state = ALLOCATED;
        record(node);
        a.used_space += a.tree[node].size;
        return a.tree[node].base;
    }
    // so let's find a free node higher in the tree.
    if(depth == 0)
        return NULL;    // we can't :(

    size_t depthSearch;
    for(depthSearch = depth - 1; a.stacks[depthSearch].size == 0; depthSearch--)
        ;
    // so we have found a depth higher which has a free node.
    size_t node = a.stacks[depthSearch].nodes[--(a.stacks[depthSearch].size)];
    // we have to split it and maybe its sons
    size_t currentNode = node;
    size_t down = depthSearch;
    while(down != depth){
        a.tree[currentNode].state = SPLIT;
        a.tree[RIGHT(currentNode)].state = FREE;
        a.stacks[down + 1].nodes[a.stacks[down + 1].length++] = RIGHT(currentNode);
        currentNode = LEFT(currentNode);
    }
    // so current Node is the optimal size, we make it allocated
    a.tree[currentNode].state = ALLOCATED;
    record(currentNode, a.tree[currentNode].base);
    a.used_space += a.tree[currentNode].size;
    return a.tree[currentNode].base;
}

static void* balloc_rec(size_t node, size_t size, size_t current_size, void *current_base){
    assert(current_base != NULL);
    if(node >= NUM_NODES)
        return NULL;
    if(size > current_size)
        return NULL;
    
    State currentState = a.tree[node].state;
    if(currentState == ALLOCATED)
        return NULL;

    size_t children_size = current_size / 2;
    if(currentState == SPLIT){
        if(size > children_size)
            return NULL;
        void* left_res = balloc_rec(LEFT(node), size, children_size, current_base);
        if(left_res != NULL) 
            return left_res;
        return balloc_rec(RIGHT(node), size, children_size, (void *) ((char *) current_base + children_size));
    }

    // we know that `node` is free
    if(size > children_size || children_size < MIN_ALLOC_SIZE){
        // we cannot split, this is the base case
        a.tree[node].state = ALLOCATED;
        a.used_space += current_size;
        if(current_size != a.tree[node].size)
            fprintf(stderr, "balloc_rec, size_of_node() is incorrect\n");
        record(node, current_base);
        return (void *) current_base;
    }
    // we can split `node`
    a.tree[node].state = SPLIT;
    a.tree[LEFT(node)].state = FREE;
    a.tree[RIGHT(node)].state = FREE;

    void *left_res = balloc_rec(LEFT(node), size, children_size, current_base);
    if(left_res != NULL)
        return left_res;
    return balloc_rec(RIGHT(node), size, current_size / 2, (char *) current_base + children_size);
}

void bfree(void* ptr) {
    // Implement this function to deallocate a previously allocated chunk of memory using the buddy allocator
    size_t node = find(ptr);
    if(a.tree[node].state == ALLOCATED){
        a.tree[node].state = FREE;
        a.used_space -= a.tree[node].size;
        attempt_merge(node);
        return;
    }
    else{
        fprintf(stderr, "bfree miss!\n");
        return;
    }
}

static int init_structures(const void* memory_base, size_t size){
    a.base = memory_base;
    a.total_size = size;
    a.used_space = 0;
    a.tree[ROOT].state = FREE;  // root is free

    // let's fill the tree.
    size_t currentNode = ROOT;
    size_t currentSize = size;
    size_t depthLength = 1;     // number of nodes in this depth
    while(currentNode < NUM_NODES){
        size_t i;
        for(i = 0; i < depthLength; i++){
            a.tree[i].size = currentSize;
            a.tree[i].offset = i * currentSize;
            // the state should not be regarder since they are not the son of a split node.
        }
        depthLength *= 2;
        currentSize /= 2;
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
    if(node > NUM_NODES)
        return;
    size_t current = node;
    while(!IS_ROOT(current)){
        if(a.tree[current].state != FREE)
            return;
        size_t buddy;
        if(current & 1UL)
            buddy = current + 1;
        else
            buddy = current - 1;
        if(a.tree[buddy].state != FREE)
            return;
        // we need to pop node and his buddy of of the stack right?
        size_t parent = PARENT(current);
        a.tree[parent].state = FREE;
        current = parent;
    }
}

// asign for each address an index for the array free_arr
size_t to_index(void *ptr){
    ptrdiff_t delta = ((char *) ptr - (char *) a.base);
    size_t offset = delta / MIN_ALLOC_SIZE;
    return offset;
}

static void *allocate(size_t node){
    a.tree[node].state = ALLOCATED;
    a.used_space += a.tree[node].size;
    void *address = (char *) a.base + a.tree[node].offset;
    a.free_arr[to_index(address)] = node;
    return address;
}

static size_t free(void *ptr){
    size_t node = a.free_arr[to_index(ptr)];
    a.used_space -= a.tree[node].size;
    a.tree[node].state = FREE;
    return node;
}