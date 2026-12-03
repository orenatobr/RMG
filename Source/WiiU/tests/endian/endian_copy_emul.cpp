// BE emulation of rdram_copy_host_bytes on a little endian host. The BE host stores logical byte x at index x, the LE
// reference stores it at x ^ 3 and uses a plain memcpy over host indices (texturedRectBGCopy). The result must be equal
// on the logical bytes for any offsets, including offsets that differ modulo 4.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>

static void copyBE(uint8_t *rdram, uint32_t dstIdx, uint32_t srcIdx, uint32_t n) // rdram_copy_host_bytes, BYTE xor 0
{
	for (uint32_t i = 0; i < n; i++)
		rdram[((dstIdx + i) ^ 3) ^ 0] = rdram[((srcIdx + i) ^ 3) ^ 0];
}

int main()
{
	const uint32_t size = 512;
	int failures = 0;
	int plainMemcpyDiffers = 0;
	srand(7);
	for (int t = 0; t < 4000; t++) {
		uint8_t logical[size];
		for (auto &b : logical)
			b = static_cast<uint8_t>(rand());
		const uint32_t n = 1 + rand() % 40;
		const uint32_t d = 64 + rand() % 64;
		const uint32_t s = 192 + rand() % 64;
		uint8_t le[size], be[size], plain[size];
		for (uint32_t x = 0; x < size; x++)
			le[x ^ 3] = logical[x]; // LE host layout of the logical bytes
		memcpy(be, logical, size);     // BE host layout
		memcpy(plain, logical, size);
		memcpy(le + d, le + s, n);     // LE reference: host memcpy
		copyBE(be, d, s, n);           // helper, BE branch
		memcpy(plain + d, plain + s, n); // plain memcpy on BE
		for (uint32_t x = 0; x < size; x++) {
			if (le[x ^ 3] != be[x]) {
				failures++;
				break;
			}
		}
		for (uint32_t x = 0; x < size; x++) {
			if (le[x ^ 3] != plain[x]) {
				plainMemcpyDiffers++;
				break;
			}
		}
	}
	printf("copy emulation: helper BE branch vs LE memcpy: %s (%d failures in 4000)\n", failures ? "FAIL" : "PASS", failures);
	printf("copy emulation: plain memcpy on BE vs LE memcpy differs in %d of 4000 (expected, shows the helper is needed)\n", plainMemcpyDiffers);
	return failures ? 1 : 0;
}
