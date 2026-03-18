#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "binary_buddy.h"

#include <stdlib.h>
#include <assert.h>
#include <math.h>

#define TREE_DEPTH ((MAX_ALLOC_SIZE_BITS - MIN_ALLOC_SIZE_BITS) + 1)
#define ARR_SIZE ((1UL << TREE_DEPTH) - 1)
#define LEFT(x) (2 * (x) + 1)
#define RIGHT(x) (2 * ((x) + 1))
#define PARENT(x) (((x) - 1) / 2)
#define ROOT(x) ((x) == 0)

void* balloc_rec(size_t n, size_t size, size_t current_size, void *current_base);

/*
* Initalize the structures needed for the buddy allocator.
* Returns 0 on success, -1 on failure.
*/
static int init_structures(const void* memory_base, size_t size);

static void free_structures();

static int attempt_merge(size_t n);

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

void* balloc_rec(size_t n, size_t size, size_t current_size, void *current_base){
    assert(current_base != NULL);
    if(n > ARR_SIZE)
        return NULL;
    if(size > current_size)
        return NULL;
    
    State currentState = a.arr[n];
    size_t children_size = current_size / 2;
    if(currentState == ALLOCATED)
        return NULL;

    if(currentState == SPLIT){
        if(size > children_size)
            return NULL;
        void* left_res = balloc_rec(LEFT(n), size, children_size, current_base);
        if(left_res != NULL) 
            return left_res;
        return balloc_rec(RIGHT(n), size, children_size, (char *) current_base + children_size);
    }

    // we know we are a free node
    if(size > children_size || children_size < MIN_ALLOC_SIZE){
        // we cannot split, this is the base case
        a.arr[n] = ALLOCATED;
        a.used_space += current_size;
        return (void *) current_base;
    }
    a.arr[n] = SPLIT;
    if(LEFT(n) >= ARR_SIZE){
        fprintf(stderr, "that is weird. left = %lu, size = %lu\n", LEFT(n), ARR_SIZE);
        exit(1);
    }
    a.arr[LEFT(n)] = FREE;
    a.arr[RIGHT(n)] = FREE;

    void *left_res = balloc_rec(LEFT(n), size, children_size, current_base);
    if(left_res != NULL)
        return left_res;
    return balloc_rec(RIGHT(n), size, current_size / 2, (char *) current_base + children_size);
}

void bfree(void* ptr) {
    // Implement this function to deallocate a previously allocated chunk of memory using the buddy allocator
    size_t current = 0; // root
	size_t currentSize = MAX_ALLOC_SIZE;
	void *currentBase = (void *) a.base;
    while(current < ARR_SIZE){
        if((char *) ptr < (char *) currentBase)
            return;
        if((char *) ptr >= (char *) currentBase + currentSize)
            return;     // too large (not part of this subtree)
        if(a.arr[current] == FREE)
            return;
        if(a.arr[current] == ALLOCATED){
            if(currentBase == ptr){
                a.arr[current] = FREE;
                a.used_space -= currentSize;
                attempt_merge(current);
                return;
            }
            else
                return;
        }
        size_t childrenSize = currentSize / 2;
        if((char *) ptr < (char *) currentBase + childrenSize){
            current = LEFT(current);
            currentSize = childrenSize;
            // current base is the same
        }
        else{
            current = RIGHT(current);
            currentSize = childrenSize;
            currentBase = (char *) currentBase + currentSize;
        }
    }
    return;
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
    return 0;   
}

static void free_structures() {
    // Implement this function to free any internal data structure used by your buddy allocator
    free(a.arr);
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
