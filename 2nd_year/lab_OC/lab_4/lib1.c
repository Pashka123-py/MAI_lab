#include <stdlib.h>
#include "contract.h"

#ifdef _MSC_VER
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif

// Наивный алгоритм: проверяем делимость на все предыдущие числа
EXPORT int prime_count(int a, int b) {
	int count = 0;
	if (a < 2) a = 2;
	for (int n = a; n <= b; n++) {
		int is_prime = 1;
		for (int d = 2; d < n; d++) {
			if (n % d == 0) {
				is_prime = 0;
				break;
			}
		}
		count += is_prime;
	}
	return count;
}

// Перевод в двоичную систему. Строка выделяется через malloc, освобождает вызывающий
EXPORT char *convert(int x) {
	char tmp[80];
	int pos = 0;
	long long v = x;
	int neg = v < 0;
	if (neg) v = -v;

	if (v == 0) tmp[pos++] = '0';
	while (v > 0) {
		tmp[pos++] = (char)('0' + v % 2);
		v /= 2;
	}
	if (neg) tmp[pos++] = '-';

	char *res = malloc((size_t)pos + 1);
	if (res == NULL) return NULL;
	for (int i = 0; i < pos; i++) res[i] = tmp[pos - 1 - i];
	res[pos] = '\0';
	return res;
}