/*
 * mm.c
 *
 * Name: [Kevin Truong]
 *
 * Implementation of dynamic memory allocator. Utilizes a segregated free list to improve throughput.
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
char* small_block_pointer1;
char* small_block_pointer2;
char* small_block_pointer3;
char* segregated_free_list[11]; // Segregated Free List, each index is a pointer to the start of a free list of varying size

// End Variables

// Helper Functions

// Creates special block for header/footer
// Param size: size of block for header
// Param alloc: non-size data for header
// Return: 8 byte chunk containing size and alloc data
static uint64_t create_special_block(long size, int alloc, int prev_alloc) {
    return (uint64_t) (size | alloc | (prev_alloc << 1));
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
    return ((char*) (pointer) - word_size);
}

// Gets the address of the footer of a free block
// Param pointer: pointer to start of block
// Return: pointer to start of block's footer
static char* get_footer(char* pointer) {
    return ((char*) (pointer) + get_size(get_header(pointer)) - ALIGNMENT);
}

// Gets the address of the next block
// Param pointer: points to start of block
// Return: pointer to start of the next block's data
static char* get_next_block(char* pointer) {
    return ((char*) (pointer) + get_size(get_header(pointer)));
}

// Gets the address of the previous block
// Param pointer: points to start of block
// Return: pointer to start of the previous block's data
static char* get_previous_block(char* pointer) {
    return ((char*) (pointer) - (get_size(((char*) (pointer) - ALIGNMENT))));
}

// Gets the address of the predecessor free block
// Param pointer: pointer to current free block
//Return: address of the predecessor free block
static char* get_pred_addr (char* pointer) {
    // Predecessor address is stored in first 8 byte chunk of free space
    return ((char*) (pointer));
}
// Gets the address of the successor free block
// Param pointer: pointer to current free block
// Return: address of the successor free block
static char* get_succ_addr (void* pointer) {
    // Successor address is stored in second 8 byte chunk of free space
    return (char*) ((char*) (pointer) + 8);
}

// Converts the data at pointer into a pointer pointing to the address specified at the original pointer's address
// Param pointer: pointer pointing to address value of either predessor or successor in free block
// Return: pointer pointing to predecessor or successor
static char* get_address(char* pointer) {
    return ((char*)(*(size_t*)(pointer)));
}

// Sets the data at an 8 byte chunk to an address
// Param pointer: pointer to where predecessor/successor address should be stored
// Param data: address of predecessor/successor
static void set_address(char* pointer, char* data) {
    (*(size_t*)(pointer)) = (uint64_t) data;
}

// Gets the previous alloc data of the header
// Param pointer: pointer to header
// Return: previous alloc data
static uint64_t get_prev_alloc(char* pointer) {
    return ((uint64_t) ((get(pointer) & (0x2)) >> 1));
}

// Sets the previous alloc data of the header and footer
// Param pointer: pointer to header
static void set_prev_alloc(char* pointer, int prev_alloc) {
    set(pointer, create_special_block(get_size(pointer), get_alloc(pointer), prev_alloc));
    set(pointer, create_special_block(get_size(pointer), get_alloc(pointer), prev_alloc));
}

// Sets the previous alloc data of the header
// Param pointerL pointer to header
static void set_prev_alloc_special(char* pointer, int prev_alloc) {
    set(pointer, create_special_block(get_size(pointer), get_alloc(pointer), prev_alloc));
}

// Gets the corresponding index in the segregated free list based on size
// Param size: size of free block
// Return: index corresponding to the size of the free block
static int get_segregated_index(size_t size) {
    // Mess around with size of segregated free lists to change utilization
    if (size <= 32) {
        return 0;

    } else if (size <= 64) {
        return 1;

    } else if (size <= 128) {
        return 2;

    } else if (size <= 256) {
        return 3;

    } else if (size <= 512) {
        return 4;

    } else if (size <= 1024) {
        return 5;

    } else if (size <= 2048) {
        return 6;
        
    } else if (size <= 4096) {
        return 7;

    } else if (size <= 8192) {
        return 8;

    } else if (size <= 16384) {
        return 9;

    } else {
        return 10;
    }
}

// Adds a free block to the segregated free list
// Param pointer: pointer to the free block
// Param size: size of the free block
static void add_block_seg_list(char* pointer, size_t size) {
    // Address of mem_heap_lo() is used to specifiy null
    char* free_list_begin = mem_heap_lo(); // Beginning of an individual free list in segregated_free_list
    char* segregated_start; // Used to store which free list to look at in segregated_free_list
    int index = get_segregated_index(size); // Index in segregated_free_list corresponding to size of free block to add

    segregated_start = segregated_free_list[index];
    free_list_begin = (char*)(segregated_start); // This points to the first element of the free list corresponding to size

    // If free list is empty
    if (free_list_begin == mem_heap_lo()) {
        // Sets the beginning of the free list to current block
        segregated_free_list[index] = (char*) pointer;

        // Sets the predecessor of added block to "null" as it is now the head
        set_address(get_pred_addr(pointer), mem_heap_lo());

        // Sets the successor of added block to "null" as it is the only block in free list
        set_address(get_succ_addr(pointer), mem_heap_lo());
    
    // Else if free list is not empty, sets added block as head of free list and updates the old head accordingly
    } else {
        // Sets the beginning of the free list to current block
        segregated_free_list[index] = (char*) pointer;

        // Sets the predecessor of added block to "null" as it is now the head
        set_address(get_pred_addr(pointer), mem_heap_lo());

        // Sets the successor of added block to previous head of free list
        set_address(get_succ_addr(pointer), free_list_begin);

        // Sets the predecessor of old head of free list to added block
        set_address(get_pred_addr(free_list_begin), pointer);
    }
}

// Removes a block from the segregated free list
// Param pointer: pointer to the free block to be removed
// Param size: size of the free block to be removed
static void remove_block_seg_list(char* pointer, size_t size) {
    char* previous_block = get_address(get_pred_addr(pointer)); // Address of the previous block
    char* next_block = get_address(get_succ_addr(pointer)); // Address of the next block
    int index = get_segregated_index(size); // Index in the segregated list corresponding to the size of the free block being removed

    // If both previous and next block are null, block being removed is only block in free list
    if (previous_block == mem_heap_lo() && next_block == mem_heap_lo()) {
        segregated_free_list[index] = mem_heap_lo();
    
    // Block being removed is the head of the free list
    } else if (previous_block == mem_heap_lo() && next_block != mem_heap_lo()) {
        set_address(get_pred_addr(next_block), mem_heap_lo()); // Predecessor of the next block is set to null, it becomes new head
        segregated_free_list[index] = next_block;

    // Block being removed is in the middle of the free list
    } else if (previous_block != mem_heap_lo() && next_block != mem_heap_lo()) {
        // Predecessor block of the next block is set to the previous block of the block being removed
        set_address(get_pred_addr(next_block), previous_block);
        // Sucessor block of the previous block is set to the next block of the block beign removed
        set_address(get_succ_addr(previous_block), next_block);

    // If block being removed is the tail of the free list
    } else if (previous_block != mem_heap_lo() && next_block == mem_heap_lo()) {
        // Sucessor block of the previous block is set to null, it becomes the tail
        set_address(get_succ_addr(previous_block), mem_heap_lo());
    }
}

// Coalesces free block
// Param pointer: pointer to where newly freed block is
// Return: pointer to free block after coalescing
static void* coalesce(void* pointer) { // Updated but very unsure if this works properly
    size_t previous_alloc = get_prev_alloc(get_header(pointer)); // If previous block is alloc
    size_t next_alloc = get_alloc(get_header(get_next_block(pointer))); // If next block is alloc

    size_t size = get_size(get_header(pointer)); // Size of old free block

    // Handles special small blocks
    if ((get_next_block(pointer) == small_block_pointer1) || (get_previous_block(pointer) == small_block_pointer1)) {
        small_block_pointer1 = NULL;
    }
    
    if ((get_next_block(pointer) == small_block_pointer2) || (get_previous_block(pointer) == small_block_pointer2)) {
        small_block_pointer2 = NULL;
    }
    
    if ((get_next_block(pointer) == small_block_pointer3) || (get_previous_block(pointer) == small_block_pointer3)) {
        small_block_pointer3 = NULL;
    }

    // If both previous and next block are allocated, return pointer as no coalescing possible
    if (previous_alloc && next_alloc) {
        // Not sure if necessary but ensures footer/header is correct
        set(get_header(pointer), create_special_block(size, 0, 1));
        set(get_header(pointer), create_special_block(size, 0, 1));
    
    // Else if previous block is allocated but next block is free
    } else if (previous_alloc && !next_alloc) {
        size_t size_next = get_size(get_header(get_next_block(pointer)));
        size = size + size_next;

        if (size_next != 16) {
            // Removes the next block from segregated list as it has been coalesced
            remove_block_seg_list(get_next_block(pointer), size_next);
        }

        set(get_header(pointer), create_special_block(size, 0, 1));
        set(get_footer(pointer), create_special_block(size, 0, 1));
    
    // Else if previous block is free but next block is allocated
    } else if (!previous_alloc && next_alloc) {
        size_t size_previous = get_size(get_header(get_previous_block(pointer)));
        size = size + size_previous;

        if (size_previous != 16) {
            // Removes the previous block from segregated list as it has been coalesced
            remove_block_seg_list(get_previous_block(pointer), size_previous);
        }

        set(get_header(get_previous_block(pointer)), create_special_block(size, 0, 1));
        set(get_footer(pointer), create_special_block(size, 0, 1));

        // Updates pointer to previous block, where combined block begins after coalescing
        pointer = get_previous_block(pointer);

    // Else if both previous and next blocks are free
    } else if (!previous_alloc && !next_alloc) {
        size_t size_next = get_size(get_header(get_next_block(pointer)));
        size_t size_previous = get_size(get_header(get_previous_block(pointer)));

        size = size + size_next + size_previous;

        // Removes both the previous and next block from segregated list as both have been coalesced
        if (size_previous != 16) {
            remove_block_seg_list(get_previous_block(pointer), size_previous);
        }
        
        if (size_next != 16) {
            remove_block_seg_list(get_next_block(pointer), size_next);
        }

        set(get_header(get_previous_block(pointer)), create_special_block(size, 0, 1));
        set(get_footer(get_next_block(pointer)), create_special_block(size, 0, 1));

        pointer = get_previous_block(pointer);
    }

    // Sets the prev_alloc bit of next block to 0
    set_prev_alloc_special(get_header(get_next_block(pointer)), 0);

    // Handles special small blocks
    if (size == 16) {
        if (small_block_pointer1 == NULL) {
            small_block_pointer1 = pointer;

        } else if (small_block_pointer2 == NULL) {
            small_block_pointer2 = pointer;

        } else if (small_block_pointer3 == NULL) {
            small_block_pointer3 = pointer;
        }
    }

    if (size != 16) {
        // Adds the newly coalesced block to segregated free list
        add_block_seg_list(pointer, size);
    }
    
    return pointer;
}

// Extends the heap by a certain number of bytes
// Param size: number of words to extend heap by excluding header/footer
// Return: start of data segment of extended heap
static void* extend_heap(size_t words) {
    char* start_extended_pointer;
    size_t size;

    // Ensures always extending heap by a multiple of 16 to maintain alignment
    if ((words % 2) != 0) {
        size = (words + 1) * word_size;

    } else {
        size = words * word_size;
    }

    // Extends heap with size + ALIGNMENT
    if ((long)(start_extended_pointer = mm_sbrk(size)) == -1) {
        return NULL;
    }

    // creates the header and footer of new free block. Also sets new epilogue header
    set(get_header(start_extended_pointer), create_special_block(size, 0, get_prev_alloc(get_header(start_extended_pointer))));
    set(get_footer(start_extended_pointer), create_special_block(size, 0, get_prev_alloc(get_header(start_extended_pointer))));
    set(get_header(get_next_block(start_extended_pointer)), create_special_block(0, 1, 0));

    return coalesce(start_extended_pointer);
}

// Finds the first free block that fits the size requested
// Param size: size of the block not including header/footer data
// Return: pointer to free block
static void* find_first_fit(size_t size) {
    int index = get_segregated_index(size); // Index corresponding to size
    char* segregated_start = segregated_free_list[index]; // Used to store which free list to look at in segregated_free_list
    char* free_list_begin = (char*)(segregated_start); // Beginning of an individual free list in segregated_free_list

    // Handles finding fit for special small blocks
    if (size == 16) {
        char* temp;
        if (small_block_pointer1 != NULL) {
            temp = small_block_pointer1;
            small_block_pointer1 = NULL;
            return temp;

        } else if (small_block_pointer2 != NULL) {
            temp = small_block_pointer2;
            small_block_pointer2 = NULL;
            return temp;

        } else if (small_block_pointer3 != NULL) {
            temp = small_block_pointer3;
            small_block_pointer3 = NULL;
            return temp;
        }
    }

    // Loops through segregated lists that are equal to greater than size requested
    for (int i = index; i < 11; i++) {
        
        // If free lists are empty, move to next one until end of segregated list
        while ((char*)segregated_free_list[i] == mem_heap_lo()) {
            i++;
            if (i>10) {
                break;
            }
        }

        // If can not find a free segregated list which can fit size, breaks and returns null
        if (i>10) {
            break;
        }

        free_list_begin = (char*)segregated_free_list[i];
        // If a free block that can fit size is found, return it
        if (size <= get_size(get_header(free_list_begin))) {
            return free_list_begin;
        }

        // Else loop through the free list till the end
        while (get_address(get_succ_addr(free_list_begin)) != mem_heap_lo()) {
            // Updates to next block in the free list
            free_list_begin = get_address(get_succ_addr(free_list_begin));

            // If a free block that can fit size is found, return it
            if (size <= get_size(get_header(free_list_begin))) {
                return free_list_begin;
            }
        }
    }

    return NULL;
}

// Places the footer and header for a block of size bytes
// Param pointer: pointer to where the data portion should be placed
// Param size: size of the data portion of block in bytes
static void place_block(void* pointer, size_t size) { // Checked, Has Seg_list so check later if seg_faults
    size_t size_old = get_size(get_header(pointer));
    
    if (size_old != 16 ) {
        // Removes the block from segregated free list
        remove_block_seg_list(pointer, size_old);
    }

    // If there is enough space in divided block for a free block
    if ((int64_t)(size_old - size) >= (int64_t) (ALIGNMENT * 2)) { 
        set(get_header(pointer), create_special_block(size, 1, 1));

        set(get_header(get_next_block(pointer)), create_special_block(size_old - size, 0, 1));
        set(get_footer(get_next_block(pointer)), create_special_block(size_old - size, 0, 1));

        // Adds the new split free block to the segregated free list
        add_block_seg_list(get_next_block(pointer), size_old - size);

    // Else just create header/footer for placed block with old size
    } else {
        set(get_header(pointer), create_special_block(size_old, 1, 1));

        // Sets the prev alloc bit of next block to 1, allocated
        set_prev_alloc_special(get_header(get_next_block(pointer)), 1);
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
    // Initializes the segregated free list, each free list set to "null"
    for (int i = 0; i < 11; i++) {
        segregated_free_list[i] = mem_heap_lo();
    }

    // Initializes heap with enough space for alignment buffer, prologue, and epilogue
    heap_pointer = mm_sbrk(4 * word_size);
    
    // If mm_sbrk fails, heap was not initialized so return false
    if (heap_pointer == (void *) -1) {
        return false;
    }

    set(heap_pointer, 0); // Sets the alignment block
    set(heap_pointer + word_size, create_special_block(0, 1, 1)); // Sets the header of the prologue
    set(heap_pointer + (2 * word_size), create_special_block(0, 1, 1)); // Sets the footer of the prologue
    set(heap_pointer + (3 * word_size), create_special_block(0, 1, 1)); // Sets the header of the epilogue

    // Initializes intial heap space
    if (extend_heap(2048 / word_size) == NULL) {
        return false;
    }

    return true;
}

/*
 * malloc
 */
void* malloc(size_t size) // Checked, seems fine
{
    size_t aligned_size; // Size after any alignment adjustments
    size_t extend_size; // Size to extend the heap by if necessary
    char* block_pointer; // Start of the next extended block

    // If size to malloc is 0, no malloc occurs so NULL immediately returned
    if (size == 0) {
        return NULL;
    }

    // If size of malloc is greater than 24 bytes, calls alignment function to align it
    if (size > 24) {
        aligned_size = ALIGNMENT * ((size + word_size + ALIGNMENT - 1) / ALIGNMENT); // Adjusted align function to include header when aligning

    // Else sets it to 32, minimum block size (for data necessary in free blocks)
    } else if (size > 8) {
        aligned_size = 32;

    // Edge case for reducing minimum block size to 16
    } else {
        aligned_size = 16;
    }

    // If there is a free block that fits the requested size, place it and return a pointer to it
    if ((block_pointer = find_first_fit(aligned_size)) != NULL) {
        place_block(block_pointer, aligned_size);
        return block_pointer;
    }

    // If size of requested block is less than page, extend heap by page, else extend by requested block size
    if (aligned_size < 2048) {
        extend_size = 2048;

    } else {
        extend_size = aligned_size;
    }

    // If heap extension fails, return NULL
    if ((block_pointer = extend_heap(extend_size / word_size)) == NULL) {
        return NULL;

    } else {
        place_block(block_pointer, aligned_size);
    }
    
    return block_pointer;
}

/*
 * free
 */
void free(void* ptr) // Checked seems fine
{
    // If ptr is not null
    if (ptr != NULL) {
        size_t block_size = get_size(get_header(ptr)); // Size of the block to be freed

        // Sets the alloc of the header and footer of the freed block to 0, unallocated
        set(get_header(ptr), create_special_block(block_size, 0, get_prev_alloc(get_header(ptr))));
        set(get_footer(ptr), create_special_block(block_size, 0, get_prev_alloc(get_header(ptr))));

        coalesce(ptr);
    }
}

/*
 * realloc
 */
void* realloc(void* oldptr, size_t size)
{
    // If attempting to realloc size 0, just free pointer
    if (size == 0) {
        free(oldptr);

    // If pointer is null, treat as malloc
    } else if (oldptr == NULL) {
        return malloc(size);

    } else {
        size_t size_old = get_size(get_header(oldptr)); // Size of the old block
        size_t size_new;
        
        // If size is greater than 24 bytes, calls alignment function to align it
        if (size > 24) {
            size_new = ALIGNMENT * ((size + word_size + ALIGNMENT - 1) / ALIGNMENT); // Adjusted align function to include header when aligning
        
        // else sets it to 32, minimum block size (for data necessary in free blocks)
        } else if (size > 8) {
            size_new = 32;
        
        // Edge case for reducing minimum block size to 16
        } else {
            size_new = 16;
        }

        // If sizes are equal, returns old pointer
        if (size_old == size_new) {
            return oldptr;

        // If old size is larger than new size, adjusts footer/header and creates new footer/header for new free block
        } else if (size_old > size_new) {
            // If there is room in the split block for a new free block
            if ((int64_t)(size_old - size_new) >= (int64_t) (ALIGNMENT * 2)) {

                // Sets the new header and footer
                set(get_header(oldptr), create_special_block(size_new, 1, 1));

                // Creates new header and footer for newly freed block
                set(get_header(get_next_block(oldptr)), create_special_block(size_old - size_new, 0, 1));
                set(get_footer(get_next_block(oldptr)), create_special_block(size_old - size_new, 0, 1));

                coalesce(get_next_block(oldptr));

            // If there is not room in the split block for a new free block
            } else {
                set(get_header(oldptr), create_special_block(size_old, 1, 1));
            }

            return oldptr;
    
        // If new size is larger than old size, 
        } else if (size_old < size_new) {
            char* new_pointer;

            if ((new_pointer = malloc(size_new)) == NULL) {
                return NULL;
            }

            mm_memcpy(new_pointer, oldptr, size_old);
            free(oldptr);

            return new_pointer;
        }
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
