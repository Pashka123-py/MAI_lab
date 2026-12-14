#include <stdio.h>
#include <stdlib.h>

// Функции берутся из библиотеки, указанной при линковке
int prime_count(int a, int b);
char *convert(int x);

int main(void) {
	char line[256];
	printf("Commands: 1 a b | 2 x | q (quit)\n");

	while (printf("> "), fgets(line, sizeof(line), stdin) != NULL) {
		int cmd, a, b;
		if (line[0] == 'q') break;
		if (sscanf(line, "%d", &cmd) != 1) {
			printf("Error: invalid command\n");
			continue;
		}

		if (cmd == 1) {
			if (sscanf(line, "%d %d %d", &cmd, &a, &b) != 3) {
				printf("Error: expected 1 a b\n");
				continue;
			}
			printf("prime_count(%d, %d) = %d\n", a, b, prime_count(a, b));
		} else if (cmd == 2) {
			if (sscanf(line, "%d %d", &cmd, &a) != 2) {
				printf("Error: expected 2 x\n");
				continue;
			}
			char *s = convert(a);
			if (s == NULL) {
				printf("Error: out of memory\n");
				continue;
			}
			printf("convert(%d) = %s\n", a, s);
			free(s);
		} else {
			printf("Error: unknown command (0 is supported only by prog2)\n");
		}
	}
	return 0;
}