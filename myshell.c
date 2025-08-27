#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <limits.h>
#include <stddef.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include "LineParser.h"
#include <fcntl.h>
#include <sys/wait.h>
#include <errno.h> 
#include <ctype.h>

#define FREE(X) if(X) free((void*)X)

#define TERMINATED -1
#define RUNNING 1
#define SUSPENDED 0

#define HISTLEN 20

typedef struct process {
    cmdLine* cmd;              
    pid_t pid;                 
    int status;                
    struct process *next;      
} process;

process *process_list = NULL;

typedef struct historyNode {
    char *command;
    struct historyNode *next;
} historyNode;

historyNode* history_head = NULL;
historyNode* history_tail = NULL;
int history_size = 0;

void cleanExit(int status);

void addToHistory(const char* input) {
    if (!input || strlen(input) == 0 || strcmp(input, "\n") == 0) return;

    historyNode* newNode = malloc(sizeof(historyNode));
    if (!newNode) {
        perror("malloc failed in addToHistory");
        exit(1);
    }

    newNode->command = strdup(input);  
    newNode->next = NULL;

    if (history_tail == NULL) {
        history_head = history_tail = newNode;
    } else {
        history_tail->next = newNode;
        history_tail = newNode;
    }
    history_size++;

    if (history_size > HISTLEN) {
        historyNode* tmp = history_head;
        history_head = history_head->next;
        free(tmp->command);
        free(tmp);
        history_size--;
    }
}


void printHistory() {
    historyNode* curr = history_head;
    int index = 1;
    while (curr != NULL) {
        printf("%d: %s", index, curr->command);  
        curr = curr->next;
        index++;
    }
}

void freeHistory() {
    historyNode* curr = history_head;
    while (curr) {
        historyNode* next = curr->next;
        free(curr->command);
        free(curr);
        curr = next;
    }
    history_head = history_tail = NULL;
    history_size = 0;
}

char* getHistoryCommand(historyNode* head, int index) {
    int i = 0;
    historyNode* current = head;

    while (current != NULL && i < index) {
        current = current->next;
        i++;
    }
    if (current == NULL) {
        return NULL; // index out of bounds
    }
    return strdup(current->command); 
}

int debugMode = 0;

void addProcess(process** list, cmdLine* cmd, pid_t pid) {
    process *newProc = (process*) malloc(sizeof(process));
    if(!newProc){
        perror("failed to create new process");
        cleanExit(1);
    }
    newProc->cmd = cmd;
    newProc->next = *list;
    newProc->pid = pid;
    newProc->status = RUNNING;
    *list = newProc;
}

void updateProcessList(process **process_list) {
    process *curr = *process_list;
    int status;
    while (curr != NULL) {
        pid_t result = waitpid(curr->pid, &status, WNOHANG | WUNTRACED | WCONTINUED);
        if (result == -1) {
            if (errno == ECHILD) {
                // אין תהליך — נניח שהוא TERMINATED
                curr->status = TERMINATED;
            } else {
                perror("waitpid failed");
            }
        }
        
        else if (result > 0) {
            if (WIFEXITED(status) || WIFSIGNALED(status)) {
                curr->status = TERMINATED;
            } 
            else if (WIFSTOPPED(status)) {
                curr->status = SUSPENDED;
            } 
            else if (WIFCONTINUED(status)) {
                curr->status = RUNNING;
            }
        }
        curr = curr->next;
    }
}

void freeSingleCmdLine(cmdLine *pCmdLine) {
    if (!pCmdLine)
        return;

    FREE(pCmdLine->inputRedirect);
    FREE(pCmdLine->outputRedirect);

    for (int i = 0; i < pCmdLine->argCount; ++i)
        FREE(pCmdLine->arguments[i]);

    pCmdLine->next = NULL;  
    FREE(pCmdLine);
}

void printProcessList(process** process_list) {
    updateProcessList(process_list); 

    printf("INDEX\tPID\t\tSTATUS\t\tCOMMAND\n");

    process *curr = *process_list;
    process *prev = NULL;
    int index = 0;

    while (curr != NULL) {
        printf("%d\t%d\t\t", index, curr->pid);

        if (curr->status == RUNNING)
            printf("Running\t\t");
        else if (curr->status == SUSPENDED)
            printf("Suspended\t");
        else if (curr->status == TERMINATED)
            printf("Terminated\t");

        for (int i = 0; i < curr->cmd->argCount; i++) {
            printf("%s ", curr->cmd->arguments[i]);
        }
        printf("\n");

        if (curr->status == TERMINATED) {
            process *toDelete = curr;
            if (prev == NULL) {
                *process_list = curr->next;
            } else {
                prev->next = curr->next;
            }
            curr = curr->next; 
            freeSingleCmdLine(toDelete->cmd);
            free(toDelete);
        } else {
            prev = curr;
            curr = curr->next;
            index++;
        }
    }
}


void updateProcessStatus(process* process_list, int pid, int status){
    process *curr = process_list;
    while(curr != NULL){
        if(curr->pid == pid){
            curr->status = status;
            break;
        }
        curr = curr->next;
    }
}

void freeProcessList(process* process_list){
    process *curr = process_list;
    while(curr){
        //freeCmdLines(curr->cmd);
        freeSingleCmdLine(curr->cmd);
        process *next = curr->next;
        free(curr);
        curr = next;
    }
}

void executePipe(cmdLine *cmd) {
    cmdLine *cmd1 = cmd;
    cmdLine *cmd2 = cmd->next;

    if (cmd1->outputRedirect != NULL || cmd2->inputRedirect != NULL) {
        fprintf(stderr, "error: illegal redirection with pipe (outputRedirect on left or inputRedirect on right)\n");
        freeCmdLines(cmd);
        return;
    }

    int pipefd[2];
    if (pipe(pipefd) < 0) {
        perror("pipe failed");
        cleanExit(1);
    }

    pid_t child1 = fork();
    if (child1 < 0) {
        perror("fork failed");
        cleanExit(1);
    }

    if (child1 == 0) {
        // Child 1 – כותב לפייפ
        close(pipefd[0]); // סוגר את צד הקריאה

        dup2(pipefd[1], STDOUT_FILENO); // מחבר את הפלט לצינור
        close(pipefd[1]); // סגור את המקור אחרי ההפניה

        if (cmd1->inputRedirect != NULL) {
            int inFd = open(cmd1->inputRedirect, O_RDONLY);
            if (inFd < 0) {
                perror("failed to open input file for cmd1");
                cleanExit(1);
            }
            dup2(inFd, STDIN_FILENO);
            close(inFd);
        }

        execvp(cmd1->arguments[0], cmd1->arguments);
        perror("execvp for cmd1 failed");
        cleanExit(1);
    }

    pid_t child2 = fork();
    if (child2 < 0) {
        perror("fork failed");
        cleanExit(1);
    }
        
    if (child2 == 0) {
        // Child 2 – קורא מהפייפ
        close(pipefd[1]); // סוגר את צד הכתיבה

        dup2(pipefd[0], STDIN_FILENO); // מחבר את הקלט לצינור
        close(pipefd[0]); // סגור את המקור אחרי ההפניה

        if (cmd2->outputRedirect != NULL) {
            int outFd = open(cmd2->outputRedirect, O_WRONLY | O_CREAT | O_TRUNC, 0666);
            if (outFd < 0) {
                perror("failed to open output file for cmd2");
                cleanExit(1);
            }
            dup2(outFd, STDOUT_FILENO);
            close(outFd);
        }

        execvp(cmd2->arguments[0], cmd2->arguments);
        perror("execvp for cmd2 failed");
        cleanExit(1);
    }

    // Parent – סוגר את שני הצדדים של הפייפ
    close(pipefd[0]);
    close(pipefd[1]);

    // adding new process to the list
    addProcess(&process_list, cmd1, child1);
    addProcess(&process_list, cmd2, child2);

    waitpid(child1, NULL, 0);
    waitpid(child2, NULL, 0);
}


void execute(cmdLine *pCmdLine) {
    pid_t pid = fork(); 

    if (pid == -1) {
        perror("fork failed");
        cleanExit(1);
    } 

    else if (pid == 0) { 
        if (pCmdLine->inputRedirect != NULL) {
            int inputFd = open(pCmdLine->inputRedirect, O_RDONLY);
            if (inputFd < 0) {
                perror("failed to open input file");
                cleanExit(1);
            }
            dup2(inputFd, STDIN_FILENO); 
            close(inputFd);
        }


        if (pCmdLine->outputRedirect != NULL) {
            int outputFd = open(pCmdLine->outputRedirect, O_WRONLY | O_CREAT | O_TRUNC, 0666);
            if (outputFd < 0) {
                perror("failed to open output file");
                cleanExit(1);
            }
            dup2(outputFd, STDOUT_FILENO);
            close(outputFd);
        }

        execvp(pCmdLine->arguments[0], pCmdLine->arguments);
        perror("execvp failed");
        cleanExit(1); 
    } 
    else {
        if (pCmdLine->blocking == 1) {
            waitpid(pid, NULL, 0); 
        }
    }
    // adding new process to the list
    addProcess(&process_list, pCmdLine, pid);
}

void cleanExit(int status) {
    freeProcessList(process_list);
    freeHistory();
    exit(status);
}



int main(int argc, char **argv) {
    char cwd[PATH_MAX];   
    char inputBuffer[2048];
    cmdLine *parsedLine = NULL; 
    int shouldFree = 1;   

    if (argc > 1 && strcmp(argv[1], "-d") == 0) {
        debugMode = 1;
    }

    while (1) {
        shouldFree = 1;
        if (getcwd(cwd, sizeof(cwd)) == NULL) {
            perror("getcwd failed");
            cleanExit(1);
        }
    
        printf("%s> ", cwd);
    
        if (fgets(inputBuffer, sizeof(inputBuffer), stdin) == NULL) {
            printf("\n");
            break;
        }
    
        parsedLine = parseCmdLines(inputBuffer);
        if (parsedLine == NULL) {
            continue;
        }
    
        if (strcmp(parsedLine->arguments[0], "!!") != 0 &&
            !(parsedLine->arguments[0][0] == '!' && isdigit(parsedLine->arguments[0][1])) &&
            strcmp(parsedLine->arguments[0], "hist") != 0) {
            addToHistory(inputBuffer);
        }
    
    process_command:
    
        if (strcmp(parsedLine->arguments[0], "quit") == 0) {
            freeCmdLines(parsedLine);
            freeProcessList(process_list);
            freeHistory();
            break;
        }
    
        else if (strcmp(parsedLine->arguments[0], "hist") == 0) {
            printHistory();
        }
    
        else if (strcmp(parsedLine->arguments[0], "!!") == 0) {
            if (history_tail == NULL) {
                printf("No commands in history.\n");
                freeCmdLines(parsedLine);
                continue;
            } else {
                char* lastCmd = strdup(history_tail->command);
                cmdLine* histLine = parseCmdLines(lastCmd);
                addToHistory(lastCmd);    
                freeCmdLines(parsedLine);
                parsedLine = histLine;
                free(lastCmd);
                goto process_command;
            }
        }
    
        else if (parsedLine->arguments[0][0] == '!' && isdigit(parsedLine->arguments[0][1])) {
            int histIndex = atoi(parsedLine->arguments[0] + 1);
            if (histIndex <= 0 || histIndex > history_size) {
                printf("Invalid history index.\n");
                freeCmdLines(parsedLine);
                continue;
            } else {
                char* histCmd = getHistoryCommand(history_head, histIndex - 1);
                if (histCmd == NULL) {
                    printf("No such entry in history.\n");
                    freeCmdLines(parsedLine);
                    continue;
                } else {
                    cmdLine* histLine = parseCmdLines(histCmd);
                    addToHistory(histCmd);  
                    freeCmdLines(parsedLine);
                    parsedLine = histLine;
                    free(histCmd);
                    goto process_command;
                }
            }
        }
    
        else {
            if (strcmp(parsedLine->arguments[0], "procs") == 0) {
                printProcessList(&process_list);
            }
    
            else if (strcmp(parsedLine->arguments[0], "cd") == 0) {
                if (parsedLine->argCount < 2) {
                    fprintf(stderr, "cd: missing argument\n");
                } else if (chdir(parsedLine->arguments[1]) == -1) {
                    perror("cd failed");
                }
            }
            
            else if (strcmp(parsedLine->arguments[0], "halt") == 0) {
                if (parsedLine->argCount < 2) {
                    fprintf(stderr, "halt: missing PID\n");
                } else {
                    int pid = atoi(parsedLine->arguments[1]);
                    if (kill(pid, SIGSTOP) == -1) {
                        perror("halt failed");
                    } else {
                        updateProcessStatus(process_list, pid, SUSPENDED);
                    }
                }
            }
    
            else if (strcmp(parsedLine->arguments[0], "wakeup") == 0) {
                if (parsedLine->argCount < 2) {
                    fprintf(stderr, "wakeup: missing PID\n");
                } else {
                    int pid = atoi(parsedLine->arguments[1]);
                    if (kill(pid, SIGCONT) == -1) {
                        perror("wakeup failed");
                    } else {
                        updateProcessStatus(process_list, pid, RUNNING);
                    }
                }
            }
    
            else if (strcmp(parsedLine->arguments[0], "ice") == 0) {
                if (parsedLine->argCount < 2) {
                    fprintf(stderr, "ice: missing PID\n");
                } else {
                    int pid = atoi(parsedLine->arguments[1]);
                    if (kill(pid, SIGINT) == -1) {
                        perror("ice failed");
                    } else {
                        updateProcessStatus(process_list, pid, TERMINATED);
                    }
                }
            }
    
            else {
                if (parsedLine->next != NULL) {
                    executePipe(parsedLine);
                } else {
                    execute(parsedLine);
                }
                shouldFree = 0;
            }
        }
    
        if (shouldFree) {
            freeCmdLines(parsedLine);
        }
    }
}    