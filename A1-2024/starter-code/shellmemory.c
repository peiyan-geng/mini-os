#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "shellmemory.h"
#include "pcb.h"
#include "shell.h"
#include "interpreter.h"
#include "queue.h"
#include <limits.h> // ULONG_MAX

#define true 1
#define false 0

extern struct queue *q;

#define NUM_FRAMES (LINEMEM_SIZE / 3)

struct frame {
    int allocated;
    size_t frame_index; // Starting index in linememory
    unsigned long last_used_time; // For LRU tracking
};

struct frame frames[NUM_FRAMES];
unsigned long global_time = 0; // Global time counter for LRU

// ---------------------
// Line memory for program lines; for part 2.
// ---------------------

// We know that program lines will be read, but not modified, until they are
// removed from the line memory. Therefore, we can provide the line directly
// to requests, rather than copying it. Freeing a program will free all of its
// lines.
// When a line is saved, it should be copied. This way, it can be saved from
// a stack-allocated buffer without fear of losing it when the buffer is freed.
struct program_line {
    int allocated; // for sanity-checking
    char *line;
};

// struct program_line linememory[MEM_SIZE]; //EDIT
struct program_line linememory[LINEMEM_SIZE];

// We have two choices:
//  1. Offer an API that lets the client allocate one line at a time.
//  2. Offer an API that allocates whole programs at a time, and tracks their
//      locations for being freed later.
// (2) sounds harder, and it is, but that work needs to be done _somewhere_.
// The description suggests that rather than doing it here, we can do it in
// the PCB, so we'll do that. This will translate better to having page tables
// in PCBs in part 3 so it's probably the more sensible approach.

// Therefore, our API is to allocate one line at a time. Normally, we'd have
// to worry about fragmentation and contiguity, but, we're supposed to allocate
// everything before anything runs, and everything runs to completion before
// any more commands can execute, AND there's no recursive run/exec.
// All of that combined means we don't have to worry about fragmentation
// at all: between invocations of run/exec, the linememory will be EMPTY!
//
// Actually, there is one case of 'recursive' exec: the tests that look like
//   exec .... #
//   echo shell
//   exec ....
// The 'shell program' will recursively exec. The correct behavior in these
// cases is to enqueue new program(s), not run them to completion immediately.
// We're told we can assume that 1000 lines is enough to hold every program
// that is being tested simultaneously, so we won't worry about the condition
// that the linememory is empty once exec has been called with #.
// At that point, the assumption tells us that there is enough memory left.

size_t next_free_line = 0;
// So we simply record the next free index in a variable.
// We can't reset this whenever a PCB is freed, because we might be running
// with # and the shell might be about to allocate another program and that
// program might not fit in the first hole! So we provide a function to reset
// this, which should be called whenever `exec` is called and we're not in
// 'background mode.'
void reset_linememory_allocator() {
    next_free_line = 0;
    assert_linememory_is_empty();
}

// The comments above detail an important, nontrivial invariant, that the
// linememory is completely empty at certain times.
// For sanity checking, we provide an additional function to assert that the
// the linememory is empty.

void assert_linememory_is_empty() {
    for (size_t i = 0; i < MEM_SIZE; ++i) {
        assert(!linememory[i].allocated);
        assert(linememory[i].line == NULL);
    }
}

// note that init_linemem is not exposed from the header.
// We made init_mem call init_linemem, down below.
void init_linemem() {
    for (size_t i = 0; i < LINEMEM_SIZE; ++i) {
        linememory[i].allocated = false;
        linememory[i].line = NULL;
    }
    for (size_t i = 0; i < NUM_FRAMES; ++i) {
        frames[i].allocated = false;
        frames[i].frame_index = i * 3;
        frames[i].last_used_time = 0;
    }
    global_time = 0;
}


size_t allocate_line(const char *line) {
    if (next_free_line >= MEM_SIZE) {
        // out of memory!
        return (size_t)(-1);
    }
    size_t index = next_free_line++;
    assert(!linememory[index].allocated);

    linememory[index].allocated = true;
    // As described above, the allocator is only borrowing the string passed to it,
    // but linememory must own all strings it contains, so we need to copy the
    // string. (If you don't know what that means, see [Note: OBS].)
    linememory[index].line = strdup(line);
    return index;
}

// To free a line, we must deallocate it and adjust next_free.
void free_line(size_t index) {
    free(linememory[index].line);
    linememory[index].allocated = false;
    linememory[index].line = NULL;
}

// Return a const pointer to ensure the caller doesn't do something horrific,
// like try to free it.
const char *get_line(size_t index) {
    assert(linememory[index].allocated);
    size_t frame_number = index / 3;

    frames[frame_number].last_used_time = ++global_time; // Update usage

    return linememory[index].line;
}

// [Note: OBS]
// Thinking about memory in terms of "owners" and "borrowers" was
// popularized by Rust, and recently formalized by so-called
// Ownership and Borrowing Systems. They are a concrete way to ensure that our
// programs do not leak memory or access invalid memory, at the cost of
// potentially copying data sometimes that it is not necessary to.
// A small price to pay!
// We highly recommend looking into how this works and using it as
// a mental model when you program.

// --------------------- 
// Key-value memory for variables; from part 1.
// ---------------------

struct memory_struct {
    char *var;
    char *value;
};

// struct memory_struct shellmemory[MEM_SIZE]; //EDIT
struct memory_struct shellmemory[VARMEM_SIZE];

// Helper functions
int match(char *model, char *var) {
    int i, len = strlen(var), matchCount = 0;
    for (i = 0; i < len; i++) {
        if (model[i] == var[i]) matchCount++;
    }
    if (matchCount == len) {
        return 1;
    } else return 0;
}

// Shell memory functions

void mem_init(){ 
    // for (i = 0; i < MEM_SIZE; i++) {	//EDIT
    for (int i = 0; i < VARMEM_SIZE; i++) {	
        // Include a character that's impossible to type so that
        // we don't mistake an empty entry for an entry named 'none'.
        shellmemory[i].var   = "none\1";
        shellmemory[i].value = "none";
    }

    init_linemem();
}

// Set key value pair
void mem_set_value(char *var_in, char *value_in) {
    int i;

    // for (i = 0; i < MEM_SIZE; i++) { //EDIT
    for (i = 0; i < VARMEM_SIZE; i++) {
        if (strcmp(shellmemory[i].var, var_in) == 0) {
            free(shellmemory[i].value);
            shellmemory[i].value = strdup(value_in);
            return;
        } 
    }

    //Value does not exist, need to find a free spot.
    // for (i = 0; i < MEM_SIZE; i++) { //EDIT
    for (i = 0; i < VARMEM_SIZE; i++) {
        if (strcmp(shellmemory[i].var, "none\1") == 0) {
            shellmemory[i].var   = strdup(var_in);
            shellmemory[i].value = strdup(value_in);
            return;
        } 
    }

    return;
}

//get value based on input key
char *mem_get_value(char *var_in) {
    int i;

    // for (i = 0; i < MEM_SIZE; i++) { //EDIT
    for (i = 0; i < VARMEM_SIZE; i++) {
        if (strcmp(shellmemory[i].var, var_in) == 0){
            return strdup(shellmemory[i].value);
        } 
    }
    return NULL;
}

size_t allocate_page(const char *lines[], int num) {
    size_t index = find_free_page_frame();
    if (index == (size_t)(-1)) {
        // No space available
        return (size_t)(-1);
    }
    size_t frame_number = index / 3;

    frames[frame_number].allocated = true;
    frames[frame_number].last_used_time = ++global_time; // Update usage

    for (int i = 0; i < 3; i++) {
        if (i < num) {
            linememory[index + i].allocated = true;
            linememory[index + i].line = strdup(lines[i]);
        } else {
            linememory[index + i].allocated = false;
            linememory[index + i].line = NULL;
        }
    }
    return index;
}


int load_page(struct PCB *pcb, int page_number) {
    // Check if the page_number is valid
    if (page_number >= pcb->max_pages) {
        // No such page
        return 0;
    }

    // Move the file pointer to the beginning
    fseek(pcb->input_file, 0, SEEK_SET);

    // Skip lines until we reach the desired page
    char linebuf[MAX_USER_INPUT];
    int current_line = 0;
    int target_line = page_number * 3;

    while (current_line < target_line && fgets(linebuf, MAX_USER_INPUT, pcb->input_file) != NULL) {
        current_line++;
    }

    // Now read up to 3 lines for the page
    const char *lines[3];
    int num = 0;
    for (int i = 0; i < 3 && fgets(linebuf, MAX_USER_INPUT, pcb->input_file) != NULL; i++) {
        lines[i] = strdup(linebuf);
        num++;
        current_line++;
    }

    // If no lines were read, return 0
    if (num == 0) {
        return 0;
    }

    // Allocate page in memory
    size_t index = allocate_page(lines, num);
    if (index == (size_t)(-1)) {
        // Out of memory
        // Free allocated lines
        for (int i = 0; i < num; i++) {
            free((void *)lines[i]);
        }
        return -1;  // Ensure -1 is returned on failure
    }

    // Update the page table
    pcb->page_table[page_number] = index;

    // Free allocated lines
    for (int i = 0; i < num; i++) {
        free((void *)lines[i]);
    }

    return num; // Return number of lines loaded
}

int handle_page_fault(struct PCB *pcb, int page_number) {
    if (page_number >= pcb->max_pages) {
        // No such page, process has completed
        return -1;
    }

    // Attempt to load the missing page
    int retval = load_page(pcb, page_number);
    if (retval == 0) {
        // No lines were loaded, meaning we've reached the end of the program
        return -1; // Process has completed
    }
    if (retval == -1) {
        // Memory is full, need to evict a page
        size_t victim_frame = select_victim_frame();
        if (victim_frame != (size_t)(-1)) {
            // Print victim page contents
            printf("Page fault! Victim page contents:\n\n");
            for (int i = 0; i < 3; i++) {
                if (linememory[victim_frame + i].allocated && linememory[victim_frame + i].line != NULL) {
                    printf("%s", linememory[victim_frame + i].line);
                }
            }
            printf("\n\nEnd of victim page contents.\n");

            // Free the victim page
            for (int i = 0; i < 3; i++) {
                free_line(victim_frame + i);
            }

            // Update the page tables
            update_page_tables_for_eviction(victim_frame, q);

            // Update frame info
            size_t frame_number = victim_frame / 3;
            frames[frame_number].allocated = false;
            frames[frame_number].last_used_time = 0;

            // Retry loading the page
            retval = load_page(pcb, page_number);
            if (retval == -1 || retval == 0) {
                // Failed to load page after eviction or no lines to load
                return -1; // Terminate the process
            }
        } else {
            printf("No victim frame found for eviction.\n");
            return -1; // Terminate the process
        }
    } else {
        printf("Page fault!\n");
    }
    return 1; // Page fault handled
}

size_t find_free_page_frame() {
    for (size_t i = 0; i < NUM_FRAMES; i++) {
        if (!frames[i].allocated) {
            return frames[i].frame_index;
        }
    }
    return (size_t)(-1); // No free frame found
}


size_t select_victim_frame() {
    size_t victim_frame = (size_t)(-1);
    unsigned long min_time = ULONG_MAX;

    for (size_t i = 0; i < NUM_FRAMES; i++) {
        if (frames[i].allocated && frames[i].last_used_time < min_time) {
            min_time = frames[i].last_used_time;
            victim_frame = frames[i].frame_index;
        }
    }

    return victim_frame;
}


void update_page_tables_for_eviction(size_t victim_frame, struct queue *queue) {
    // Iterate over all PCBs and update their page tables
    struct PCB *pcb = queue->head;
    while (pcb != NULL) {
        int max_pages = (pcb->line_count + 2) / 3; // Calculation of max_pages (failure point)
        for (int i = 0; i < max_pages; i++) {
            if (pcb->page_table[i] == victim_frame) {
                pcb->page_table[i] = (size_t)(-1);
            }
        }
        pcb = pcb->next;
    }
}

