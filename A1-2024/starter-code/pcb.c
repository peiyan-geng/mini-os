#include <stdio.h>
#include <stdlib.h>
#include <string.h> // memset
#include "shell.h" // MAX_USER_INPUT
#include "shellmemory.h"
#include "pcb.h"

int createCopy(const char* script);

//Moved to global to manage a copyPCB function
pid fresh_pid = 1;

int pcb_has_next_instruction(struct PCB *pcb) {
    // have next if pc < line_count.
    // Sanity check: count = 0  ==> never have next. Good!
    return pcb->pc < pcb->line_count;
}

size_t pcb_next_instruction(struct PCB *pcb) {
    if (pcb->pc >= pcb->line_count) {
        // No more instructions
        return (size_t)(-1);
    }

    int page_number = pcb->pc / 3;
    size_t frame_index = pcb->page_table[page_number];

    if (frame_index == (size_t)(-1)) {
        // Page fault occurs
        return (size_t)(-1);
    }

    size_t instruction_index = frame_index + (pcb->pc % 3);
    pcb->pc++;
    return instruction_index;
}

struct PCB *create_process(const char *filename) {
    // We have 2 main tasks:
    // load all the code in the script file into shellmemory, and
    // allocate+fill a PCB.

    // We don't want to allocate a PCB until we know we actually need one,
    // so let's first make sure we can open the file.

    //Creates copy in Backing Store
    if (createCopy(filename) == -1) {
        perror("failed to open file for create_process");
        return NULL;
    }

    //Modifies path
    char copyPath[100];
    snprintf(copyPath, 100, "%s/%s", BACKING_STORE_DIR, filename);

    FILE *script = fopen(filename, "rt");
    if (!script) {
        perror("failed to open file for create_process");
        return NULL;
    }
    struct PCB *pcb = create_process_from_FILE(script);
    // Update the pcb name according to the filename we received.
    pcb->name = strdup(filename);
    return pcb;
}

struct PCB *create_process_from_FILE(FILE *script) {
    // We can open the file, so we'll be making a process.
    struct PCB *pcb = malloc(sizeof(struct PCB));

    // The PID is the only weird part. They need to be distinct,
    // so let's use a static counter.
    pcb->pid = fresh_pid++;

    // name should be the empty string, according to doc comment.
    pcb->name = ""; // NULL;
    // next should be NULL, according to doc comment.
    pcb->next = NULL;

    // pc is always initially 0.
    pcb->pc = 0;

    // create initial values for base and count, in case we fail to read
    // any lines from the file. That way we'll end up with an empty process
    // that terminates as soon as it is scheduled -- reasonable behavior for
    // an empty script.
    // If we don't do this, and the loop below never runs, base would be
    // unitialized, which would be catastrophic.
    pcb->line_count = 0;
    pcb->line_base = 0;
    pcb->input_file = script;

    // We're told to assume lines of files are limited to 100 characters.
    // That's all well and good, but for implementing # we need to read
    // actual user input, and _that_ is limited to 1000 characters.
    // It's unclear if we should assume it's also limited to 100 for this
    // purpose. If you did assume that, that's OK! We didn't.
    char linebuf[MAX_USER_INPUT];

    // **Count total number of lines in the file**
    size_t total_lines = 0;
    fseek(pcb->input_file, 0, SEEK_SET);
    while (fgets(linebuf, MAX_USER_INPUT, pcb->input_file) != NULL) {
        total_lines++;
    }
    pcb->line_count = total_lines;

    // Calculate the required number of pages
    int max_pages = (pcb->line_count + 2) / 3;
    pcb->max_pages = max_pages;  // Store max_pages in PCB

    // Allocate page table based on the number of pages
    pcb->page_table = (size_t *)malloc(sizeof(size_t) * max_pages);
    if (!pcb->page_table) {
        perror("Failed to allocate page table");
        fclose(pcb->input_file);
        free(pcb);
        return NULL;
    }

    // Initialize page table entries to -1
    for (int i = 0; i < max_pages; i++) {
        pcb->page_table[i] = (size_t)(-1);
    }

    // Reset file pointer to the beginning
    fseek(pcb->input_file, 0, SEEK_SET);

    // Load the first two pages
    for (int i = 0; i < 2 && i < max_pages; i++) {
        int retval = load_page(pcb, i);
        if (retval == -1) {
            // Handle out of memory
            free_pcb(pcb);
            return NULL;
        }
    }

    pcb->duration = pcb->line_count;

    return pcb;
}

// Creates a deep copy of a full pcb except for the PID and next
struct PCB *copyPCB(struct PCB *pcb) {
    struct PCB *new_pcb = malloc(sizeof(struct PCB));
    if (new_pcb == NULL) {
        return NULL; // malloc failed
    }
    new_pcb->pid = fresh_pid++;
    new_pcb->name = strdup(pcb->name);
    new_pcb->line_base = pcb->line_base;
    new_pcb->line_count = pcb->line_count;
    new_pcb->duration = pcb->duration;
    new_pcb->pc = pcb->pc; // Copy the pc
    new_pcb->next = NULL;
    new_pcb->max_pages = pcb->max_pages;

    new_pcb->page_table = (size_t *)malloc(sizeof(size_t) * new_pcb->max_pages);
    if (new_pcb->page_table == NULL) {
        free(new_pcb->name);
        free(new_pcb);
        return NULL;
    }
    memcpy(new_pcb->page_table, pcb->page_table, sizeof(size_t) * new_pcb->max_pages);

    // Re-open the input file
    char copyPath[100];
    snprintf(copyPath, 100, "%s/%s", BACKING_STORE_DIR, pcb->name);
    FILE *input_file = fopen(copyPath, "rt");
    if (!input_file) {
        perror("Failed to open file for copyPCB");
        free(new_pcb->page_table);
        free(new_pcb->name);
        free(new_pcb);
        return NULL;
    }
    new_pcb->input_file = input_file;

    return new_pcb;
}

void free_pcb(struct PCB *pcb) {
    // Free the process name, but only if it's not the empty string.
    if (strcmp("", pcb->name)) {
        free(pcb->name);
    }

    //Free page table since it was malloced seperately
    free(pcb->page_table);

    // Close the input file
    fclose(pcb->input_file);

    free(pcb);
}

int createCopy(const char* script) {
    FILE *p = fopen(script, "rt");
    if (p == NULL) {
        return -1;
    }

    //Create the full path for the copy
    char copyPath[100];
    snprintf(copyPath, 100, "%s/%s", BACKING_STORE_DIR, script);

    FILE *copy = fopen(copyPath, "w");
    if (copy == NULL) {
        fclose(p);
        return -1;
    }

    //Copy p into copy (line by line)
    char buffer[1000];
    while (fgets(buffer, sizeof(buffer), p) != NULL) {
        if (fputs(buffer, copy) == EOF) {
            fclose(p);
            fclose(copy);
            remove(copyPath);
            return -1;
        }
    }

    fclose(p);
    fclose(copy);

    return 0;
}