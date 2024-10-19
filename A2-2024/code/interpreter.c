#include <stdio.h>
#include <stdlib.h>
#include <string.h> 
#include <dirent.h>
#include <ctype.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdint.h>
#include "shellmemory.h"
#include "shell.h"

#define MAX_ARGS_SIZE 5
#define MAX_SET_TOKENS 5
#define MAX_SCRIPT_LINES 100
#define SHELL_MEMORY_SIZE 1000

// PCB singly linked list
typedef struct PCB { //using uint since we only need positive numbers for the process ID
    uint32_t pid;
    uint32_t start_position;
    uint32_t length;
    uint32_t program_counter;
    struct PCB *next;
} PCB;

// Global variables
static uint32_t next_pid = 1;
PCB *ready_queue_head = NULL;

// Function prototypes
int badcommand();
int badcommandFileDoesNotExist();
int help();
int quit();
int set(char* var, char* value);
int print(char* var);
int _run(char* script);
int run(char* script);
int my_ls();
int my_mkdir(char* dirNameVar);
int my_touch(char* fileName);
int my_cd(char* dirName);

// PCB function prototypes
PCB* createPcb(uint32_t start_position, uint32_t length);
void addToReadyQueue(PCB *pcb);
void removeFromReadyQueue(PCB *pcb);
int loadScript(char *script);
int executeProcess(PCB *pcb);
void cleanupProcess(PCB *pcb);

// ERRORS
int badcommand(){
    printf("Unknown Command\n");
    return 1;
}

// For run command only
int badcommandFileDoesNotExist(){
    printf("Bad command: File not found\n");
    return 3;
}

//FUNCTIONS I'VE ADDED
int badcommandspecific(char* msg) {
    printf("Bad command: %s\n", msg);
    return 1;
}

char* ConcatArray(int start, char* str_array[], int length) {
    char* fullString = (char*)malloc(101 * sizeof(char));
    strcpy(fullString, str_array[start]);
    for (int i = start + 1; i < length; i++) {
        strcat(fullString, " ");
        strcat(fullString, str_array[i]);
    }

    return fullString;
}

int compareNames(const struct dirent **a, const struct dirent **b) {
    const char *str1 = (*a)->d_name;
    const char *str2 = (*b)->d_name;

    if (isdigit(str1[0]) && isdigit(str2[0])) {
        return strcmp(str1, str2);
    }

    else if (isdigit(str1[0])) {
        return -1;
    }

    else if (isdigit(str2[0])) {
        return 1;
    }

    int caseInsensitiveCompare = strcasecmp(str1, str2);
    if (caseInsensitiveCompare != 0) {
        return caseInsensitiveCompare;
    }

    return strcmp(str1, str2);
}

int filterHiddenNames(const struct dirent *dirent) {
    return dirent->d_name[0] != '.';
}

int isAlphaNumeric(const char *str) {
    while (*str) {
        if (!isalnum((unsigned char)*str)) {
            return 0; //false
        }
        str++;
    }
    return 1; //true
}

// Interpret commands and their arguments
int interpreter(char* command_args[], int args_size) {
    int i;

    if (args_size < 1) {
        return badcommand();
    } 

    else if (args_size > 2 + MAX_SET_TOKENS) {
        return badcommandspecific("Too many tokens");
    } 

    for (i = 0; i < args_size; i++) { // terminate args at newlines
        command_args[i][strcspn(command_args[i], "\r\n")] = 0;
    }

    if (strcmp(command_args[0], "help") == 0){
        //help
        if (args_size != 1) return badcommand();
        return help();
    } 

    else if (strcmp(command_args[0], "quit") == 0) {
        //quit
        if (args_size != 1) return badcommand();
        return quit();

    } 

    else if (strcmp(command_args[0], "set") == 0) {
        //set
        if (args_size < 3) return badcommand();	
	    if (args_size > 2 + MAX_SET_TOKENS) return badcommandspecific("Too many tokens"); //AN UNKNOWN COMMAND WITH >7 TOKENS SHOULD HIT YOU WITH THIS? WHY???

	    //Concatenating the tokens as a single string to avoid modifying set() for now!
	    char* full_string = ConcatArray(2, command_args, args_size);
	    int errorCode = set(command_args[1], full_string);
	    free((void*)full_string);
	    return errorCode;
    }

    else if (strcmp(command_args[0], "print") == 0) {
        if (args_size != 2) return badcommand();
        return print(command_args[1]);
    
    }

    else if (strcmp(command_args[0], "_run") == 0) {
        if (args_size != 2) return badcommand();
        return _run(command_args[1]); 
    }

    else if (strcmp(command_args[0], "run") == 0) {
        if (args_size != 2) return badcommand();
        return run(command_args[1]);
    }

    else if (strcmp(command_args[0], "echo") == 0) { 
        //If Variable (This code is really messy, look to clean this up later)
        if (args_size != 2) return badcommand();
        if (command_args[1][0] == '$'){
            char value[101];
            strcpy(value, mem_get_value( &(command_args[1][1]) ));

            if ( strcmp(value, "Variable does not exist") == 0 ) printf("\n"); 
            else printf("%s\n", value);
        } 
        else printf("%s\n", command_args[1]); 
    }

    else if (strcmp(command_args[0], "my_ls") == 0) {
        if (args_size != 1) return badcommand();
        return my_ls();
    }

    else if (strcmp(command_args[0], "my_mkdir") == 0) {
        if (args_size != 2) return badcommand();
        return my_mkdir(command_args[1]);
    }

    else if (strcmp(command_args[0], "my_touch") == 0) {
        if (args_size != 2) return badcommand();
        return my_touch(command_args[1]);
    }

    else if (strcmp(command_args[0], "my_cd") == 0) {
        if (args_size != 2) return badcommand();
        return my_cd(command_args[1]);
    }

    else return badcommand();
}

// SHELL FUNCTIONS

int help() {

    // note the literal tab characters here for alignment
    char help_string[] = "COMMAND			DESCRIPTION\n \
help			Displays all the commands\n \
quit			Exits / terminates the shell with “Bye!”\n \
set VAR STRING		Assigns a value to shell memory\n \
print VAR		Displays the STRING assigned to VAR\n \
run SCRIPT.TXT		Executes the file SCRIPT.TXT\n";

    printf("%s\n", help_string);
    return 0;
}

int quit() {
    printf("Bye!");
    exit(0);
}

int set(char *var, char *value) {
    char *link = "=";

    /* PART 1: You might want to write code that looks something like this.
         You should look up documentation for strcpy and strcat.

    char buffer[MAX_USER_INPUT];
    strcpy(buffer, var);
    strcat(buffer, link);
    strcat(buffer, value);
    */

    mem_set_value(var, value);

    return 0;
}

int print(char *var) {
    printf("%s\n", mem_get_value(var)); 
    return 0;
}

int _run(char *script) {
    int errCode = 0;
    char line[MAX_USER_INPUT];
    FILE *p = fopen(script, "rt");  // the program is in a file

    if (p == NULL) {
        return badcommandFileDoesNotExist();
    }

    fgets(line, MAX_USER_INPUT-1, p);
    while (1) {
        errCode = parseInput(line);	// which calls interpreter()
        memset(line, 0, sizeof(line));

        if (feof(p)) {
            break;
        }
        fgets(line, MAX_USER_INPUT-1, p);
    }

    fclose(p);

    return errCode;
}

int run(char *script) {
    int start_position = loadScript(script);
    if (start_position < 0) {
        return badcommandFileDoesNotExist();
    }

    PCB *pcb = createPcb(start_position, MAX_SCRIPT_LINES);
    addToReadyQueue(pcb);

    int errCode = executeProcess(pcb);

    cleanupProcess(pcb);
    return errCode;
}

int my_ls() {
    struct dirent **fileList;
    int count;

    count = scandir(".", &fileList, filterHiddenNames, compareNames);

    if (count < 0) {
        printf("Could not open current directory\n");
        return 1;
    }

    for (int i = 0; i < count; i++) {
        printf("%s\n", fileList[i]->d_name);
        free(fileList[i]);
    }

    free(fileList);

    return 0;
}

int my_mkdir(char *dirNameVar) {
    // dirNameVar is a variable
    if (dirNameVar[0] == '$') {
        char *dirName = dirNameVar + 1;
        char *mem_dirName = mem_get_value(dirName);
        if ((strcmp(mem_dirName, "Variable does not exist") == 0) || !(isAlphaNumeric(mem_dirName))) {
            return badcommandspecific("my_mkdir");
        }
        mkdir(mem_dirName, 0755);
        return 0;
    }
    // dirNameVar is a string
    if (!isAlphaNumeric(dirNameVar)) {
        return badcommandspecific("my_mkdir");
    }
    mkdir(dirNameVar, 0755);
    return 0;
}

int my_touch(char *fileName) {
    if (!isAlphaNumeric(fileName)) {
        return badcommandspecific("my_touch");
    }
    FILE *newFile = fopen(fileName, "w");
    if (newFile == NULL) {
        return badcommandspecific("my_touch");
    }
    return 0;
}

int my_cd(char *dirName) {
    if (!isAlphaNumeric(dirName)) {
        return badcommandspecific("my_cd");
    }
    if (chdir(dirName) != 0) return badcommandspecific("my_cd");
    return 0;
}

// Process management functions
PCB* createPcb(uint32_t start_position, uint32_t length) {
    PCB* new_pcb = (PCB*)malloc(sizeof(PCB));
    if (new_pcb == NULL) {
        return NULL;
    }
    new_pcb->pid = next_pid++;
    new_pcb->start_position = start_position;
    new_pcb->length = length;
    new_pcb->program_counter = 0;
    new_pcb->next = NULL;
    return new_pcb;
}

void addToReadyQueue(PCB *pcb) {
    if (ready_queue_head == NULL) {
        ready_queue_head = pcb;
    } else {
        PCB *current = ready_queue_head;
        while (current->next != NULL) {
            current = current->next;
        }
        current->next = pcb;
    }
}

void removeFromReadyQueue(PCB *pcb) {
    if (ready_queue_head == pcb) {
        ready_queue_head = pcb->next;
    } else {
        PCB *current = ready_queue_head;
        while (current->next != pcb) {
            current = current->next;
        }
        current->next = pcb->next;
    }
}

int loadScript(char *script) {
    FILE *p = fopen(script, "rt");
    if (p == NULL) {
        return -1;
    }

    char line[MAX_USER_INPUT];
    int lineCount = 0;
    int start_position = SHELL_MEMORY_SIZE - MAX_SCRIPT_LINES;

    while (fgets(line, MAX_USER_INPUT-1, p) != NULL && lineCount < MAX_SCRIPT_LINES) {
        line[strcspn(line, "\n")] = 0;
        
        char varName[20];
        snprintf(varName, sizeof(varName), "SCRIPT_LINE_%d", start_position + lineCount);
        mem_set_value(varName, line);
        
        lineCount++;
    }

    fclose(p);
    return start_position;
}


int executeProcess(PCB *pcb) {
    int errCode = 0;
    char varName[20];
    char *scriptLine;

    while (pcb->program_counter < pcb->length) {
        snprintf(varName, sizeof(varName), "SCRIPT_LINE_%d", pcb->start_position + pcb->program_counter);
        scriptLine = mem_get_value(varName);
        
        if (strcmp(scriptLine, "Variable does not exist") != 0) {
            errCode = parseInput(scriptLine);
            if (errCode == -1) {
                return errCode;
            }
        }
        
        pcb->program_counter++;
    }

    return errCode;
}

void cleanupProcess(PCB *pcb) {
    if (pcb == NULL) {
        return;
    }

    for (uint32_t i = 0; i < pcb->length; i++) {
        char varName[20];
        snprintf(varName, sizeof(varName), "SCRIPT_LINE_%d", pcb->start_position + i);
        mem_set_value(varName, "none");
    }
    removeFromReadyQueue(pcb);
    free(pcb);
}
