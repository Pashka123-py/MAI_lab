#include <stdlib.h>
#include "contract.h"

#ifdef _MSC_VER
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif

// Решето Эратосфена до b, затем подсчёт простых на [a, b]
EXPORT int prime_count(int a, int b) {
	if (a < 2) a = 2;
	if (b < a) return 0;

	char *composite = calloc((size_t)b + 1, 1);
	if (composite == NULL) return -1; // ошибка выделения памяти

	for (long long i = 2; i * i <= b; i++) {
		if (!composite[i]) {
			for (long long j = i * i; j <= b; j += i) composite[j] = 1;
		}
	}

	int count = 0;
	for (int n = a; n <= b; n++) {
		if (!composite[n]) count++;
	}
	free(composite);
	return count;
}

// Перевод в троичную систему. Строка выделяется через malloc, освобождает вызывающий
EXPORT char *convert(int x) {
	char tmp[80];
	int pos = 0;
	long long v = x;
	int neg = v < 0;
	if (neg) v = -v;

	if (v == 0) tmp[pos++] = '0';
	while (v > 0) {
		tmp[pos++] = (char)('0' + v % 3);
		v /= 3;
	}
	if (neg) tmp[pos++] = '-';

	char *res = malloc((size_t)pos + 1);
	if (res == NULL) return NULL;
	for (int i = 0; i < pos; i++) res[i] = tmp[pos - 1 - i];
	res[pos] = '\0';
	return res;
}