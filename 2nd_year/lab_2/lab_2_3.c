#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdint.h>

enum status {
    STATUS_OK = 0,
    STATUS_ERR_ARGS,
    STATUS_ERR_FILE_OPEN,
    STATUS_ERR_FILE_READ,
    STATUS_ERR_ALLOC,
    STATUS_ERR_SUBSTR,
    STATUS_ERR_PATH_NULL
};

struct match {
    size_t line;
    size_t col;
};

struct search_result {
    struct match *matches;
    size_t count;
    size_t capacity;
};

static void mem_copy(void *dst, const void *src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (size_t i = 0; i < n; ++i) {
        d[i] = s[i];
    }
}

static size_t str_length(const char *s) {
    size_t len = 0;
    while (s[len] != '\0') {
        ++len;
    }
    return len;
}

static int substr_match(const char *hay, size_t hay_len,
                        const char *needle, size_t needle_len) {
    if (needle_len == 0) {
        return 1;
    }
    if (hay_len < needle_len) {
        return 0;
    }
    for (size_t i = 0; i < needle_len; ++i) {
        if (hay[i] != needle[i]) {
            return 0;
        }
    }
    return 1;
}

static void search_result_init(struct search_result *res) {
    res->matches = NULL;
    res->count = 0;
    res->capacity = 0;
}

static void search_result_free(struct search_result *res) {
    free(res->matches);
    res->matches = NULL;
    res->count = 0;
    res->capacity = 0;
}

static enum status search_result_add(struct search_result *res,
                                     size_t line, size_t col) {
    if (res->count == res->capacity) {
        size_t new_cap = (res->capacity == 0) ? 16 : res->capacity * 2;
        if (new_cap < res->capacity) {
            return STATUS_ERR_ALLOC;
        }
        struct match *tmp = (struct match *)realloc(
            res->matches, new_cap * sizeof(struct match));
        if (tmp == NULL) {
            return STATUS_ERR_ALLOC;
        }
        res->matches = tmp;
        res->capacity = new_cap;
    }
    res->matches[res->count].line = line;
    res->matches[res->count].col = col;
    ++res->count;
    return STATUS_OK;
}

static enum status read_file(const char *path, char **out_buf, size_t *out_size) {
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return STATUS_ERR_FILE_OPEN;
    }

    size_t cap = 4096;
    size_t size = 0;
    char *buf = (char *)malloc(cap);
    if (buf == NULL) {
        fclose(f);
        return STATUS_ERR_ALLOC;
    }

    char chunk[4096];
    size_t nread;
    while ((nread = fread(chunk, 1, sizeof(chunk), f)) > 0) {
        if (size + nread + 1 > cap) {
            size_t new_cap = cap;
            while (new_cap < size + nread + 1) {
                if (new_cap > SIZE_MAX / 2) {
                    free(buf);
                    fclose(f);
                    return STATUS_ERR_ALLOC;
                }
                new_cap *= 2;
            }
            char *tmp = (char *)realloc(buf, new_cap);
            if (tmp == NULL) {
                free(buf);
                fclose(f);
                return STATUS_ERR_ALLOC;
            }
            buf = tmp;
            cap = new_cap;
        }
        mem_copy(buf + size, chunk, nread);
        size += nread;
    }

    if (ferror(f)) {
        free(buf);
        fclose(f);
        return STATUS_ERR_FILE_READ;
    }

    buf[size] = '\0';
    fclose(f);

    *out_buf = buf;
    *out_size = size;
    return STATUS_OK;
}

static enum status find_all_matches(const char *buf, size_t size,
                                    const char *needle, size_t needle_len,
                                    struct search_result *out_res) {
    if (buf == NULL || needle == NULL || out_res == NULL) {
        return STATUS_ERR_ARGS;
    }
    if (needle_len == 0) {
        return STATUS_ERR_SUBSTR;
    }

    search_result_init(out_res);

    size_t line = 1;
    size_t col = 1;

    for (size_t i = 0; i < size; ++i) {
        if (substr_match(buf + i, size - i, needle, needle_len)) {
            enum status st = search_result_add(out_res, line, col);
            if (st != STATUS_OK) {
                search_result_free(out_res);
                return st;
            }
        }
        if (buf[i] == '\n') {
            ++line;
            col = 1;
        } else {
            ++col;
        }
    }

    return STATUS_OK;
}

static void report_file_result(const char *path,
                               const struct search_result *res) {
    printf("File: %s\n", path);
    if (res->count == 0) {
        printf("  no matches\n");
        return;
    }
    for (size_t i = 0; i < res->count; ++i) {
        printf("  line %zu, column %zu\n",
               res->matches[i].line, res->matches[i].col);
    }
}

static void report_file_error(const char *path, enum status st) {
    printf("File: %s\n", (path != NULL) ? path : "(null)");
    switch (st) {
    case STATUS_ERR_FILE_OPEN:
        printf("  error: cannot open file\n");
        break;
    case STATUS_ERR_ALLOC:
        printf("  error: memory allocation failed\n");
        break;
    case STATUS_ERR_FILE_READ:
        printf("  error: file read error\n");
        break;
    case STATUS_ERR_PATH_NULL:
        printf("  error: invalid file path\n");
        break;
    default:
        printf("  error: unknown error\n");
        break;
    }
}

static enum status search_in_file(const char *path,
                                  const char *needle, size_t needle_len) {
    if (path == NULL) {
        report_file_error(NULL, STATUS_ERR_PATH_NULL);
        return STATUS_ERR_PATH_NULL;
    }

    char *buf = NULL;
    size_t size = 0;
    enum status st = read_file(path, &buf, &size);
    if (st != STATUS_OK) {
        report_file_error(path, st);
        return st;
    }

    struct search_result res;
    st = find_all_matches(buf, size, needle, needle_len, &res);
    free(buf);

    if (st != STATUS_OK) {
        report_file_error(path, st);
        return st;
    }

    report_file_result(path, &res);
    search_result_free(&res);
    return STATUS_OK;
}

static enum status search_substr_in_files(const char *substr, int count, ...) {
    if (substr == NULL || count < 1) {
        return STATUS_ERR_ARGS;
    }

    size_t needle_len = str_length(substr);
    if (needle_len == 0) {
        return STATUS_ERR_SUBSTR;
    }

    va_list ap;
    va_start(ap, count);

    enum status result = STATUS_OK;

    for (int i = 0; i < count; ++i) {
        const char *path = va_arg(ap, const char *);
        enum status st = search_in_file(path, substr, needle_len);
        if (st != STATUS_OK) {
            if (result == STATUS_OK) {
                result = st;
            }
        }
    }

    va_end(ap);
    return result;
}

int main(void) {
    const char *substr = "ab\ncd\t ef";
    enum status st = search_substr_in_files(
        substr, 3,
        "demo1.txt",
        "demo2.txt",
        "demo3.txt"
    );

    switch (st) {
    case STATUS_OK:
        return 0;
    case STATUS_ERR_ARGS:
        printf("Error: invalid arguments\n");
        return 2;
    case STATUS_ERR_SUBSTR:
        printf("Error: invalid substring\n");
        return 3;
    case STATUS_ERR_FILE_OPEN:
        printf("Error: cannot open file\n");
        return 4;
    case STATUS_ERR_FILE_READ:
        printf("Error: file read error\n");
        return 5;
    case STATUS_ERR_ALLOC:
        printf("Error: memory allocation failed\n");
        return 6;
    case STATUS_ERR_PATH_NULL:
        printf("Error: invalid file path\n");
        return 8;
    default:
        printf("Error: unknown error\n");
        return 7;
    }
}
