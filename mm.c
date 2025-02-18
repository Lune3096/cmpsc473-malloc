/*
 * mm.c
 *
 * Name: [Kevin Truong]
 *
 * Initial implementation of a dynamic memory allocator. Utilizes implicit list approach as recommended for part 1 submission
 *
 */
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>
#include <stdbool.h>

#include "mm.h"
#include "memlib.h"

/*
 * If you want to enable your debugging output and heap checker code,
 * uncomment the following line. Be sure not to have debugging enabled
 * in your final submission.
 */
// #define DEBUG

#ifdef DEBUG
// When debugging is enabled, the underlying functions get called
#define dbg_printf(...) printf(__VA_ARGS__)
#define dbg_assert(...) assert(__VA_ARGS__)
#else
// When debugging is disabled, no code gets generated
#define dbg_printf(...)
#define dbg_assert(...)
#endif // DEBUG

// do not change the following!
#ifdef DRIVER
// create aliases for driver tests
#define malloc mm_malloc
#define free mm_free
#define realloc mm_realloc
#define calloc mm_calloc
#define memset mm_memset
#define memcpy mm_memcpy
#endif // DRIVER

#define ALIGNMENT 16

// Variables
char* heap_pointer = NULL; // Pointer to beginning of heap
uint64_t word_size = 8; // Word Size

// End Variables

// Helper Functions

// Creates special block for header/footer
// Param size: size of block for header
// Param alloc: non-size data for header
// Return: 8 byte chunk containing size and alloc data
static uint64_t create_special_block(long size, int alloc) {
    return (uint64_t) (size | alloc);
}

// Sets the data in an 8 byte chunk
// Param pointer: pointer to start of 8 byte chunk
// Param data: data to assign to 8 byte chunk
static void set(char* pointer, size_t data) {
    (*(size_t *) (pointer)) = data;
}

// Gets the data in an 8 byte chunk
// Param pointer: pointer to start of 8 byte chunk
// Return: The data in the 8 byte chunk
static size_t get(char* pointer) {
    return (*(size_t*) (pointer));
}

// Gets the size of a free block from header
// Param pointer: pointer to header
// Return: Size of block
static uint64_t get_size(char* pointer) {
    return ((uint64_t) get(pointer) & (~0x7));
}

// Gets the alloc data of the header
// Param pointer: pointer to header
// Return: alloc data
static uint64_t get_alloc(char* pointer) {
    return ((uint64_t) get(pointer) & (0x1));
}

// Gets the address of the header of a free block
// Param pointer: pointer to start of block
// Return: pointer to start of block's header
static char* get_header(char* pointer) {
    return ((char*) (pointer) - 8);
}

// Gets the address of the footer of a free block
// Param pointer: pointer to start of block
// Return: pointer to start of block's footer
static char* get_footer(char* pointer) {
    return ((char*) (pointer) + get_size(get_header(pointer)));
}

// Gets the address of the next block
// Param pointer: points to start of block
// Return: pointer to start of the next block's data
static char* get_next_block(char* pointer) {
    return ((char*) (pointer) + get_size(get_header(pointer)) + ALIGNMENT);
}

// Gets the address of the previous block
// Param pointer: points to start of block
// Return: pointer to start of the previous block's data
static char* get_previous_block(char* pointer) {
    return ((char*) (pointer) - (get_size(((char*) (pointer) - ALIGNMENT)) + ALIGNMENT));
}

// Coalesces free block
// Param pointer: pointer to where newly freed block is
// Return: pointer to free block after coalescing
static void* coalesce(void* pointer) {
    size_t previous_alloc = get_alloc(get_header(get_previous_block(pointer))); // If previous block is alloc
    size_t next_alloc = get_alloc(get_header(get_next_block(pointer))); // If next block is alloc

    size_t size = get_size(get_header(pointer)); // Size of old free block

    // If both previous and next block are allocated, return pointer as no coalescing possible
    if (previous_alloc && next_alloc) {
        return pointer;
    
    // Else if previous block is allocated but next block is free
    } else if (previous_alloc && !next_alloc) {
        size_t size_next = get_size(get_header(get_next_block(pointer)));
        size = size + size_next + ALIGNMENT;

        set(get_footer(get_next_block(pointer)), create_special_block(size, 0));
        set(get_header(pointer), create_special_block(size, 0));
    
    // Else if previous block is free but next block is allocated
    } else if (!previous_alloc && next_alloc) {
        size_t size_previous = get_size((char*) pointer - ALIGNMENT);

        size = size + size_previous + ALIGNMENT;

        set(get_header(get_previous_block(pointer)), create_special_block(size, 0));
        set(get_footer(pointer), create_special_block(size, 0));

        // Updates pointer to previous block, where combined block begins after coalescing
        pointer = get_previous_block(pointer);

    // Else if both previous and next blocks are free
    } else if (!previous_alloc && !next_alloc) {
        size_t size_next = get_size(get_header(get_next_block(pointer)));
        size_t size_previous = get_size((char*) pointer - ALIGNMENT);

        size = size + size_next + size_previous + (2 * ALIGNMENT);

        set(get_header(get_previous_block(pointer)), create_special_block(size, 0));
        set(get_footer(get_next_block(pointer)), create_special_block(size, 0));

        pointer = get_previous_block(pointer);
    }

    return pointer;
}

// Extends the heap by a certain number of bytes
// Param size: size to extend heap by excluding header/footer
// Return: start of data segment of extended heap
static void* extend_heap(size_t size) {
    char* start_extended_pointer;
    size_t new_size = size;
    
    // If size is not a multiple of 16, make it one
    if (size % 16 != 0) {
        new_size += 16 - (size % 16);

    }

    // Extends heap with size + ALIGNMENT
    if ((long)(start_extended_pointer = mm_sbrk(new_size + ALIGNMENT)) == -1) {
        return NULL;
    }

    // creates the header and footer of new free block. Also sets new epilogue header
    set(get_header(start_extended_pointer), create_special_block(size, 0));
    set(get_footer(start_extended_pointer), create_special_block(size, 0));
    set(get_header(get_next_block(start_extended_pointer)), create_special_block(0, 1));

    return coalesce(start_extended_pointer);
    //return start_extended_pointer;
}

// Finds the first free block that fits the size requested
// Param size: size of the block not including header/footer data
// Return: pointer to free block
static void* find_first_fit(size_t size) {
    // If true, heap guaranteed has no free blocks
    if ((heap_pointer + 31) == mm_heap_hi()) {
        return NULL;
    }

    char* free_pointer = heap_pointer + 32; // Always points to the first block of non prologue/header data

    // While the header is not the header of the epilogue
    while (get_header(free_pointer) != (mm_heap_hi() - 7)) {
        if ((get_size(get_header(free_pointer)) >= size) && (get_alloc(get_header(free_pointer)) != 1)) {
            return free_pointer;
        }

        free_pointer += (get_size(get_header(free_pointer)) + ALIGNMENT);
    }

    return NULL;
}

// Places the footer and header for a block of size bytes
// Param pointer: pointer to where the data portion should be placed
// Param size: size of the data portion of block in bytes
static void place_block(void* pointer, size_t size) {
    size_t size_old = get_size(get_header(pointer));

    // If there is enough space in divided block for a free block
    if ((int64_t)((size_old - size) - ALIGNMENT) >= (int64_t)ALIGNMENT) {
        set(get_header(pointer), create_special_block(size, 1));
        set(get_footer(pointer), create_special_block(size, 1));

        set(get_header(get_next_block(pointer)), create_special_block(size_old - size - ALIGNMENT, 0));
        set(get_footer(get_next_block(pointer)), create_special_block(size_old - size - ALIGNMENT, 0));

    // Else just create header/footer for placed block with old size
    } else {
        set(get_header(pointer), create_special_block(size_old, 1));
        set(get_footer(pointer), create_special_block(size_old, 1));
    }

}

// End Helper Functions

// rounds up to the nearest multiple of ALIGNMENT
static size_t align(size_t x)
{
    return ALIGNMENT * ((x+ALIGNMENT-1)/ALIGNMENT);
}

/*
 * mm_init: returns false on error, true on success.
 */
bool mm_init(void)
{
    // Initializes heap with enough space for alignment buffer, prologue, and epilogue
    heap_pointer = mm_sbrk(4 * word_size);
    
    // If mm_sbrk fails, heap was not initialized so return false
    if (heap_pointer == (void *) -1) {
        return false;
    }

    set(heap_pointer, 0); // Sets the alignment block
    set(heap_pointer + word_size, create_special_block(0, 1)); // Sets the header of the prologue
    set(heap_pointer + (2 * word_size), create_special_block(0, 1)); // Sets the footer of the prologue
    set(heap_pointer + (3 * word_size), create_special_block(0, 1)); // Sets the header of the epilogue

    return true;
}

/*
 * malloc
 */
void* malloc(size_t size)
{
    size_t aligned_size; // Size after any alignment adjustments
    char* block_pointer; // Start of the next extended block

    // If size to malloc is 0, no malloc occurs so NULL immediately returned
    if (size == 0) {
        return NULL;
    }

    // If size of malloc is greater than 16 bytes, calls alignment function to align it
    if (size > ALIGNMENT) {
        aligned_size = align(size);

    // Else sets it to 16, smallest subdivision of alignment
    } else {
        aligned_size = ALIGNMENT;
    }

    // If there is a free block that fits the requested size, place it and return a pointer to it
    if ((block_pointer = find_first_fit(aligned_size)) != NULL) {
        place_block(block_pointer, aligned_size);
        return block_pointer;
    }

    // If heap extension fails, return NULL
    if ((block_pointer = extend_heap(aligned_size)) == NULL) {
        return NULL;

    } else {
        block_pointer = find_first_fit(aligned_size);
        place_block(block_pointer, aligned_size);
    }
    
    return block_pointer;
}

/*
 * free
 */
void free(void* ptr)
{
    // If ptr is not null
    if (ptr != NULL) {
        size_t block_size = get_size(get_header(ptr)); // Size of the block to be freed

        // Sets the alloc of the header and footer of the freed block to 0, unallocated
        set(get_header(ptr), create_special_block(block_size, 0));
        set(get_footer(ptr), create_special_block(block_size, 0));

        coalesce(ptr);
    }

}

/*
 * realloc
 */
void* realloc(void* oldptr, size_t size)
{
    if (size == 0) {
        free(oldptr);

    } else if (oldptr == NULL) {
        return malloc(size);

    }

    size_t size_old = get_size(get_header(oldptr)); // Size of the old block
    size_t size_new = align(size); // Size of the new block

    // If sizes are equal, returns old pointer
    if (size_old == size_new) {
        return oldptr;

    // If old size is larger than new size, adjusts footer/header and creates new footer/header for new free block
    } else if (size_old > size_new) {
        // If there is room in the split block for a new free block
        if (((uint64_t) size_old - size - ALIGNMENT) >= (uint64_t) ALIGNMENT) {
        // Sets the new header and footer
        set(get_header(oldptr), create_special_block(size_new, 1));
        set(get_footer(oldptr), create_special_block(size_new, 1));

        // Creates new header and footer for newly freed block
        set(get_header(get_next_block(oldptr)), create_special_block(size_old - size_new - ALIGNMENT, 0));
        set(get_footer(get_next_block(oldptr)), create_special_block(size_old - size_new - ALIGNMENT, 0));

        coalesce(get_next_block(oldptr));

        // If there is not room in the split block for a new free block
        } else {
            set(get_header(oldptr), create_special_block(size_old, 1));
            set(get_footer(oldptr), create_special_block(size_old, 1));
        }

        return oldptr;
    
    // If new size is larger than old size, 
    } else if (size_old < size_new) {
        char* new_pointer;

        if ((new_pointer = malloc(size_new)) == NULL) {
            return NULL;
        }

        memcpy(new_pointer, oldptr, size_old);
        free(oldptr);

        return new_pointer;
    }
    
    return NULL;
}

/*
 * calloc
 * This function is not tested by mdriver, and has been implemented for you.
 */
void* calloc(size_t nmemb, size_t size)
{
    void* ptr;
    size *= nmemb;
    ptr = malloc(size);
    if (ptr) {
        memset(ptr, 0, size);
    }
    return ptr;
}

/*
 * Returns whether the pointer is in the heap.
 * May be useful for debugging.
 */
static bool in_heap(const void* p)
{
    return p <= mm_heap_hi() && p >= mm_heap_lo();
}

/*
 * Returns whether the pointer is aligned.
 * May be useful for debugging.
 */
static bool aligned(const void* p)
{
    size_t ip = (size_t) p;
    return align(ip) == ip;
}

/*
 * mm_checkheap
 * You call the function via mm_checkheap(__LINE__)
 * The line number can be used to print the line number of the calling
 * function where there was an invalid heap.
 */
bool mm_checkheap(int line_number)
{
#ifdef DEBUG
    // Write code to check heap invariants here
    // IMPLEMENT THIS
#endif // DEBUG
    return true;
}
