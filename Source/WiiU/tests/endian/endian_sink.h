/* Output sink and logging for the endian test. Shared by the golden generator and the Wii U test binary.
 *
 * Every case writes a canonical byte stream: numeric values are written big endian (N64 order), memory images
 * are written as the bytes the host stores. A case also self checks against the logical truth when it can.
 */
#ifndef ENDIAN_SINK_H
#define ENDIAN_SINK_H

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#if defined(__WIIU__)
#include <coreinit/debug.h>
#define ENDIAN_LOG(...) OSReport(__VA_ARGS__)
#else
#define ENDIAN_LOG(...) printf(__VA_ARGS__)
#endif

struct EndianCase {
	std::string name;
	std::vector<uint8_t> data;
	bool selfOk;
};

class EndianSink {
public:
	void begin(const char *name)
	{
		cases_.push_back(EndianCase{name, {}, true});
	}

	void bytes(const void *p, size_t n)
	{
		const uint8_t *b = static_cast<const uint8_t *>(p);
		cases_.back().data.insert(cases_.back().data.end(), b, b + n);
	}

	void be8(uint8_t v) { bytes(&v, 1); }

	void be16(uint16_t v)
	{
		const uint8_t b[2] = {static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v)};
		bytes(b, 2);
	}

	void be32(uint32_t v)
	{
		be16(static_cast<uint16_t>(v >> 16));
		be16(static_cast<uint16_t>(v));
	}

	void be64(uint64_t v)
	{
		be32(static_cast<uint32_t>(v >> 32));
		be32(static_cast<uint32_t>(v));
	}

	// Records a logical self check failure for the current case.
	void check(bool ok)
	{
		if (!ok)
			cases_.back().selfOk = false;
	}

	const std::vector<EndianCase> &cases() const { return cases_; }

private:
	std::vector<EndianCase> cases_;
};

#endif /* ENDIAN_SINK_H */
