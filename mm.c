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
char* heap_pointer; // Pointer to beginning of heap
uint64_t word_size = 8; // Word Size

// End Variables

// Helper Functions

// Creates special block for header/footer
static uint64_t create_special_block(int size, int alloc) {
    return (uint64_t) (size | alloc);
}

// Sets the data in an 8 byte chunk
static void set(char* pointer, size_t data) {
    (*(size_t *) pointer) = data;
}

// Gets the data in an 8 byte chunk
static size_t get(char*pointer) {
    return *(size_t*) pointer;
}

// Gets the size of a free block from header
static uint64_t get_size(char* pointer) {
    return ((uint64_t) get(pointer) & (~0x7));
}

static uint64_t get_alloc(char*pointer) {
    return (get(pointer) & 0x1);
}

// Gets the address of the header of a free block
static void* get_header(char* pointer) {
    return ((char*) pointer - 8);
}

// Gets the address of the footer of a free block
static void* get_footer(char* pointer) {
    return ((char*) pointer + get_size(get_header(pointer)));
}

// Gets the address of the next block
static void* get_next_block(char* pointer) {
    return ((char*) pointer + get_size(get_header(pointer)) + ALIGNMENT);
}

// Extends the heap by a certain number of bytes
static void* extend_heap(size_t size) {
    char* start_extended_pointer;
    size_t new_size = size;
    
    // If size is not a multiple of 16, make it one and add 16 for header/footers
    if (size % 16 != 0) {
        new_size += 16 - (size % 16) + ALIGNMENT;

    } else {
        new_size += ALIGNMENT;
    }

    // Extends heap
    start_extended_pointer = mm_sbrk(new_size);

    // creates the header and footer of new free block. Also sets new epilogue header
    set(get_header(start_extended_pointer), create_special_block(size, 0));
    set(get_footer(start_extended_pointer), create_special_block(size, 0));
    set(get_header(get_next_block(start_extended_pointer)), create_special_block(0, 1));

    return start_extended_pointer;
}

// Finds the next free block that fits the requested size
static void* find_free_block(size_t size) {
    char* temp_pointer = heap_pointer + 24;

    // While not at the end of the heap
    while (temp_pointer != mm_heap_hi() + 1) {
        // If the size of the block is greater than requested size and it is not allocated, return pointer
        if ((get_size(temp_pointer) > size) && (get_alloc(temp_pointer) == 0)) {
            return temp_pointer;

        } else {
            temp_pointer += get_size(get_header(temp_pointer)) + 8;
        }
    }

    return NULL;
}

// Places the footer and header for a block
static void place_block(char* block_pointer, size_t size) {
    set(get_header(block_pointer), create_special_block(size, 1));
    set(get_footer(block_pointer), create_special_block(size, 1));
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

    // If size of malloc is greater than 16, calls alignment function to align it
    if (size > ALIGNMENT) {
        aligned_size = align(size);

    // Else sets it to 16, smallest subdivision of alignment
    } else {
        aligned_size = ALIGNMENT;
    }

    // If free block is found, place header and footer and return address
    if ((block_pointer = find_free_block(aligned_size)) != NULL) {
        place_block(block_pointer, aligned_size);
        return block_pointer;
    }

    // If no free block is found, attempts to extend the heap, returns null of extension fails
    if ((block_pointer = extend_heap(aligned_size)) == NULL) {
        return NULL;

    // Else places the header and footer and return address
    } else {
        block_pointer = find_free_block(aligned_size);
        place_block(block_pointer, aligned_size);
    }

    return block_pointer;
}

/*
 * free
 */
void free(void* ptr)
{
    // If ptr is null, return and nothing occurs
    if (ptr == NULL) {
        return;

    // Else sets the header and footer alloc to 0
    } else {
        size_t size = get_size(get_header(ptr));
        set(get_header(ptr), create_special_block(size, 0));
        set(get_footer(ptr), create_special_block(size, 0));
    }
}

/*
 * realloc
 */
void* realloc(void* oldptr, size_t size)
{
    // IMPLEMENT THIS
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
