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

//PCB singly linked list
typedef struct PCB { //using uint since we only need positive numbers for the process ID
    uint32_t pid;
    uint32_t start_position;
    uint32_t length;
    uint32_t program_counter;
    int partition;

    int job_length_score;

    struct PCB *next;
} PCB;

//Instruction count tracker
typedef struct ProcessStats {
    uint32_t instructions_executed;
} ProcessStats;

//Global variables
static uint32_t next_pid = 1;
PCB *ready_queue_head = NULL;

//Function prototypes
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

//PCB function prototypes
PCB* createPcb(uint32_t start_position, int partition);
void addToReadyQueue(PCB *pcb);
void removeFromReadyQueue(PCB *pcb);
int loadScript(char *script, int partition);
int createCopy(char* script);
int executeProcess(PCB *pcb);
int executeSingleCommand(PCB *pcb);
void cleanupProcess(PCB *pcb);

//Process management prototypes
int exec(char *args[], int num_args);
int fcfs_schedule(PCB *processes[], int num_processes);
int sjf_schedule(PCB *processes[], int num_processes);
int rr_schedule(PCB *processes[], int num_processes, int steps);
int rr_schedule_with_limit(PCB *processes[], int num_processes, int steps_per_iteration, int instruction_limit);
int aging_schedule(PCB *processes[], int num_processes);
int exec_background(char *args[], int num_args, char *remaining_input);

void pcb_insertion_sort(PCB *processes[], int num_processes);

//ERRORS
int badcommand(){
    printf("Unknown Command\n");
    return 1;
}

int badcommandFileDoesNotExist(){
    printf("Bad command: File not found\n");
    return 3;
}

int badcommandspecific(char* msg) {
    printf("Bad command: %s\n", msg);
    return 1;
}

//Used for set(), concatenates the array of strings into a single one (with spaces seperating them)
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

    else if (isdigit(str1[0])) return -1;
    else if (isdigit(str2[0])) return 1;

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

//Interpret commands and their arguments
int interpreter(char* command_args[], int args_size) {
    int i;

    if (args_size < 1) {
        return badcommand();
    } 

    else if (args_size > 2 + MAX_SET_TOKENS) {
        //AN UNKNOWN COMMAND WITH >7 TOKENS SHOULD HIT YOU WITH THIS? WHY???
        return badcommandspecific("Too many tokens");
    } 

    for (i = 0; i < args_size; i++) { //terminate args at newlines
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
	    if (args_size > 2 + MAX_SET_TOKENS) return badcommandspecific("Too many tokens");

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
        if (args_size != 2) return badcommand();
        if (command_args[1][0] == '$'){
            char value[101];
            strcpy(value, mem_get_value( &(command_args[1][1]) ));

            if ( strcmp(value, "Variable does not exist") == 0 ) {
                printf("\n");

            } else printf("%s\n", value);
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
        if (args_size < 3) {
            return badcommandspecific("exec - invalid number of arguments");
        }
        
        //Check if the last argument is #
        if (strcmp(command_args[args_size - 1], "#") == 0) {
            
            //Get remaining input from the shell
            char remaining_input[MAX_USER_INPUT * MAX_SCRIPT_LINES] = "";
            char line[MAX_USER_INPUT];
            
            while (fgets(line, sizeof(line), stdin) != NULL) {
                strcat(remaining_input, line);
            }
            
            return exec_background(command_args, args_size - 1, remaining_input);
        }
        
        if (args_size > 5) {
            return badcommandspecific("exec - invalid number of arguments");
        }
        return exec(command_args, args_size);
    }

    else return badcommand();
}

//SHELL FUNCTIONS

int help() {

    //note the literal tab characters here for alignment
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
    delete_directory(BACKING_STORE_DIR);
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
    FILE *p = fopen(script, "rt");  //the program is in a file

    if (p == NULL) {
        return badcommandFileDoesNotExist();
    }

    fgets(line, MAX_USER_INPUT-1, p);
    while (1) {
        errCode = parseInput(line);	//which calls interpreter()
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
    args[2] = "FCFS"; //Doesn't really matter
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
    //dirNameVar is a variable
    if (dirNameVar[0] == '$') {
        char *dirName = dirNameVar + 1;
        char *mem_dirName = mem_get_value(dirName);
        if ((strcmp(mem_dirName, "Variable does not exist") == 0) || !(isAlphaNumeric(mem_dirName))) {
            return badcommandspecific("my_mkdir");
        }
        mkdir(mem_dirName, 0755);
        return 0;
    }

    //dirNameVar is a string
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

//Process management functions

/* PCB constructor, malloc'd (Must be freed)
*  INPUT:
*   uint32_t start_position: position in the global memory where the PCB will store its commands
*   int partition: memory partition assigned to the PCB (there can be up to 3 partitions)
*   Pointer to the newly created PCB
*/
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

/* PCB constructor, malloc'd (Must be freed)
*   Makes a shallow copy of the PCB, with program counter at 0
*  INPUT:
*   PCB* to_copy: the PCB to be copied
*   Pointer to the newly created PCB
*/
PCB* copyPCB(PCB* to_copy, int partition) {
    PCB* new_pcb = (PCB*)malloc(sizeof(PCB));
    if (new_pcb == NULL) {
        return NULL;
    }

    new_pcb->pid = next_pid++;
    new_pcb->start_position = to_copy->start_position;
    new_pcb->length = to_copy->length;
    new_pcb->program_counter = 0;
    new_pcb->partition = partition;
    new_pcb->job_length_score = new_pcb->length;
    new_pcb->next = NULL;
    return new_pcb;
} 

/* Adds a PCB to the tail of the process queue
*  INPUT:
*   PCB *pcb: pcb to be added
*/
void addToReadyQueue(PCB *pcb) {
    if (pcb == NULL) return;
    
    if (ready_queue_head == NULL) {
        ready_queue_head = pcb;
    } 
    
    else {
        PCB *current = ready_queue_head;
        while (current->next != NULL) {
            current = current->next;
        }
        current->next = pcb;
    }

    pcb->next = NULL;
}

/* Removes the specified PCB from the process queue, preserving proper links
*  If specified PCB is not in the process queue, does nothing
*  INPUT:
*   PCB *pcb: pcb to be removed
*  OUTPUT:
*   None, modifies process queue
*/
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

/* Loads a script into the global memory
*  INPUT:
*   char *script: name of the file
*   int partition: memory partition assigned to the script's PCB (there can be up to 3 partitions)
*  OUTPUT:
*   If the file failed to open: -1
*   Else: starting position of the commands in the global memory
*/
int loadScript(char *script, int partition) {
    //Creates copy in Backing Store
    if (createCopy(script) == -1) return -1;

    //Modifies path
    char copyPath[100];
    snprintf(copyPath, 100, "%s/%s", BACKING_STORE_DIR, script);

    FILE *p = fopen(copyPath, "rt");
    if (p == NULL) {
        return -1;
    }

    char line[MAX_USER_INPUT];
    int lineCount = 0;
    int start_position = 0;

    fgets(line, MAX_USER_INPUT - 1, p);
    start_position = allocate_line(line);
    lineCount++;

    while (fgets(line, MAX_USER_INPUT - 1, p) != NULL && lineCount < MAX_SCRIPT_LINES) {
        size_t len = strlen(line);
        if (len > 0 && line[len-1] == '\n') {
            line[len-1] = '\0';
        }

        allocate_line
        /*char varName[20];
        snprintf(varName, sizeof(varName), "SCRIPT_LINE_%d_%d", partition, lineCount);
        mem_set_value(varName, line);*/

        lineCount++;
    }

    script_lengths[partition] = lineCount;

    fclose(p);
    return start_position;
}

int createCopy(char* script) {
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

/* Executes the argument PCB until finished
*  INPUT:
*   PCB *pcb: pcb to be executed
*  OUTPUT:
*   If execution failed: -1
*   else: error code of the final command
*/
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

/* Executes a single command from the PCB
*  INPUT:
*   PCB *pcb: pcb to be executed
*  OUTPUT:
*   If execution failed: -1
*   else: error code of the executed command
*/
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
    }

    return errCode;
}

/* Clears the global memory occupied by a pcb before freeing it
*  INPUT:
*   PCB *pcb: pcb to be cleaned up
*  OUTPUT:
*   None
*/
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

/* EXEC COMMAND, processes an exec command and invokes the appropriate processes
*  INPUT:
*   char* args[]: Exec Command -> exec file1 [file2 file3] POLICY [#] [MT]
*   int num_args: number of arguments
*  OUTPUT:
*   error code of the executed policy
*/
int exec(char *args[], int num_args) {
    char *policy = args[num_args - 1];
    int num_programs = num_args - 2;

    if (num_programs < 1 || num_programs > 3) {
        return badcommandspecific("exec - invalid number of programs (1-3 allowed)");
    }

    if (strcmp(policy, "FCFS") != 0 && strcmp(policy, "SJF") != 0 && 
        strcmp(policy, "RR") != 0 && strcmp(policy, "RR30") != 0 && 
        strcmp(policy, "AGING") != 0) {
        return badcommandspecific("exec - unsupported scheduling policy");
    }

    PCB **processes = malloc(num_programs * sizeof(PCB *));
    if (processes == NULL) {
        return badcommandspecific("exec - failed to allocate memory for processes");
    }

    for (int i = 0; i < MAX_SCRIPTS; i++) {
        script_lengths[i] = 0;
    }

    ready_queue_head = NULL;

    for (int i = 0; i < num_programs; i++) {
        //Checks for duplicate program names
        int match_with = -1;    
        for (int j = 0; j < i; j++)  {
            if (strcmp(args[i], args[j]) == 0) {    
                match_with = j;
                break;
            }
        }

        //If -1, it's the first occurence of the program
        if (match_with == -1) {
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

        //If not, then grab the PCB at the index in processes and copy its base and bounds
        } else {
            processes[i] = copyPCB(processes[match_with], i);
        }

        //Makes sure the PCB has been made before adding it to the ready queue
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

    int result;
    if (strcmp(policy, "FCFS") == 0) result = fcfs_schedule(processes, num_programs);

    else if (strcmp(policy, "SJF") == 0) result = sjf_schedule(processes, num_programs);

    else if (strcmp(policy, "RR") == 0) result = rr_schedule(processes, num_programs, 2);

    else if (strcmp(policy, "RR30") == 0) result = rr_schedule(processes, num_programs, 30);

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

/* INVOKED BY EXEC: Executes programs in the process queue
*  using the first come first serve policy: executes the programs
*  in full in order 
*  INPUT:
*   PCB* processes[]: NOT USED
*   int num_processes: NOT USED
*  OUTPUT:
*   If execution failed: -1
*   else error code of final command executed
*/
int fcfs_schedule(PCB *processes[], int num_processes) {
    int errCode = 0;
    PCB *current = ready_queue_head;

    while (current != NULL) {
        errCode = executeProcess(current);
        if (errCode == -1) break;
        current = current->next;
    }

    return errCode;
}

/* INVOKED BY EXEC: Executes programs in the process queue
*  using the shortest job first policy: executes the programs
*  in full in order of their length from shortest to longest
*  INPUT:
*   PCB* processes[]: NOT USED
*   int num_processes: NOT USED
*  OUTPUT:
*   If execution failed: -1
*   else error code of final command executed
*/
int sjf_schedule(PCB *processes[], int num_processes) {
    //Sort processes by length in the queue
    pcb_insertion_sort(processes, num_processes);  
    //If sorted, SJF is the same as FCFS
    return fcfs_schedule(processes, num_processes);
}

/* INVOKED BY EXEC: Executes programs in the process queue
*  using the Round Robin policy: executes the programs
*  each for a given number of commands in order until finished
*  INPUT:
*   PCB* processes[]: NOT USED
*   int num_processes: NOT USED
*   int steps: amount of commands executed before moving on to next PCB
*  OUTPUT:
*   If execution failed: -1
*   else error code of final command executed
*/
int rr_schedule(PCB *processes[], int num_processes, int steps) {
    int errCode = 0;
    PCB *current = ready_queue_head;
    int completed_processes = 0;
    
    if (current == NULL) return 0;
    
    while (completed_processes < num_processes && errCode != -1) {
        if (current->program_counter < current->length) {
            for (int i = 0; i < steps && current->program_counter < current->length; i++) {
                errCode = executeSingleCommand(current);
                if (errCode == -1) break;
            }
            
            //Check if process has completed
            if (current->program_counter >= current->length) {
                completed_processes++;
            }
        }
        
        //Simulates Closed Cycle
        if (current->next == NULL) current = ready_queue_head;
        else current = current->next;
    }
    
    return errCode;
}

/* INVOKED BY EXEC: Executes programs in the process queue
*  using the Round Robin 30 policy: executes the programs
*  each for a given number of commands in order until intruction
*  limit is reached.
*  INPUT:
*   PCB* processes[]: NOT USED
*   int num_processes: NOT USED
*   int steps_per_iteration: amount of commands executed before 
*   moving on to next PCB
*   int instruction_limit: maximum amount of commands per PCB
*  OUTPUT:
*   If execution failed: -1
*   else error code of final command executed
*/
int rr_schedule_with_limit(PCB *processes[], int num_processes, int steps_per_iteration, int instruction_limit) {
    int errCode = 0;
    PCB *current = ready_queue_head;
    ProcessStats *stats = calloc(num_processes, sizeof(ProcessStats));
    if (!stats) return -1;
    
    while (current != NULL) {
        //Find process index
        int proc_i = 0;
        for (; proc_i < num_processes; proc_i++) {
            if (processes[proc_i] == current) break;
        }
        
        //Check if process has reached its instruction limit
        if (stats[proc_i].instructions_executed >= instruction_limit) {
            if (current->next == NULL) break;
            current = current->next;
            continue;
        }
        
        //Execute up to steps_per_iteration steps, while respecting instruction limit
        int steps_remaining = instruction_limit - stats[proc_i].instructions_executed;
        int steps_to_execute = (steps_per_iteration < steps_remaining) ? steps_per_iteration : steps_remaining;
        
        for (int i = 0; i < steps_to_execute && current->program_counter < current->length; i++) {
            errCode = executeSingleCommand(current);
            if (errCode == -1) {
                free(stats);
                return errCode;
            }
            stats[proc_i].instructions_executed++;
        }
        
        //Check if all processes have reached instruction limit
        int all_at_limit = 1;
        for (int i = 0; i < num_processes; i++) {
            if (stats[i].instructions_executed < instruction_limit) {
                all_at_limit = 0;
                break;
            }
        }
        if (all_at_limit) break;
        
        //Move to next process
        if (current->next == NULL) current = ready_queue_head;
        else current = current->next;
    }
    
    free(stats);
    return errCode;
}

/* INVOKED BY EXEC: Executes programs in the process queue
*  using the first come first serve policy: executes the programs
*  in full in order 
*  INPUT:
*   PCB* processes[]: NOT USED
*   int num_processes: NOT USED
*  OUTPUT:
*   If execution failed: -1
*   else error code of final command executed
*/
int aging_schedule(PCB *processes[], int num_processes) {
    int errCode = 0;
    int completed_processes = 0;

    while (completed_processes < num_processes) {
        //SORTS PROCESSES
        for (int i = completed_processes; i < num_processes - 1; i++) {
            int min = i;

            for (int j = i + 1; j < num_processes; j++) {
                if (processes[min]->job_length_score > processes[j]->job_length_score) min = j;
            }

            if (i != min) {
                PCB *temp = processes[i];
                processes[i] = processes[min];
                processes[min] = temp;
            }
        }

        //Executes head of array (lowest score post-sorting)
        int executed = completed_processes;
        errCode = executeSingleCommand(processes[executed]);
        if (errCode == -1) break;
        else if (errCode == 2 || processes[executed]->program_counter >= processes[executed]->length) {
            completed_processes++;
        }

        //Aging
        for (int i = executed + 1; i < num_processes; i++) {
            if (processes[i]->job_length_score > 0) {
                processes[i]->job_length_score--;
            }
        }
    }

    return errCode;
}

/* Sorts the PCBs in ascending order of their length using insertion sort
*  INPUT:
*   PCB* processes[]: Array of PCBs
*   int num_processes: length of processes[]
*  OUTPUT:
*   None, modifies the array and the process queue to both be sorted
*/
void pcb_insertion_sort(PCB *processes[], int num_processes) {
    // Sort array by length (InsertionSort)
    for (int i = 0; i < num_processes - 1; i++) {
        int min = i;
        for (int j = i; j < num_processes; j++) {
            if (processes[min]->job_length_score > processes[j]->job_length_score) min = j;
        }

        if (i == min) continue;

        //Swap
        PCB *temp = processes[i];
        processes[i] = processes[min];
        processes[min] = temp;
    }

    // Update linked list pointers based on sorted array
    for (int i = 0; i < num_processes - 1; i++) {
        processes[i]->next = processes[i+1];
    }

    processes[num_processes-1]->next = NULL;
    ready_queue_head = processes[0];
}

/* Exec in background mode (Does input validation and file loading)
*  INPUT:
*   char *args[]: command line exec command
*   int num_args: length of the exec command
*   char *remaining_input: the rest of the program after the exec in background mode
*  OUTPUT:
*   If execution failed: -1
*   Else: error code of the final executed command
*/

int exec_background(char *args[], int num_args, char *remaining_input) {
    char *policy = args[num_args - 1];
    int num_programs = num_args - 2;

    if (num_programs < 1 || num_programs > 3) {
        return badcommandspecific("exec - invalid number of programs (1-3 allowed)");
    }

    if (strcmp(policy, "FCFS") != 0 && strcmp(policy, "SJF") != 0 && 
        strcmp(policy, "RR") != 0 && strcmp(policy, "RR30") != 0 && 
        strcmp(policy, "AGING") != 0) {
        return badcommandspecific("exec - unsupported scheduling policy");
    }

    //Allocate memory for pcbs
    PCB **background_processes = malloc(num_programs * sizeof(PCB *));
    if (background_processes == NULL) {
        return badcommandspecific("exec - failed to allocate memory for processes");
    }

    //Check for duplicate program names
    for (int i = 1; i <= num_programs; i++) {
        for (int j = i + 1; j <= num_programs; j++) {
            if (strcmp(args[i], args[j]) == 0) {
                free(background_processes);
                return badcommandspecific("exec - duplicate program names not allowed");
            }
        }
    }

    //Initialize script lengths array
    for (int i = 0; i < MAX_SCRIPTS; i++) {
        script_lengths[i] = 0;
    }

    //Initialize and load all processes
    ready_queue_head = NULL;
    for (int i = 0; i < num_programs; i++) {
        int start_position = loadScript(args[i + 1], i);
        if (start_position < 0) {
            //Cleanup on error
            for (int j = 0; j < i; j++) {
                if (background_processes[j] != NULL) {
                    cleanupProcess(background_processes[j]);
                }
            }
            free(background_processes);
            return badcommandFileDoesNotExist();
        }

        //Create and add process to ready queue
        background_processes[i] = createPcb(start_position, i);
        if (background_processes[i] == NULL) {
            //Cleanup on error
            for (int j = 0; j < i; j++) {
                if (background_processes[j] != NULL) {
                    cleanupProcess(background_processes[j]);
                }
            }
            free(background_processes);
            return badcommandspecific("exec - failed to create PCB");
        }

        addToReadyQueue(background_processes[i]);
    }

    //Process remaining input commands
    char *input_copy = strdup(remaining_input);
    char *current_pos = input_copy;
    char line[MAX_USER_INPUT];
    int line_pos = 0;
    int errCode = 0;
    
    //Parse and execute each line of input
    while (*current_pos != '\0') {
        //Extract next line
        line_pos = 0;
        while (*current_pos != '\0' && *current_pos != '\n') {
            line[line_pos++] = *current_pos++;
        }

        if (*current_pos == '\n') {
            current_pos++;
        }

        line[line_pos] = '\0';

        //Trim leading whitespace
        char *trimmed = line;
        while (*trimmed == ' ' || *trimmed == '\t') trimmed++;
        if (strlen(trimmed) == 0) {
            continue;
        }

        //Parse command arguments
        char command_copy[MAX_USER_INPUT];
        strcpy(command_copy, trimmed);

        char *command_args[MAX_ARGS_SIZE];
        int token_count = 0;
        char *saveptr;
        char *token = strtok_r(command_copy, " \t", &saveptr);
        
        while (token != NULL && token_count < MAX_ARGS_SIZE) {
            command_args[token_count] = strdup(token);
            token_count++;
            token = strtok_r(NULL, " \t", &saveptr);
        }

        //Handle nested exec commands
        if (token_count > 0 && strcmp(command_args[0], "exec") == 0) {
            if (strcmp(policy, "FCFS") == 0) {
                errCode = fcfs_schedule(background_processes, num_programs);
            } 

            else if (strcmp(policy, "SJF") == 0) {
                errCode = sjf_schedule(background_processes, num_programs);
            } 

            else if (strcmp(policy, "RR") == 0) {
                errCode = rr_schedule(background_processes, num_programs, 2);
            } 

            else if (strcmp(policy, "RR30") == 0) {
                errCode = rr_schedule_with_limit(background_processes, num_programs, 30, 30);
            } 

            else if (strcmp(policy, "AGING") == 0) {
                errCode = aging_schedule(background_processes, num_programs);
            }

            //Cleanup and handle errors
            if (errCode == -1) {
                for (int i = 0; i < num_programs; i++) {
                    if (background_processes[i] != NULL) {
                        cleanupProcess(background_processes[i]);
                    }
                }
                for (int i = 0; i < token_count; i++) {
                    free(command_args[i]);
                }
                free(background_processes);
                free(input_copy);
                return errCode;
            }

            //Clean up current processes
            for (int i = 0; i < num_programs; i++) {
                if (background_processes[i] != NULL) {
                    cleanupProcess(background_processes[i]);
                }
            }
            free(background_processes);

            //Execute nested exec command
            errCode = exec(command_args, token_count);
            
            //Final cleanup
            for (int i = 0; i < token_count; i++) {
                free(command_args[i]);
            }
            free(input_copy);
            return errCode;
        }

        //Parse and execute other commands
        errCode = parseInput(trimmed);
        if (errCode == -1) {
            //Cleanup on error
            for (int i = 0; i < num_programs; i++) {
                if (background_processes[i] != NULL) {
                    cleanupProcess(background_processes[i]);
                }
            }
            for (int i = 0; i < token_count; i++) {
                free(command_args[i]);
            }
            free(background_processes);
            free(input_copy);
            return errCode;
        }

        //Free command arguments
        for (int i = 0; i < token_count; i++) {
            free(command_args[i]);
        }
    }

    //Execute remaining background processes with original policy
    if (strcmp(policy, "FCFS") == 0) {
        errCode = fcfs_schedule(background_processes, num_programs);
    } 

    else if (strcmp(policy, "SJF") == 0) {
        errCode = sjf_schedule(background_processes, num_programs);
    } 

    else if (strcmp(policy, "RR") == 0) {
        errCode = rr_schedule(background_processes, num_programs, 2);
    } 

    else if (strcmp(policy, "RR30") == 0) {
        errCode = rr_schedule_with_limit(background_processes, num_programs, 30, 30);
    } 
    
    else if (strcmp(policy, "AGING") == 0) {
        errCode = aging_schedule(background_processes, num_programs);
    }

    for (int i = 0; i < num_programs; i++) {
        if (background_processes[i] != NULL) {
            cleanupProcess(background_processes[i]);
        }
    }

    // Free all processes and shell input
    free(background_processes);
    free(input_copy);

    return errCode;
}

    