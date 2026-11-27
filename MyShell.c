#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <readline/readline.h>
#include <readline/history.h>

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

        // Pull out redirections (> >> <) and their filenames, so
        // "ls -l > out.txt" leaves command[] as {"ls", "-l", NULL}
        char *in_file = NULL;   // file for <
        char *out_file = NULL;  // file for > or >>
        int append = 0;         // 1 if >>, 0 if >
        int syntax_error = 0;
        int j = 0;              // where the next kept word goes
        for (int k = 0; command[k] != NULL; k++)
        {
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
                else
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
        // ex. instance 1: Real pid = 2111, pid = 2112, instance 2: Real pid = 2112, pid = 0
        pid_t pid = fork(); // Create a new process
        if (pid == 0)
        {
            // Child process

            // Plug the file into slot 0 (stdin) for <
            if (in_file != NULL)
            {
                int fd = open(in_file, O_RDONLY);
                if (fd < 0)
                {
                    perror(in_file);
                    exit(1);
                }
                dup2(fd, STDIN_FILENO);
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
                dup2(fd, STDOUT_FILENO); //make slot point to the file
                close(fd);
            }

            if (execvp(command[0], command) == -1)
            {
                perror(command[0]); // Print error if execvp fails
                exit(1); // Exit child process with failure
            }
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