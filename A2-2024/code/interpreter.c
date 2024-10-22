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
#define SCRIPT_MEMORY_PARTITION_SIZE 1000
#define SHELL_MEMORY_SIZE 1000
#define MAX_SCRIPTS 3
int script_lengths[MAX_SCRIPTS];

// PCB singly linked list
typedef struct PCB { //using uint since we only need positive numbers for the process ID
    uint32_t pid;
    uint32_t start_position;
    uint32_t length;
    uint32_t program_counter;
    int partition;

    int job_length_score;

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
PCB* createPcb(uint32_t start_position, int partition);
void addToReadyQueue(PCB *pcb);
void removeFromReadyQueue(PCB *pcb);
int loadScript(char *script, int partition);
int executeProcess(PCB *pcb);
int executeSingleCommand(PCB *pcb);
void cleanupProcess(PCB *pcb);

// Process management prototypes
int exec(char *args[], int num_args);
int fcfs_schedule(PCB *processes[], int num_processes);
int sjf_schedule(PCB *processes[], int num_processes);
int rr_schedule(PCB *processes[], int num_processes, int steps);
int aging_schedule(PCB *processes[], int num_processes);

void pcb_insertion_sort(PCB *processes[], int num_processes);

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

    else if (strcmp(command_args[0], "exec") == 0) {
        if (args_size < 3 || args_size > 5) {
            return badcommandspecific("exec - invalid number of arguments");
        }
        return exec(command_args, args_size);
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
    char *args[3];
    args[0] = "exec";
    args[1] = script;
    args[2] = "FCFS"; // Doesn't really matter

    return exec(args, 3);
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
PCB* createPcb(uint32_t start_position, int partition) {
    PCB* new_pcb = (PCB*)malloc(sizeof(PCB));
    if (new_pcb == NULL) {
        return NULL;
    }
    new_pcb->pid = next_pid++;
    new_pcb->start_position = start_position;
    new_pcb->length = script_lengths[partition];
    new_pcb->program_counter = 0;
    new_pcb->partition = partition;
    new_pcb->job_length_score = new_pcb->length;
    new_pcb->next = NULL;
    return new_pcb;
}

void addToReadyQueue(PCB *pcb) {
    if (pcb == NULL) return;
    
    if (ready_queue_head == NULL) {
        ready_queue_head = pcb;
    } else {
        PCB *current = ready_queue_head;
        while (current->next != NULL) {
            current = current->next;
        }
        current->next = pcb;
    }
    pcb->next = NULL;
}

void removeFromReadyQueue(PCB *pcb) {
    if (pcb == NULL || ready_queue_head == NULL) return;

    if (ready_queue_head == pcb) {
        ready_queue_head = ready_queue_head->next;
        return;
    }

    PCB *current = ready_queue_head;
    while (current->next != NULL && current->next != pcb) {
        current = current->next;
    }

    if (current->next == pcb) {
        current->next = pcb->next;
    }
}

int loadScript(char *script, int partition) {
    FILE *p = fopen(script, "rt");
    if (p == NULL) {
        return -1;
    }

    char line[MAX_USER_INPUT];
    int lineCount = 0;
    int start_position = partition * SCRIPT_MEMORY_PARTITION_SIZE;

    while (fgets(line, MAX_USER_INPUT - 1, p) != NULL && lineCount < MAX_SCRIPT_LINES) {
        size_t len = strlen(line);
        if (len > 0 && line[len-1] == '\n') {
            line[len-1] = '\0';
        }

        char varName[20];
        snprintf(varName, sizeof(varName), "SCRIPT_LINE_%d_%d", partition, lineCount);
        mem_set_value(varName, line);

        lineCount++;
    }

    script_lengths[partition] = lineCount;

    fclose(p);
    return start_position;
}

int executeProcess(PCB *pcb) {
    int errCode = 0;
    char varName[20];
    char *scriptLine;

    while (pcb->program_counter < pcb->length) {
        snprintf(varName, sizeof(varName), "SCRIPT_LINE_%d_%d", pcb->partition, pcb->program_counter);
        scriptLine = mem_get_value(varName);

        if (strcmp(scriptLine, "Variable does not exist") == 0) {
            break;
        }

        if (strlen(scriptLine) > 0) {
            errCode = parseInput(scriptLine);
            if (errCode == -1) {
                return errCode;
            }
        }

        pcb->program_counter++;
    }

    return errCode;
}

//@NEW
int executeSingleCommand(PCB *pcb) {
    int errCode = 0;
    char varName[20];
    char *scriptLine;

    if (pcb->program_counter >= pcb->length) return 2;

    snprintf(varName, sizeof(varName), "SCRIPT_LINE_%d_%d", pcb->partition, pcb->program_counter);
    scriptLine = mem_get_value(varName);

    if (strcmp(scriptLine, "Variable does not exist") == 0) {
        return 1;
    }

    if (strlen(scriptLine) > 0) {
        errCode = parseInput(scriptLine);
        pcb->program_counter++;
        return errCode;
    }
}

void cleanupProcess(PCB *pcb) {
    if (pcb == NULL) {
        return;
    }

    for (uint32_t i = 0; i < pcb->length; i++) {
        char varName[20];
        snprintf(varName, sizeof(varName), "SCRIPT_LINE_%d_%d", pcb->partition, i);
        mem_set_value(varName, "");
    }

    removeFromReadyQueue(pcb);
    free(pcb);
}

int exec(char *args[], int num_args) {
    char *policy = args[num_args - 1];
    int num_programs = num_args - 2;

    if (num_programs < 1 || num_programs > 3) {
        return badcommandspecific("exec - invalid number of programs (1-3 allowed)");
    }

    if (strcmp(policy, "FCFS") != 0 && strcmp(policy, "SJF") != 0 && strcmp(policy, "RR") != 0 && strcmp(policy, "AGING") != 0) {
        return badcommandspecific("exec - unsupported scheduling policy");
    }

    PCB **processes = malloc(num_programs * sizeof(PCB *));
    if (processes == NULL) {
        return badcommandspecific("exec - failed to allocate memory for processes");
    }

    for (int i = 1; i <= num_programs; i++) {
        for (int j = i + 1; j <= num_programs; j++) {
            if (strcmp(args[i], args[j]) == 0) {
                free(processes);
                return badcommandspecific("exec - duplicate program names not allowed");
            }
        }
    }

    for (int i = 0; i < MAX_SCRIPTS; i++) {
        script_lengths[i] = 0;
    }

    ready_queue_head = NULL;

    for (int i = 0; i < num_programs; i++) {
        int start_position = loadScript(args[i + 1], i);
        if (start_position < 0) {
            for (int j = 0; j < i; j++) {
                if (processes[j] != NULL) {
                    cleanupProcess(processes[j]);
                }
            }
            free(processes);
            return badcommandFileDoesNotExist();
        }

        processes[i] = createPcb(start_position, i);
        if (processes[i] == NULL) {
            for (int j = 0; j < i; j++) {
                if (processes[j] != NULL) {
                    cleanupProcess(processes[j]);
                }
            }
            free(processes);
            return badcommandspecific("exec - failed to create PCB");
        }

        addToReadyQueue(processes[i]);
    }


    //Arguably bad because it forces us to check the result twice, but might be necessary to throw error early
    //Could avoid this problem by using a switch case, but that would require storing the comparison as a char/int up top
    int result;
    if (strcmp(policy, "FCFS") == 0) result = fcfs_schedule(processes, num_programs);
    else if (strcmp(policy, "SJF") == 0) result = sjf_schedule(processes, num_programs);
    else if (strcmp(policy, "RR") == 0) result = rr_schedule(processes, num_programs, 2);
    else if (strcmp(policy, "AGING") == 0) result = aging_schedule(processes, num_programs);

    PCB *current = ready_queue_head;
    while (current != NULL) {
        PCB *next = current->next;
        cleanupProcess(current);
        current = next;
    }

    free(processes);
    ready_queue_head = NULL;

    return result;
}

int fcfs_schedule(PCB *processes[], int num_processes) {
    int errCode = 0;
    PCB *current = ready_queue_head;

    while (current != NULL) {
        errCode = executeProcess(current);
        if (errCode == -1) {
            break;
        }
        current = current->next;
    }

    return errCode;
}

int sjf_schedule(PCB *processes[], int num_processes) {
    pcb_insertion_sort(processes, num_processes);
    return fcfs_schedule(processes, num_processes);
}

int rr_schedule(PCB *processes[], int num_processes, int steps) {
    int errCode = 0;
    PCB *current = ready_queue_head;
    char amountDone = 0;

    if (current == NULL) return 0;

    while (amountDone < num_processes && errCode != -1) {
        if (current->program_counter <= current->length) {
            for (int i = 0; i < steps; i++) {
                //Might be inefficient if steps is very large, but it should be 2 (at most 1 redundant call)
                //Maybe improve for rr30? Dunno
                if (executeSingleCommand(current) == -1) break; 
            }
            
            if (current->program_counter <= current->length) amountDone++;
        }
        
        //Simulates Closed Cycle
        if (current->next == NULL) current = ready_queue_head;
        else current = current->next;
    }

    return errCode;
}

int aging_schedule(PCB *processes[], int num_processes) {
    int errCode = 0;

    //Finds Max Head
    int max = 0;
    for (int i = 1; i < num_processes; i++) {
        if (processes[i]->job_length_score > processes[max]->job_length_score) max = i;
    }
    int current = max; //likely redundant, but makes it clearer. Swap out top part for just current maybe?

    while (num_processes > 0) {
        errCode = executeSingleCommand(processes[current]);
        if (errCode == -1) break;
        else if (errCode == 2) {
            //Send the current to the last spot then "shorten" array by reducing num_processes
            num_processes--;
            PCB *temp = processes[current];
            processes[current] = processes[num_processes];
            processes[num_processes] = temp;
            current = -1;   //The aging has to happen when the task dies. Technically 
                            //it would do nothing to affect the order as it would reduce
                            //all tasks, but still
        }

        //Aging
        for (int i = 0; i < num_processes; i++) {
            if (processes[i]->job_length_score > 0 && i != current) {
                (processes[i]->job_length_score)--;
            }
        }
    }

    return errCode;
}

void pcb_insertion_sort(PCB *processes[], int num_processes) {
    for (int i = 0; i < num_processes - 1; i++) {
        int min = i;

        //FINDS MIN OF REST OF ARRAY
        for (int j = i; j < num_processes; j++) {
            if (processes[min]->length > processes[j]->length) min = j;
        }

        if (i == min) continue;

        PCB *temp = processes[i];
        processes[i] = processes[min];
        processes[min] = temp;
    }

    //PROCESSES SHOULD BE SORTED, NOW SORT SINGLY LINKED LIST
    for (int i = 0; i < num_processes - 1; i++) {
        processes[i]->next = processes[i+1];
    }

    processes[num_processes-1]->next = NULL;
    ready_queue_head = processes[0];
}