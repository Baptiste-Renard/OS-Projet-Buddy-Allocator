#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "binary_buddy.h"

#include <stdlib.h>
#include <assert.h>
#include <math.h>
#include <stddef.h>

#define TREE_DEPTH ((MAX_ALLOC_SIZE_BITS - MIN_ALLOC_SIZE_BITS) + 1)
#define ARR_SIZE ((1UL << TREE_DEPTH) - 1)
#define LEFT(x) (2 * (x) + 1)
#define RIGHT(x) (2 * ((x) + 1))
#define PARENT(x) (((x) - 1) / 2)   // be carefull not to use it on the root.
#define ROOT(x) ((x) == 0)

/*
* Initalize the structures needed for the buddy allocator.
* Returns 0 on success, -1 on failure.
*/
static int init_structures(const void* memory_base, size_t size);

static void free_structures();

static int attempt_merge(size_t n);

static void* balloc_rec(size_t n, size_t size, size_t current_size, void *current_base);

static void record(size_t node, void *ptr);

static size_t find(void *ptr);

static size_t size_of_node(size_t node);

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
    // Implement this function to allocate a chunk of memory of given size using the buddy allocator
    return balloc_rec(0, size, MAX_ALLOC_SIZE, (void *) a.base);
}

static void* balloc_rec(size_t node, size_t size, size_t current_size, void *current_base){
    assert(current_base != NULL);
    if(node > ARR_SIZE)
        return NULL;
    if(size > current_size)
        return NULL;
    
    State currentState = a.arr[node];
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
        a.arr[node] = ALLOCATED;
        a.used_space += current_size;
        if(current_size != size_of_node(node))
            fprintf(stderr, "balloc_rec, size_of_node() is incorrect\n");
        record(node, current_base);
        return (void *) current_base;
    }
    // we can split `node`
    a.arr[node] = SPLIT;
    a.arr[LEFT(node)] = FREE;
    a.arr[RIGHT(node)] = FREE;

    void *left_res = balloc_rec(LEFT(node), size, children_size, current_base);
    if(left_res != NULL)
        return left_res;
    return balloc_rec(RIGHT(node), size, current_size / 2, (char *) current_base + children_size);
}

void bfree(void* ptr) {
    // Implement this function to deallocate a previously allocated chunk of memory using the buddy allocator
    size_t node = find(ptr);
    if(a.arr[node] == ALLOCATED){
        a.arr[node] = FREE;
        a.used_space -= size_of_node(node);
        attempt_merge(node);
        return;
    }
    else{
        fprintf(stderr, "bfree miss!\n");
        return;
    }
}

static int init_structures(const void* memory_base, size_t size){
    // Implement this function to initialize your data structure used for the buddy allocator
    a.base = memory_base;
    a.total_size = size;
    a.used_space = 0;
    State *temp = malloc(ARR_SIZE * sizeof(State));
    if(temp == NULL)
        return -1;
    a.arr = temp;
    a.arr[0] = FREE;	// root is free
    size_t *temp2 = malloc((1UL << (TREE_DEPTH - 1))* sizeof(size_t));
    if(temp2 == NULL){
        free(a.arr);
        return -1;
    }
    a.free_arr = temp2;
    return 0;   
}

static void free_structures() {
    // Implement this function to free any internal data structure used by your buddy allocator
    free(a.arr);
    free(a.free_arr);
}

static int attempt_merge(size_t n){
    if(a.arr[n] != FREE)
        return 1;
    if(ROOT(n))
        return 2;
    size_t buddy;
    if(n & 1UL)
        //impair
        buddy = n + 1;
    else   
        //pair
        buddy = n - 1;
    if(a.arr[buddy] != FREE)
        return 3;
    // we can merge n and buddy. Parent moves from split to free
	size_t parent = PARENT(n);
    a.arr[parent] = FREE;
    attempt_merge(parent);  // can parent (who is now free) be merged with his buddy?
    return 0;
}

// asign for each address an index for the array free_arr
size_t to_index(void *ptr){
    ptrdiff_t delta = ((char *) ptr - (char *) a.base);
    size_t offset = delta / MIN_ALLOC_SIZE;
    return offset;
}

static void record(size_t node, void *ptr){
    a.free_arr[to_index(ptr)] = node;
}

static size_t find(void *ptr){
    return a.free_arr[to_index(ptr)];
}

static size_t size_of_node(size_t node){
    size_t val = node + 1;
    size_t size = MAX_ALLOC_SIZE;
    while(val >>=1)
        size /= 2;
    return size;
}