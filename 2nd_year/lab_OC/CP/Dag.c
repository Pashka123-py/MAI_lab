#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_JOBS  256
#define MAX_DEPS  32
#define NAME_LEN  64
#define CMD_LEN   512
#define LINE_LEN  1024

enum { ST_PENDING, ST_RUNNING, ST_DONE };

typedef struct {
    char id[NAME_LEN];
    char cmd[CMD_LEN];
    char depname[MAX_DEPS][NAME_LEN]; /* имена зависимостей из конфига */
    int  dep[MAX_DEPS];               /* индексы зависимостей (dep -> this) */
    int  ndeps;
    int  state;
    int  remaining;                   /* сколько зависимостей ещё не завершено */
    HANDLE h;
} Job;

static Job jobs[MAX_JOBS];
static int njobs = 0;

/* ---------- утилиты разбора строк ---------- */

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

/* снимает внешние кавычки "..." или '...' */
static void unquote(char *s) {
    size_t n = strlen(s);
    if (n >= 2 && ((s[0] == '"' && s[n-1] == '"') || (s[0] == '\'' && s[n-1] == '\''))) {
        memmove(s, s + 1, n - 2);
        s[n - 2] = 0;
    }
}

/* deps: [a, b, c] */
static int parse_deps(Job *j, char *val, int lineno) {
    size_t n = strlen(val);
    if (n < 2 || val[0] != '[' || val[n-1] != ']') {
        fprintf(stderr, "Line %d: deps must look like [a, b]\n", lineno);
        return -1;
    }
    val[n-1] = 0;
    char *inner = val + 1;
    j->ndeps = 0;
    char *tok = strtok(inner, ",");
    while (tok) {
        char *name = trim(tok);
        unquote(name);
        if (*name) {
            if (j->ndeps >= MAX_DEPS || strlen(name) >= NAME_LEN) {
                fprintf(stderr, "Line %d: too many deps or name too long\n", lineno);
                return -1;
            }
            strcpy(j->depname[j->ndeps++], name);
        }
        tok = strtok(NULL, ",");
    }
    return 0;
}

/* разбор строки "key: value" */
static int parse_kv(Job *j, char *line, int lineno) {
    char *colon = strchr(line, ':');
    if (!colon) {
        fprintf(stderr, "Line %d: expected 'key: value'\n", lineno);
        return -1;
    }
    *colon = 0;
    char *key = trim(line);
    char *val = trim(colon + 1);

    if (!strcmp(key, "id")) {
        unquote(val);
        if (!*val || strlen(val) >= NAME_LEN) {
            fprintf(stderr, "Line %d: bad id\n", lineno);
            return -1;
        }
        strcpy(j->id, val);
    } else if (!strcmp(key, "cmd")) {
        unquote(val);
        if (!*val || strlen(val) >= CMD_LEN) {
            fprintf(stderr, "Line %d: bad cmd\n", lineno);
            return -1;
        }
        strcpy(j->cmd, val);
    } else if (!strcmp(key, "deps")) {
        return parse_deps(j, val, lineno);
    } else {
        fprintf(stderr, "Line %d: unknown key '%s'\n", lineno, key);
        return -1;
    }
    return 0;
}

/* ---------- чтение конфига ---------- */

static int find_job(const char *name) {
    for (int i = 0; i < njobs; i++)
        if (!strcmp(jobs[i].id, name)) return i;
    return -1;
}

static int load_config(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "Cannot open file '%s'\n", path);
        return -1;
    }
    char line[LINE_LEN];
    int lineno = 0;
    Job *cur = NULL;
    int seen_jobs = 0;

    while (fgets(line, sizeof line, f)) {
        lineno++;
        char *s = line;
        if (lineno == 1 && (unsigned char)s[0] == 0xEF) s += 3; /* пропуск BOM */
        s = trim(s);
        if (!*s || s[0] == '#') continue;

        if (!strcmp(s, "jobs:")) { seen_jobs = 1; continue; }
        if (!seen_jobs) {
            fprintf(stderr, "Line %d: expected 'jobs:'\n", lineno);
            fclose(f);
            return -1;
        }
        if (s[0] == '-') {
            if (njobs >= MAX_JOBS) {
                fprintf(stderr, "Too many jobs (max %d)\n", MAX_JOBS);
                fclose(f);
                return -1;
            }
            cur = &jobs[njobs++];
            memset(cur, 0, sizeof *cur);
            s = trim(s + 1);
            if (!*s) continue;
        }
        if (!cur) {
            fprintf(stderr, "Line %d: field outside of a job\n", lineno);
            fclose(f);
            return -1;
        }
        if (parse_kv(cur, s, lineno) != 0) { fclose(f); return -1; }
    }
    fclose(f);

    /* проверка полноты и разрешение имён зависимостей в индексы */
    for (int i = 0; i < njobs; i++) {
        if (!jobs[i].id[0] || !jobs[i].cmd[0]) {
            fprintf(stderr, "Job #%d: 'id' and 'cmd' are required\n", i + 1);
            return -1;
        }
        for (int k = 0; k < i; k++)
            if (!strcmp(jobs[k].id, jobs[i].id)) {
                fprintf(stderr, "Duplicate job id '%s'\n", jobs[i].id);
                return -1;
            }
    }
    for (int i = 0; i < njobs; i++) {
        for (int k = 0; k < jobs[i].ndeps; k++) {
            int d = find_job(jobs[i].depname[k]);
            if (d < 0) {
                fprintf(stderr, "Job '%s': unknown dependency '%s'\n",
                        jobs[i].id, jobs[i].depname[k]);
                return -1;
            }
            if (d == i) {
                fprintf(stderr, "Job '%s' depends on itself\n", jobs[i].id);
                return -1;
            }
            for (int m = 0; m < k; m++)
                if (jobs[i].dep[m] == d) {
                    fprintf(stderr, "Job '%s': duplicate dependency '%s'\n",
                            jobs[i].id, jobs[i].depname[k]);
                    return -1;
                }
            jobs[i].dep[k] = d;
        }
    }
    return 0;
}

/* ---------- проверка корректности DAG (пункт 1) ---------- */

static int dsu[MAX_JOBS];
static int dsu_find(int x) {
    while (dsu[x] != x) { dsu[x] = dsu[dsu[x]]; x = dsu[x]; }
    return x;
}

static int validate_dag(void) {
    if (njobs == 0) {
        fprintf(stderr, "ERROR: no jobs in config\n");
        return -1;
    }

    /* 1) отсутствие циклов - алгоритм Кана */
    int indeg[MAX_JOBS], queue[MAX_JOBS], qh = 0, qt = 0, visited = 0;
    for (int i = 0; i < njobs; i++) {
        indeg[i] = jobs[i].ndeps;
        if (indeg[i] == 0) queue[qt++] = i;
    }
    while (qh < qt) {
        int v = queue[qh++];
        visited++;
        for (int i = 0; i < njobs; i++)
            for (int k = 0; k < jobs[i].ndeps; k++)
                if (jobs[i].dep[k] == v && --indeg[i] == 0) queue[qt++] = i;
    }
    if (visited != njobs) {
        fprintf(stderr, "ERROR: cycle detected. Jobs in/after cycle:");
        for (int i = 0; i < njobs; i++)
            if (indeg[i] > 0) fprintf(stderr, " %s", jobs[i].id);
        fprintf(stderr, "\n");
        return -1;
    }

    /* 2) одна компонента связности (рёбра без учёта направления) */
    for (int i = 0; i < njobs; i++) dsu[i] = i;
    for (int i = 0; i < njobs; i++)
        for (int k = 0; k < jobs[i].ndeps; k++) {
            int a = dsu_find(i), b = dsu_find(jobs[i].dep[k]);
            if (a != b) dsu[a] = b;
        }
    int comps = 0;
    for (int i = 0; i < njobs; i++)
        if (dsu_find(i) == i) comps++;
    if (comps != 1) {
        fprintf(stderr, "ERROR: graph has %d connected components (must be 1)\n", comps);
        return -1;
    }

    /* 3) наличие стартовых и завершающих джобов */
    int outdeg[MAX_JOBS] = {0}, starts = 0, ends = 0;
    for (int i = 0; i < njobs; i++)
        for (int k = 0; k < jobs[i].ndeps; k++) outdeg[jobs[i].dep[k]]++;
    for (int i = 0; i < njobs; i++) {
        if (jobs[i].ndeps == 0) starts++;
        if (outdeg[i] == 0) ends++;
    }
    if (starts == 0 || ends == 0) {
        fprintf(stderr, "ERROR: no start jobs or no end jobs\n");
        return -1;
    }
    printf("DAG is valid: %d jobs, %d start, %d end\n", njobs, starts, ends);
    return 0;
}

/* ---------- выполнение DAG (пункт 2) ---------- */

static int start_job(Job *j, HANDLE hJob) {
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char cmdline[CMD_LEN];
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    ZeroMemory(&pi, sizeof pi);
    strcpy(cmdline, j->cmd); /* CreateProcess может менять буфер */

    /* создаём приостановленным, чтобы успеть добавить в Job Object */
    if (!CreateProcessA(NULL, cmdline, NULL, NULL, FALSE, CREATE_SUSPENDED,
                        NULL, NULL, &si, &pi)) {
        fprintf(stderr, "Job '%s': CreateProcess failed (error %lu)\n",
                j->id, GetLastError());
        return -1;
    }
    if (!AssignProcessToJobObject(hJob, pi.hProcess)) {
        fprintf(stderr, "Job '%s': AssignProcessToJobObject failed (error %lu)\n",
                j->id, GetLastError());
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        return -1;
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    j->h = pi.hProcess;
    j->state = ST_RUNNING;
    printf("[start] %s\n", j->id);
    fflush(stdout);
    return 0;
}

/* убить всё, что запущено, и сообщить о пропущенных джобах */
static void abort_all(HANDLE hJob) {
    TerminateJobObject(hJob, 1);
    for (int i = 0; i < njobs; i++) {
        if (jobs[i].state == ST_RUNNING) {
            WaitForSingleObject(jobs[i].h, 5000);
            CloseHandle(jobs[i].h);
            printf("[abort] %s (killed)\n", jobs[i].id);
        } else if (jobs[i].state == ST_PENDING) {
            printf("[skip]  %s (not started)\n", jobs[i].id);
        }
    }
    fflush(stdout);
}

static int run_dag(void) {
    HANDLE hJob = CreateJobObjectA(NULL, NULL);
    if (!hJob) {
        fprintf(stderr, "CreateJobObject failed (error %lu)\n", GetLastError());
        return 1;
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info;
    ZeroMemory(&info, sizeof info);
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(hJob, JobObjectExtendedLimitInformation, &info, sizeof info);

    for (int i = 0; i < njobs; i++) {
        jobs[i].state = ST_PENDING;
        jobs[i].remaining = jobs[i].ndeps;
        jobs[i].h = NULL;
    }

    int running = 0, done = 0;
    while (done < njobs) {
        /* запускаем все готовые джобы (не больше 64 одновременно) */
        for (int i = 0; i < njobs; i++) {
            if (jobs[i].state == ST_PENDING && jobs[i].remaining == 0 &&
                running < MAXIMUM_WAIT_OBJECTS) {
                if (start_job(&jobs[i], hJob) != 0) {
                    abort_all(hJob);
                    CloseHandle(hJob);
                    return 1;
                }
                running++;
            }
        }
        if (running == 0) break; /* не должно случаться для корректного DAG */

        HANDLE hs[MAXIMUM_WAIT_OBJECTS];
        int map[MAXIMUM_WAIT_OBJECTS], k = 0;
        for (int i = 0; i < njobs; i++)
            if (jobs[i].state == ST_RUNNING) { hs[k] = jobs[i].h; map[k++] = i; }

        DWORD w = WaitForMultipleObjects((DWORD)k, hs, FALSE, INFINITE);
        if (w >= WAIT_OBJECT_0 + (DWORD)k) {
            fprintf(stderr, "WaitForMultipleObjects failed (error %lu)\n", GetLastError());
            abort_all(hJob);
            CloseHandle(hJob);
            return 1;
        }
        int idx = map[w - WAIT_OBJECT_0];
        DWORD code = 0;
        GetExitCodeProcess(jobs[idx].h, &code);
        CloseHandle(jobs[idx].h);
        jobs[idx].h = NULL;
        running--;

        if (code != 0) {
            printf("[FAIL]  %s exited with code %lu -> aborting DAG\n", jobs[idx].id, code);
            jobs[idx].state = ST_DONE; /* уже завершён, убивать нечего */
            abort_all(hJob);
            CloseHandle(hJob);
            return 1;
        }
        printf("[done]  %s\n", jobs[idx].id);
        fflush(stdout);
        jobs[idx].state = ST_DONE;
        done++;

        /* освобождаем зависимые джобы */
        for (int i = 0; i < njobs; i++)
            for (int m = 0; m < jobs[i].ndeps; m++)
                if (jobs[i].dep[m] == idx) jobs[i].remaining--;
    }
    CloseHandle(hJob);
    printf("DAG finished successfully\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <config.yaml>\n", argv[0]);
        return 2;
    }
    if (load_config(argv[1]) != 0) return 2;
    if (validate_dag() != 0) return 2;
    return run_dag();
}