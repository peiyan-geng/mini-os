#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "shellmemory.h"

struct memory_struct {
    char *var;
    char *value;
};

struct frame_struct {
    int allocated;
    int value;
};

struct program_line {
    int allocated; // for sanity-checking
    char *line;
};

struct program_line linememory[INSTRUCT_MEM_SIZE];
struct frame_struct framememory[FRAME_STORE_SIZE];
struct memory_struct shellmemory[MEM_SIZE];

int firstfree = 0;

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
    int i;
    for (i = 0; i < MEM_SIZE; i++){		
        shellmemory[i].var   = "none";
        shellmemory[i].value = "none";
    }

    for (i = 0; i < INSTRUCT_MEM_SIZE; i++){		
        linememory[i].allocated = 1;
        linememory[i].line = "none";
    }

    for (i = 0; i < FRAME_STORE_SIZE; i++){		
        framememory[i].allocated = 1;
        framememory[i].value = -1;
    }
}

// Set key value pair
void mem_set_value(char *var_in, char *value_in) {
    int i;

    for (i = 0; i < MEM_SIZE; i++){
        if (strcmp(shellmemory[i].var, var_in) == 0){
            shellmemory[i].value = strdup(value_in);
            return;
        } 
    }

    //Value does not exist, need to find a free spot.
    for (i = 0; i < MEM_SIZE; i++){
        if (strcmp(shellmemory[i].var, "none") == 0){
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

    for (i = 0; i < MEM_SIZE; i++){
        if (strcmp(shellmemory[i].var, var_in) == 0){
            return strdup(shellmemory[i].value);
        } 
    }
    return "Variable does not exist";
}

void free_line(size_t index) {
    free(linememory[index].line);
    linememory[index].allocated = 1;
    linememory[index].line = NULL;
}

const char *get_line(size_t index) {
    if (linememory[index].allocated) {
        return linememory[index].line;
    } else {
        return NULL;
    }
}

int allocate_line(const char *line) {
    int index = firstfree;
    while (linememory[index].allocated == 1) {
        index += 3;

        if (index >= INSTRUCT_MEM_SIZE) {
            return -1;
        }
    }

    firstfree = index;
    linememory[index].allocated = 0;
    linememory[index].line = strdup(line);
    return index;
}
