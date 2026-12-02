#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <readline/readline.h>
#include <readline/history.h>

// Function to run child process with optional input/output redirection
// Child processes are needed since execvp() replaces the current process with a new one, 
// and we want to keep the shell running after executing a command.
void run_child(char **command, char *in_file, char *out_file, int append) 
{
    // Plug the file into slot 0 (stdin) for <
    if (in_file != NULL)
    {
        int fd = open(in_file, O_RDONLY);
        if (fd < 0)
        {
            perror(in_file);
            exit(1);
        }
        dup2(fd, 0); //make slot point to the file
        close(fd);
    }

    // Plug the file into slot 1 (stdout) for > or >>
    if (out_file != NULL)
    {
        int flags = O_WRONLY | O_CREAT | (append ? O_APPEND : O_TRUNC); //flags for writing to the file
        int fd = open(out_file, flags, 0644); // Open the file with flags and perms
        if (fd < 0)
        {
            perror(out_file);
            exit(1);
        }
        dup2(fd, 1); //make slot point to the file
        close(fd);
    }

    if (execvp(command[0], command) == -1) //command runs
    {
        perror(command[0]); // Print error if execvp fails
        exit(1); // Exit child process with failure
    }
}

int main(void) 
{
    char *input = NULL; // Pointer to hold input

    while(1)
    {
        char cwd[1024];

        fflush(stdout); // Flush the output buffer to ensure prompt is displayed

        free(input);

        if (getcwd(cwd, sizeof(cwd)) != NULL)
        {
            char prompt[1100];
            snprintf(prompt, sizeof(prompt), "%s> ", cwd);   // builds "/mnt/c/.../MyShell> "
            input = readline(prompt);                        // prints it, reads the line
        }
        else
        {
            perror("getcwd() error"); // Print error if getcwd fails
            input = readline("MyShell> ");    // Fallback prompt if getcwd fails
        }
        if (input == NULL) 
        {
            // Handle error or EOF
            break;
        }
        add_history(input); // Add input to history for readline functionality
        char *command[64] = {0}; // Array to hold command and arguments
        char *word = strtok(input, " \t\n"); // Tokenize input to get command

        int i = 0;
        while (word != NULL && i < 63)
        {
            command[i++] = word;
            word = strtok(NULL, " \t\n");
        }
        command[i] = NULL; // Null-terminate the array

        if(command[0] == NULL)
        {
            continue; // No command entered, continue to next loop
        }
        //Basic Commands
        if(strcmp(command[0], "exit") == 0)
        {
            break; // Exit the shell if command is "exit"
        }
        if(strcmp(command[0], "cd") == 0)
        {
            if (command[1] == NULL)
            {
                fprintf(stderr, "expected: cd [destination]\n"); // Error if no directory is provided
            }
            else
            {
                if (chdir(command[1]) != 0)
                {
                    perror("cd failed"); // Print error if chdir fails
                }
            }
            continue; // Continue to next loop after handling cd
        }

        //Piping Time
        char **rightPipe = NULL ; // Pointer to the pointer holding address of right side of pipe

        for (int k = 0; command[k] != NULL; k++)
        {
            if (strcmp(command[k], "|") == 0)
            {
                rightPipe = &command[k + 1]; // Get the command after the pipe. So rightPipe points to the first word after the pipe
                command[k] = NULL; // Null-terminate the left side of the pipe
                break;
            }
        }


        // Pull out redirections and their filenames from the command array. This is done so that the command array only contains the actual command and its arguments, without any redirection symbols or filenames.
        // "ls -l > out.txt" leaves command[] as {"ls", "-l", NULL}
        char *in_file = NULL;
        char *out_file = NULL;
        int append = 0;         // 1 if >>, 0 if >
        int syntax_error = 0;
        int j = 0;              // where the next kept word goes
        for (int k = 0; command[k] != NULL; k++)
        {

            //Redirections
            if (strcmp(command[k], ">") == 0 || strcmp(command[k], ">>") == 0 || strcmp(command[k], "<") == 0)
            {
                if (command[k + 1] == NULL)
                {
                    fprintf(stderr, "syntax error: expected a file after %s\n", command[k]);
                    syntax_error = 1;
                    break;
                }
                if (strcmp(command[k], "<") == 0)
                {
                    in_file = command[k + 1];
                }
                else if (strcmp(command[k], ">") == 0 || strcmp(command[k], ">>") == 0)
                {
                    out_file = command[k + 1];
                    append = (strcmp(command[k], ">>") == 0);
                }
                
                k++; // skip the filename too
            }
            else
            {
                command[j++] = command[k]; // keep normal words, shifted left
            }
        }
        command[j] = NULL;
        if (syntax_error)
        {
            continue;
        }

        if (command[0] == NULL)
        {
            continue; // No command entered, continue to next
        }

        if (rightPipe != NULL)
        {
            int fds[2];
            pipe(fds); // Create a pipe for communication between processes

            pid_t left_pid = fork(); // Fork a new process

            if (left_pid == 0)
            {
                dup2(fds[1], 1); // makes terminal output (1) go to the write end of the pipe
                close(fds[0]);
                close(fds[1]);
                run_child(command, in_file, NULL, append); // Run the left command, with input redirection if needed.
            }

            pid_t rightPipe_pid = fork(); // Fork another new process

            if (rightPipe_pid == 0)
            {
                dup2(fds[0], 0); // redirects stdin(0) to the read end of the pipe
                close(fds[0]);
                close(fds[1]);
                run_child(rightPipe, NULL, out_file, append); // Run the rightPipe command
            }

            close(fds[0]);
            close(fds[1]);
            waitpid(left_pid, NULL, 0); // Wait for left command to finish
            waitpid(rightPipe_pid, NULL, 0); // Wait for rightPipe command to finish
            continue; // Continue to next loop after handling pipe
        }

        // ex. instance 1: Real pid = 2111, pid = 2112, instance 2: Real pid = 2112, pid = 0
        pid_t pid = fork(); // Create a new process
        if (pid == 0)
        {
            run_child(command, in_file, out_file, append); // Run the command in the child process
        }
        else if (pid < 0)
        {
            // Fork failed
            perror("fork failed"); // Print error if fork fails
        }
        else
        {
            // Parent process
            waitpid(pid, NULL, 0); // Wait for child process to finish
        }

    }
    free(input);
    return 0;
    
}
