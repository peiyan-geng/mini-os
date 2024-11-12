#include <stdio.h>
#include <stdlib.h>
#include <string.h> 
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include "shell.h"
#include "interpreter.h"
#include "shellmemory.h"

#define BACKING_STORE_DIR "backing_store"

int parseInput(char ui[]);
void delete_directory(const char *path);

// Start of everything
int main(int argc, char *argv[]) {
    delete_directory(BACKING_STORE_DIR);    //Deletes previous backing store if present
    mkdir(BACKING_STORE_DIR, 0755);         //Initializes backing store

    printf("Shell version 1.3 created September 2024\n");
    // help();

    char prompt = '$';  				// Shell prompt
    char userInput[MAX_USER_INPUT];		// user's input stored here
    int errorCode = 0;					// zero means no error, default

    //init user input
    for (int i = 0; i < MAX_USER_INPUT; i++) {
        userInput[i] = '\0';
    }

    //init shell memory
    mem_init();
    while (1) {						
        if (isatty(STDIN_FILENO)) printf("%c ", prompt);
        if (fgets(userInput, MAX_USER_INPUT-1, stdin) == NULL) {
	    freopen("/dev/tty", "r", stdin);
	    continue;
        }

	    char command[101];
        char* token = strtok(userInput, ";");
	    while (token != NULL) {
	        strcpy(command, token);

            errorCode = parseInput(command);
            if (errorCode == -1) exit(99);	// ignore all other errors
        
            token = strtok(NULL, ";");
	    }

        memset(userInput, 0, sizeof(userInput));
    }

    return 0;
}

int wordEnding(char c) {
    // You may want to add ';' to this at some point,
    // or you may want to find a different way to implement chains.
    return c == '\0' || c == '\n' || c == ' ';
}

int parseInput(char inp[]) {
    char tmp[200], *words[100];                            
    int ix = 0, w = 0;
    int wordlen;
    int errorCode;
    for (ix = 0; inp[ix] == ' ' && ix < 1000; ix++); // skip white spaces
    while (inp[ix] != '\n' && inp[ix] != '\0' && ix < 1000) {
        // extract a word
        for (wordlen = 0; !wordEnding(inp[ix]) && ix < 1000; ix++, wordlen++) {
            tmp[wordlen] = inp[ix];                        
        }
        tmp[wordlen] = '\0';
        words[w] = strdup(tmp);
        w++;
        if (inp[ix] == '\0') break;
        ix++; 
    }
    errorCode = interpreter(words, w);
    return errorCode;
}

void delete_directory(const char *path) {
    DIR *dir = opendir(path);
    if (!dir) return;

    struct dirent *entry;
    char file_path[1024];

    // Iterate over all files and directories within the directory
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        snprintf(file_path, sizeof(file_path), "%s/%s", path, entry->d_name);

        if (entry->d_type == DT_DIR) {
            // If the entry is a directory, recursively delete it
            delete_directory(file_path);
        } else {
            // If the entry is a file, delete it
            remove(file_path);
        }
    }

    closedir(dir);
    rmdir(path);
}