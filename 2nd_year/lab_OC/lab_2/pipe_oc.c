#include <windows.h>
#include <math.h>

typedef struct { double x, y, z; } Point;

static int num_points = 0;
static double* points = NULL;
static HANDLE heap_handle;

static CRITICAL_SECTION cs;
static double max_area_par = 0.0;
static int best_i_par = -1, best_j_par = -1, best_k_par = -1;
static int next_i = 0;

/* ---------- ручной double -> строка, вместо printf ---------- */
static void dtoa(double val, char* buf, int precision) {
    int pos = 0;

    /* обработка знака и отрицательного нуля */
    if (val < 0.0 || (val == 0.0 && 1.0 / val < 0.0)) {
        buf[pos++] = '-';
        val = -val;
    }

    /* округление до precision знаков, чтобы избежать 0.999999 */
    double scale = 1.0;
    for (int i = 0; i < precision; i++) scale *= 10.0;
    val = (double)((long long)(val * scale + 0.5)) / scale;

    int int_part = (int)val;
    double frac = val - int_part;

    if (int_part == 0) {
        buf[pos++] = '0';
    } else {
        char tmp[32]; int t = 0;
        while (int_part > 0) { tmp[t++] = '0' + (int_part % 10); int_part /= 10; }
        while (t > 0) buf[pos++] = tmp[--t];
    }

    buf[pos++] = '.';
    for (int i = 0; i < precision; i++) {
        frac *= 10;
        int digit = (int)frac;
        if (digit < 0) digit = 0;
        if (digit > 9) digit = 9;
        buf[pos++] = '0' + digit;
        frac -= digit;
    }
    buf[pos] = '\0';
}

static void write_console(const char* str) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD written;
    WriteConsoleA(hOut, str, (DWORD)lstrlenA(str), &written, NULL);
}

static void write_int(int v) {
    char buf[16]; int pos = 0;
    if (v == 0) { buf[pos++] = '0'; }
    else {
        char tmp[16]; int t = 0;
        if (v < 0) { write_console("-"); v = -v; }
        while (v > 0) { tmp[t++] = '0' + (v % 10); v /= 10; }
        while (t > 0) buf[pos++] = tmp[--t];
    }
    buf[pos] = '\0';
    write_console(buf);
}

static double calculate_area(Point a, Point b, Point c) {
    double ab = sqrt(pow(b.x - a.x, 2) + pow(b.y - a.y, 2) + pow(b.z - a.z, 2));
    double bc = sqrt(pow(c.x - b.x, 2) + pow(c.y - b.y, 2) + pow(c.z - b.z, 2));
    double ca = sqrt(pow(a.x - c.x, 2) + pow(a.y - c.y, 2) + pow(a.z - c.z, 2));
    double p = (ab + bc + ca) / 2.0;
    double s_sq = p * (p - ab) * (p - bc) * (p - ca);
    if (s_sq < 0) return 0.0;
    return sqrt(s_sq);
}

/* ---------- ручной парсер double, вместо fscanf ---------- */
static double parse_double(const char** pstr) {
    const char* s = *pstr;
    while (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t') s++;
    double val = 0.0; int sign = 1;
    if (*s == '-') { sign = -1; s++; }
    while (*s >= '0' && *s <= '9') { val = val * 10.0 + (*s - '0'); s++; }
    if (*s == '.') {
        s++;
        double frac = 0.1;
        while (*s >= '0' && *s <= '9') { val += (*s - '0') * frac; frac *= 0.1; s++; }
    }
    *pstr = s;
    return sign * val;
}

static int parse_int(const char** pstr) {
    const char* s = *pstr;
    while (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t') s++;
    int val = 0;
    while (*s >= '0' && *s <= '9') { val = val * 10 + (*s - '0'); s++; }
    *pstr = s;
    return val;
}

/* ---------- CreateFile/ReadFile вместо fopen/fscanf ---------- */
static int read_points(const char* filename) {
    HANDLE hFile = CreateFileA(filename, GENERIC_READ, FILE_SHARE_READ,
                               NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        write_console("Error: Cannot open file\n");
        return 0;
    }

    DWORD size = GetFileSize(hFile, NULL);
    char* buf = (char*)HeapAlloc(heap_handle, HEAP_ZERO_MEMORY, size + 1);
    if (!buf) { CloseHandle(hFile); write_console("Error: Out of memory\n"); return 0; }

    DWORD read = 0;
    ReadFile(hFile, buf, size, &read, NULL);
    buf[size] = '\0';
    CloseHandle(hFile);

    const char* p = buf;
    num_points = parse_int(&p);
    if (num_points < 3) {
        write_console("Error: Invalid number of points\n");
        HeapFree(heap_handle, 0, buf);
        return 0;
    }

    points = (double*)HeapAlloc(heap_handle, 0, (SIZE_T)num_points * 3 * sizeof(double));
    if (!points) {
        write_console("Error: Out of memory\n");
        HeapFree(heap_handle, 0, buf);
        return 0;
    }

    for (int i = 0; i < num_points * 3; i++) {
        points[i] = parse_double(&p);
    }

    HeapFree(heap_handle, 0, buf);
    return 1;
}

static void print_result(double area, int bi, int bj, int bk, int threads, double elapsed) {
    char buf[64];
    write_console("Max area: "); dtoa(area, buf, 6); write_console(buf); write_console("\n");
    write_console("Points indices: ");
    write_int(bi); write_console(", "); write_int(bj); write_console(", "); write_int(bk); write_console("\n");
    write_console("Coordinates:\n");
    dtoa(points[bi*3], buf, 6); write_console("("); write_console(buf); write_console(", ");
    dtoa(points[bi*3+1], buf, 6); write_console(buf); write_console(", ");
    dtoa(points[bi*3+2], buf, 6); write_console(buf); write_console(")\n");
    dtoa(points[bj*3], buf, 6); write_console("("); write_console(buf); write_console(", ");
    dtoa(points[bj*3+1], buf, 6); write_console(buf); write_console(", ");
    dtoa(points[bj*3+2], buf, 6); write_console(buf); write_console(")\n");
    dtoa(points[bk*3], buf, 6); write_console("("); write_console(buf); write_console(", ");
    dtoa(points[bk*3+1], buf, 6); write_console(buf); write_console(", ");
    dtoa(points[bk*3+2], buf, 6); write_console(buf); write_console(")\n");
    write_console("Threads used: "); write_int(threads); write_console("\n");
    write_console("Elapsed time: "); dtoa(elapsed, buf, 6); write_console(buf); write_console(" seconds\n");
}

static void run_sequential(void) {
    LARGE_INTEGER freq, start, end;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);

    double best_area = 0.0;
    int bi = -1, bj = -1, bk = -1;
    for (int i = 0; i < num_points - 2; i++)
        for (int j = i + 1; j < num_points - 1; j++)
            for (int k = j + 1; k < num_points; k++) {
                Point p1 = {points[i*3], points[i*3+1], points[i*3+2]};
                Point p2 = {points[j*3], points[j*3+1], points[j*3+2]};
                Point p3 = {points[k*3], points[k*3+1], points[k*3+2]};
                double area = calculate_area(p1, p2, p3);
                if (area > best_area) { best_area = area; bi = i; bj = j; bk = k; }
            }

    QueryPerformanceCounter(&end);
    double elapsed = (double)(end.QuadPart - start.QuadPart) / (double)freq.QuadPart;
    print_result(best_area, bi, bj, bk, 1, elapsed);
}

typedef struct { int thread_id; } ThreadData;

static DWORD WINAPI worker_thread(LPVOID lpParam) {
    (void)lpParam;
    double local_max = 0.0;
    int li = -1, lj = -1, lk = -1;

    while (1) {
        EnterCriticalSection(&cs);      /* <-- примитив синхронизации */
        int i = next_i++;
        LeaveCriticalSection(&cs);
        if (i >= num_points - 2) break;

        for (int j = i + 1; j < num_points - 1; j++)
            for (int k = j + 1; k < num_points; k++) {
                Point p1 = {points[i*3], points[i*3+1], points[i*3+2]};
                Point p2 = {points[j*3], points[j*3+1], points[j*3+2]};
                Point p3 = {points[k*3], points[k*3+1], points[k*3+2]};
                double area = calculate_area(p1, p2, p3);
                if (area > local_max) { local_max = area; li = i; lj = j; lk = k; }
            }
    }

    EnterCriticalSection(&cs);
    if (local_max > max_area_par) {
        max_area_par = local_max;
        best_i_par = li; best_j_par = lj; best_k_par = lk;
    }
    LeaveCriticalSection(&cs);
    return 0;
}

static void run_parallel(int max_threads) {
    max_area_par = 0.0;
    best_i_par = best_j_par = best_k_par = -1;
    next_i = 0;
    InitializeCriticalSection(&cs);

    LARGE_INTEGER freq, start, end;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);

    HANDLE* threads = (HANDLE*)HeapAlloc(heap_handle, 0, (SIZE_T)max_threads * sizeof(HANDLE));
    ThreadData* thread_data = (ThreadData*)HeapAlloc(heap_handle, 0, (SIZE_T)max_threads * sizeof(ThreadData));
    if (!threads || !thread_data) {
        write_console("Error: Out of memory\n");
        if (threads) HeapFree(heap_handle, 0, threads);
        if (thread_data) HeapFree(heap_handle, 0, thread_data);
        DeleteCriticalSection(&cs);
        return;
    }

    for (int i = 0; i < max_threads; i++) {
        thread_data[i].thread_id = i;
        threads[i] = CreateThread(NULL, 0, worker_thread, &thread_data[i], 0, NULL); /* <-- создание потока */
        if (threads[i] == NULL) {
            write_console("Error: Failed to create thread\n");
            for (int t = 0; t < i; t++) CloseHandle(threads[t]);
            HeapFree(heap_handle, 0, threads);
            HeapFree(heap_handle, 0, thread_data);
            DeleteCriticalSection(&cs);
            return;
        }
    }

    WaitForMultipleObjects((DWORD)max_threads, threads, TRUE, INFINITE);

    QueryPerformanceCounter(&end);
    double elapsed = (double)(end.QuadPart - start.QuadPart) / (double)freq.QuadPart;
    print_result(max_area_par, best_i_par, best_j_par, best_k_par, max_threads, elapsed);

    for (int i = 0; i < max_threads; i++) CloseHandle(threads[i]);
    HeapFree(heap_handle, 0, threads);
    HeapFree(heap_handle, 0, thread_data);
    DeleteCriticalSection(&cs);
}

int main(int argc, char* argv[]) {
    heap_handle = GetProcessHeap();

    if (argc < 3) {
        write_console("Usage:\n  seq <file>\n  par <threads> <file>\n");
        return 1;
    }

    int is_seq = (lstrcmpA(argv[1], "seq") == 0);
    int is_par = (lstrcmpA(argv[1], "par") == 0);
    int max_threads = 0;
    const char* filename = NULL;

    if (is_seq) {
        if (argc != 3) { write_console("Usage: seq <file>\n"); return 1; }
        filename = argv[2];
    } else if (is_par) {
        if (argc != 4) { write_console("Usage: par <threads> <file>\n"); return 1; }
        const char* p = argv[2];
        max_threads = parse_int(&p);
        if (max_threads <= 0) { write_console("Error: num_threads must be > 0\n"); return 1; }
        filename = argv[3];
    } else {
        write_console("Error: unknown mode\n");
        return 1;
    }

    if (!read_points(filename)) return 1;

    if (is_seq) run_sequential();
    else run_parallel(max_threads);

    if (points) HeapFree(heap_handle, 0, points);
    return 0;
}
