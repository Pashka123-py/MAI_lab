#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#include "contract.h"

static HMODULE libs[2];
static prime_count_func *prime_count_impl[2];
static convert_func *convert_impl[2];

// Загрузка библиотеки по относительному пути и поиск функций по контрактам
static int load_library(int idx, const char *path) {
	libs[idx] = LoadLibraryA(path);
	if (libs[idx] == NULL) {
		fprintf(stderr, "Error: failed to load library '%s'\n", path);
		return 0;
	}
	prime_count_impl[idx] = (prime_count_func *)GetProcAddress(libs[idx], "prime_count");
	convert_impl[idx] = (convert_func *)GetProcAddress(libs[idx], "convert");
	if (prime_count_impl[idx] == NULL || convert_impl[idx] == NULL) {
		fprintf(stderr, "Error: failed to find functions in '%s'\n", path);
		return 0;
	}
	return 1;
}

int main(int argc, char **argv) {
	if (argc < 3) {
		fprintf(stderr, "Usage: %s <lib1.dll> <lib2.dll>\n", argv[0]);
		return EXIT_FAILURE;
	}
	if (!load_library(0, argv[1]) || !load_library(1, argv[2])) {
		return EXIT_FAILURE;
	}

	int cur = 0; // индекс текущей реализации
	char line[256];
	printf("Commands: 0 (switch) | 1 a b | 2 x | q (quit)\n");
	printf("Current library: %s\n", argv[1]);

	while (printf("> "), fgets(line, sizeof(line), stdin) != NULL) {
		int cmd, a, b;
		if (line[0] == 'q') break;
		if (sscanf(line, "%d", &cmd) != 1) {
			printf("Error: invalid command\n");
			continue;
		}

		if (cmd == 0) {
			cur ^= 1;
			printf("Switched to library: %s\n", argv[cur + 1]);
		} else if (cmd == 1) {
			if (sscanf(line, "%d %d %d", &cmd, &a, &b) != 3) {
				printf("Error: expected 1 a b\n");
				continue;
			}
			printf("prime_count(%d, %d) = %d\n", a, b, prime_count_impl[cur](a, b));
		} else if (cmd == 2) {
			if (sscanf(line, "%d %d", &cmd, &a) != 2) {
				printf("Error: expected 2 x\n");
				continue;
			}
			char *s = convert_impl[cur](a);
			if (s == NULL) {
				printf("Error: out of memory\n");
				continue;
			}
			printf("convert(%d) = %s\n", a, s);
			free(s);
		} else {
			printf("Error: unknown command\n");
		}
	}

	FreeLibrary(libs[0]);
	FreeLibrary(libs[1]);
	return 0;
}