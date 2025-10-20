#include <unistd.h>
#include <stdlib.h>
#include <stdbool.h>
#include <sys/wait.h>

#define MAX_PATH 1024
#define MAX_CMD 1024
#define MAX_ARGS 16
#define JOB_TABLE_INIT_CAP 2

struct parse_proc_t
{
    char *argv[MAX_ARGS];
    bool redir_err;
    pid_t pid;
    int status;
    struct parse_proc_t *next_command;
};

struct parse_proc_t *init_parse_proc_t()
{
    struct parse_proc_t *ret = calloc(1, sizeof(struct parse_proc_t));
    ret->status = -1;
    return ret;
}

int free_parse_proc_t(struct parse_proc_t *head)
{
    for (struct parse_proc_t *next, *curr = head; curr; curr = next)
    {
        next = curr->next_command;
        free(curr);
    }
    return 0;
}

enum job_status_t
{
    READY,
    RUNNING,
    COMPLETED,
    SUSPENDED
};
const size_t longest = 10;

char *job_status_tos(char buff[longest], enum job_status_t stat)
{
    switch (stat)
    {
    case READY:
        return strncpy(buff, "READY", longest);
    case RUNNING:
        return strncpy(buff, "RUNNING", longest);
    case COMPLETED:
        return strncpy(buff, "COMPLETED", longest);
    case SUSPENDED:
        return strncpy(buff, "SUSPENDED", longest);
    default:
        return NULL;
    }
}

struct job_t
{
    enum job_status_t status;
    char command[MAX_CMD];
    char __command_chopped[MAX_CMD];
    struct parse_proc_t *parsed;
    char *outfile;
};

struct job_t *init_job_t()
{
    struct job_t *ret = calloc(1, sizeof(struct job_t));
    ret->status = READY; // Just here for explicitness
    return ret;
}

int display_job(FILE *stream, struct job_t *job)
{
    char status[longest];
    job_status_tos(status, job->status);
    fprintf(stream, "Job Status: %s\n", status);
    fprintf(stream, "Job Command Line: %s\n", job->command);
    int proc_num = 0;
    for (struct parse_proc_t *cmd = job->parsed; cmd; cmd = cmd->next_command)
    {
        fprintf(stream, "\nProcess %d\n", proc_num++);
        switch (job->status)
        {
        case COMPLETED:
            if (WIFEXITED(cmd->status))
                fprintf(stream, "Exited with status %d\n", WEXITSTATUS(cmd->status));
            else if (WIFSIGNALED(cmd->status))
                fprintf(stream, "Terminated with signal %d\n", WTERMSIG(cmd->status));
        case SUSPENDED:
        case RUNNING:
            fprintf(stream, "pid: %d\n", cmd->pid);
        case READY:
        default:;
        };
    }
    return 0;
}

int display_table_row(FILE *stream, struct job_t *job)
{
    char status[longest];
    job_status_tos(status, job->status);
    return fprintf(stream, "|%8s|", status);
}

struct job_table_t
{
    size_t cap;
    size_t size;
    struct job_t **jobs;
} job_table;

int init_job_table()
{
    job_table.cap = JOB_TABLE_INIT_CAP;
    job_table.size = 0;
    job_table.jobs = calloc(JOB_TABLE_INIT_CAP, sizeof(struct job_t *));
    return 0;
}

int add_job_to_table(struct job_t *job)
{
    for (size_t i = 0; i < job_table.size; i++)
    {
        if (!job_table.jobs[i])
        {
            job_table.jobs[i] = job;
            return i;
        }
    }

    job_table.cap <<= 1;
    job_table.jobs = realloc(job_table.jobs, job_table.cap * sizeof(struct job_t *));
    job_table.jobs[job_table.size] = job;
    return job_table.size++;
}

int free_job_table()
{
    for (size_t i = 0; i < job_table.size; i++)
    {
        if (job_table.jobs[i])
        {
            if (job_table.jobs[i]->parsed)
                free_parse_proc_t(job_table.jobs[i]->parsed);
            free(job_table.jobs[i]);
        }
    }
    return 0;
}

int display_job_table(FILE *stream)
{
    for (size_t i = 0; i < job_table.size; i++)
    {
        if (job_table.jobs[i])
        {
            fprintf(stream, "|%05lu", i);
            display_table_row(stream, job_table.jobs[i]);
            fprintf(stream, "\n");
        }
    }
    return 0;
}
