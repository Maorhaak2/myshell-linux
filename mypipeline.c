#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

int main() {
    int fd_pipe[2];
    

    fprintf(stderr, "(parent_process>forking...)\n");

    if (pipe(fd_pipe) < 0) {
        fprintf(stderr, "pipe failed\n");
        exit(1);
    }

    pid_t child1 = fork();

    if (child1 == -1) {
        perror("fork failed");
        exit(1);
    }

    if (child1 == 0) {
        fprintf(stderr, "(child1>redirecting stdout to the write end of the pipe...)\n");
        close(STDOUT_FILENO);
        dup(fd_pipe[1]);

        close(fd_pipe[0]); // close read end
        close(fd_pipe[1]); // close original write end (dup already replaced stdout)

        fprintf(stderr, "(child1>going to execute cmd: ls -ls)\n");
        char* const ls_args[] = {"ls", "-ls", NULL};
        execvp(ls_args[0], ls_args);

        // if execvp fails:
        perror("execvp ls failed");
        exit(1);
    }

    // Parent continues
    fprintf(stderr, "(parent_process>created process with id: %d)\n", child1);
    fprintf(stderr, "(parent_process>closing the write end of the pipe...)\n");
    close(fd_pipe[1]); // parent doesn't write

    pid_t child2 = fork();

    if (child2 == -1) {
        perror("fork failed");
        exit(1);
    }

    if (child2 == 0) {
        fprintf(stderr, "(child2>redirecting stdin to the read end of the pipe...)\n");
        close(STDIN_FILENO);
        dup(fd_pipe[0]);

        close(fd_pipe[0]); // close original read end (dup replaced stdin)

        fprintf(stderr, "(child2>going to execute cmd: wc)\n");
        char* const wc_args[] = {"wc", NULL};
        execvp(wc_args[0], wc_args);

        // if execvp fails:
        perror("execvp wc failed");
        exit(1);
    }

    // Parent again
    fprintf(stderr, "(parent_process>created process with id: %d)\n", child2);
    fprintf(stderr, "(parent_process>closing the read end of the pipe...)\n");
    close(fd_pipe[0]);

    fprintf(stderr, "(parent_process>waiting for child processes to terminate...)\n");
    waitpid(child1, NULL, 0);
    waitpid(child2, NULL, 0);

    fprintf(stderr, "(parent_process>exiting...)\n");

    return 0;
}
