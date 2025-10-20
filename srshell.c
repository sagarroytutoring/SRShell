#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <poll.h>

#include "srshell.h"

int update_job(int job_idx, int status)
{
    if (!job_table.jobs[job_idx])
        return 1;
    struct job_t *job = job_table.jobs[job_idx];
    if (WIFEXITED(status))
    {
        bool all_exit = true;
        for (struct parse_proc_t *cmd = job->parsed; cmd; cmd = cmd->next_command)
        {
            if (!WIFEXITED(cmd->status))
            {
                all_exit = false;
                break;
            }
        }
        if (all_exit)
            job->status = COMPLETED;
    }
    else if (WIFSIGNALED(status))
    {
        job->status = COMPLETED;
    }
    else if (WIFSTOPPED(status))
    {
        bool all_stopped = true;
        for (struct parse_proc_t *cmd = job->parsed; cmd; cmd = cmd->next_command)
        {
            if (!WIFEXITED(cmd->status))
            {
                all_stopped = false;
                break;
            }
        }
        if (all_stopped)
            job->status = SUSPENDED;
    }
    else if (WIFCONTINUED(status))
    {
        bool all_continued = true;
        for (struct parse_proc_t *cmd = job->parsed; cmd; cmd = cmd->next_command)
        {
            if (!WIFEXITED(cmd->status))
            {
                all_continued = false;
                break;
            }
        }
        if (all_continued)
            job->status = RUNNING;
    }
    return 0;
}

void child_handler(int sig)
{
    (void)sig;
    pid_t pid;
    int status;
    while ((pid = waitpid(-1, &status, WNOHANG | WUNTRACED | WCONTINUED)) > 0)
    {
        bool found = false;
        size_t i = 0;
        for (; i < job_table.size; i++)
        {
            if (job_table.jobs[i])
            {
                for (struct parse_proc_t *cmd = job_table.jobs[i]->parsed; cmd; cmd = cmd->next_command)
                {
                    if (cmd->pid == pid)
                    {
                        found = true;
                        cmd->status = status;
                    }
                }
                if (found)
                    break;
            }
        }
        update_job(i, status);
    }
}

int trim(char **str, const char totrim[])
{
    // Skip past trim chars
    while (strchr(totrim, *str[0]))
        (*str)++;

    // Go to end of string
    size_t size = strlen(*str);

    // While the string isn't empty and the last thing needs trimming, replace with null and go backwards
    for (char *curr = *str + size - 1; curr >= *str && strchr(totrim, *curr); curr--)
        *curr = '\0';
    return 0;
}

size_t token_spaces(char str[], char *toks[])
{
    size_t size = 0;
    char *saveptr;
    char *tok = strtok_r(str, " ", &saveptr);
    do
    {
        if (tok[0] != '\0')
            toks[size++] = tok;
    } while ((tok = strtok_r(NULL, " ", &saveptr)));
    return size;
}

int parse(char cmd[], struct job_t *job)
{
    strncpy(job->command, cmd, MAX_CMD - 1);
    strncpy(job->__command_chopped, cmd, MAX_CMD - 1);

    char *redir = strchr(job->__command_chopped, '>');
    if (redir)
    {
        if (strchr(redir + 1, '>'))
        {
            fprintf(stderr, "Error: Multiple redirects");
            return 1;
        }

        *redir = '\0';
        job->outfile = redir + 1;
        trim(&job->outfile, " ");
    }

    int num_commands = 0;
    char *saveptr;
    char *one_cmd = strtok_r(job->__command_chopped, "|", &saveptr);
    job->parsed = init_parse_proc_t();
    struct parse_proc_t *curr_command = job->parsed;
    do
    {
        num_commands++;
        curr_command->next_command = init_parse_proc_t();
        curr_command = curr_command->next_command;
        token_spaces(one_cmd, curr_command->argv);
    } while ((one_cmd = strtok_r(NULL, "|", &saveptr)));

    // First one is a dummy
    struct parse_proc_t *dummy = job->parsed;
    free(job->parsed);
    job->parsed = dummy->next_command;

    return num_commands;
}

int run(int job_idx)
{
    struct job_t *job = job_table.jobs[job_idx];
    job->status = RUNNING;
    struct parse_proc_t *first_command = job->parsed;

    int prev_out = -1;
    int fds[2] = {-1, -1};
    for (struct parse_proc_t *curr_cmd = first_command; curr_cmd; curr_cmd = curr_cmd->next_command)
    {
        pid_t pid = fork();
        if (curr_cmd->next_command && pipe(fds))
        {
            perror("pipe");
            exit(1);
        }
        if (!pid)
        {
            // If there is an incoming piped command
            if (prev_out >= 0)
            {
                dup2(prev_out, STDIN_FILENO);
                close(prev_out);
            }

            // If there is file redirection
            if (!curr_cmd->next_command && job->outfile)
            {
                int file_fd = open(job->outfile, O_CREAT | O_WRONLY, 0644);
                dup2(file_fd, STDOUT_FILENO);
                close(file_fd);
            }
            // If there is a next process
            else if (curr_cmd->next_command)
            {
                dup2(fds[1], STDOUT_FILENO);
                close(fds[1]);
            }

            execvp(curr_cmd->argv[0], curr_cmd->argv);
            perror("execvp");
            exit(1);
        }
        curr_cmd->pid = pid;
        prev_out = fds[0];
        if (fds[1] >= 0)
            close(fds[1]);
    }

    if (prev_out >= 0)
        close(prev_out);
    return 0;
}

int make_job(char cmd[])
{
    struct job_t *job = init_job_t();
    parse(cmd, job);
    int job_idx = add_job_to_table(job);
    printf("%d\n", job_idx);
    return 0;
}

int run_job(char cmd[])
{
    int job_idx = strtol(cmd, NULL, 0);
    run(job_idx);
    return 0;
}

int signal_job(char cmd[])
{
    (void)cmd;
    return 0;
}

int delete_job(char cmd[])
{
    (void)cmd;
    return 0;
}

int help(char cmd[])
{
    (void)cmd;
    return 0;
}

int display_jobs(char cmd[])
{
    if (!cmd)
    {
        display_job_table(stdout);
        return 0;
    }

    trim(&cmd, " ");
    if (cmd[0] == '\0')
    {
        display_job_table(stdout);
        return 0;
    }

    size_t job_idx = strtol(cmd, NULL, 0);
    if (job_idx < job_table.size && job_table.jobs[job_idx])
        display_job(stdout, job_table.jobs[job_idx]);
    else
        printf("No job with index %lu\n", job_idx);
    return 0;
}

const char *CMDS[] = {"make", "run", "signal", "delete", "help", "display", NULL};
int (*const CMD_FUNCS[])(char[]) = {make_job, run_job, signal_job, delete_job, help, display_jobs, NULL};

int execute_command(char cmd[])
{
    char *space = strchr(cmd, ' '), *rest = NULL;
    if (space)
    {
        *space = '\0';
        rest = space + 1;
        trim(&rest, " ");
    }
    for (int i = 0; CMDS[i]; i++)
    {
        if (!strncmp(CMDS[i], cmd, MAX_CMD))
            return CMD_FUNCS[i](rest);
    }
    fprintf(stderr, "%s is not a valid command. Type \"help\" for more.\n", cmd);
    return 1;
}

int main(void)
{
    char cmd[MAX_CMD];

    struct sigaction sa;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sa.sa_handler = child_handler;
    sigaction(SIGCHLD, &sa, NULL);

    while (1)
    {
        printf("srshell>");
        if (!fgets(cmd, MAX_CMD, stdin))
        {
            perror("fgets");
            exit(1);
        }
        char *nl;
        if ((nl = strchr(cmd, '\n')))
            *nl = '\0';

        execute_command(cmd);
    }
}
