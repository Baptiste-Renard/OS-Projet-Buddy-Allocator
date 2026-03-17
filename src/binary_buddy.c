#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "binary_buddy.h"

#include <stdlib.h>
#include <assert.h>

const void* balloc_rec(Node *n, size_t size);

/*
* Initalize the structures needed for the buddy allocator.
* Returns 0 on success, -1 on failure.
*/
static int init_structures(const void* memory_base, size_t size);

/*
* Free the buddy allocator's internal data structures.
*/
static void free_structures();

/**
 * @brief Initialises the root of the buddy tree.
 * @param base The base of the memory.
 * @param size The size of the memory.
 * @return The root, NULL for a memory allocation error.
 */
static Node *root_init(const void *base, size_t size);

static void tree_free(Node *tree);

/**
 * @brief Attempts to merge this node with its buddy, and recursively up the tree.
 * @note Expect to call this function when bfree is called.
 * @param n The node to merge with his buddy.
 * @note If the merge is successful then n and maybe some of its ancestor might be freed.
 */
static int attempt_merge(Node *n);

/**
 * @brief Split a free node into two.
 * @param n Node to split.
 * @return 0 if successfull
 *         1 if n is allocated
 *         2 if the node is already split
 *         3 if the node can't be split because it is too small.
 */
static int node_split(Node *n);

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
    return (void *) balloc_rec(a.root, size);
}

//NULL if not found otherwise not NULL
const void* balloc_rec(Node *n, size_t size){
    if(n == NULL)
        return NULL;
    if(n->size < size)
        return NULL;
    
    if(n->state == ALLOCATED)
        return NULL;

    if(n->state == SPLIT){
        const void* left_res = balloc_rec(n->left, size);
        if(left_res != NULL)
            return left_res;
        else
            return balloc_rec(n->right, size);
    }

    if(size > n->size / 2){
        n->state = ALLOCATED;
        n->user_size = size;
        a.used_space += size;
        a.total_size += n->size;
        return n->base;
    }

    if(node_split(n) == 0){
        const void* left_res = balloc_rec(n->left, size);
        if(left_res != NULL)
            return left_res;
        else
            return balloc_rec(n->right, size);
    } else {
        n->state = ALLOCATED;
        n->user_size = size;
        a.used_space += size;
        a.total_size += n->size;
        return n->base;
    }
}

void bfree(void* ptr) {
    // Implement this function to deallocate a previously allocated chunk of memory using the buddy allocator
    //go from root and chose left or right depending on the base to find the first allocated node with this base.
    Node *current = a.root;
    while(current != NULL){
        if(ptr < current->base)
            return;
        if((char *) ptr >= (char *) current->base + current->size)
            return;
        if(current->state == FREE)
            return;
        if(current->state == ALLOCATED){
            if(current->base == ptr){
                current->state = FREE;
                a.used_space -= current->user_size;
                a.total_size -= current->size;
                current->user_size = 0;
				attempt_merge(current);
                return;
            }
            else
                return;
        }
        if((char *) ptr < (char *) current->right->base) // current->right is not null because we are in the case SPLIT
            current = current->left;
        else
            current = current->right;
    }
    return;
}

static int init_structures(const void* memory_base, size_t size){
    // Implement this function to initialize your data structure used for the buddy allocator
    a.base = memory_base;
    a.total_size = size;
    Node *root = root_init(memory_base, size);
	if(root == NULL)
		return -1;
	a.root = root;
    return 0;
}

static void free_structures() {
    // Implement this function to free any internal data structure used by your buddy allocator
    tree_free(a.root);
}

static Node *root_init(const void *base, size_t size){
    Node *root = malloc(sizeof(Node));
    if(root == NULL)
        return NULL;
    root->base = base;
    root->size = size;
    root->parent = NULL;
    root->state = FREE;
    return root;
}

static void tree_free(Node *root){
    if(root == NULL)
        return;
    
    if(root->state == SPLIT){
        tree_free(root->left);
        tree_free(root->right);
    }
    free(root);
}

static int attempt_merge(Node *n){
    assert(n != NULL);
    if(n->state != FREE)
        return 1;
    Node *parent = n->parent;
    if(parent == NULL)
        return 2;
    int isRight = parent->right == n;
    Node *buddy;
    if(isRight)
        buddy = parent->left;
    else
        buddy = parent->right;
    if(buddy->state == ALLOCATED || buddy->state == SPLIT)
        return 3;
    // so here, we are not the root, we are free, our buddy is free, so dad should go from split to free.
    parent->state = FREE;
    free(n);
    free(buddy);
    attempt_merge(parent);
    return 0;
}

static int node_split(Node *n){
    assert(n != NULL);
    if(n->state == ALLOCATED)
        return 1;
    if(n->state == SPLIT)
        return 2;
    if(n->size/2 < MIN_ALLOC_SIZE)
        return 3;
    
    Node *left = malloc(sizeof(Node));
    if(left == NULL)
        return -1;
    Node *right = malloc(sizeof(Node));
    if(right == NULL){
        free(left);
        n->left = NULL;
        return -1;
    }

    n->left = left;
    n->left->state = FREE;
    n->left->size = n->size/2;
    n->left->base = n->base;
    n->left->parent = n;
    n->left->left = NULL;
    n->left->right = NULL;

    n->right = right;
    n->right->state = FREE;
    n->right->size = n->size/2;
    n->right->base = (char *) (n->base) + left->size;
    n->right->parent = n;
    n->right->left = NULL;
    n->right->right = NULL;

    n->state = SPLIT;
    return 0;
}
