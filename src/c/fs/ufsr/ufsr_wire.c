#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "Zend/zend_exceptions.h"
#include <string.h>

uint8_t raidkon_ufsr_wire_u8(const char *bytes, size_t len, int64_t offset)
{
	if (offset < 0 || (size_t) offset >= len) {
		return 0;
	}

	return (uint8_t) ((unsigned char) bytes[offset]);
}

uint16_t raidkon_ufsr_wire_u16le(const char *bytes, size_t len, int64_t offset)
{
	if (offset < 0 || (size_t) offset + 2 > len) {
		return 0;
	}

	return (uint16_t) (unsigned char) bytes[offset]
		| ((uint16_t) (unsigned char) bytes[offset + 1] << 8);
}

uint32_t raidkon_ufsr_wire_u32le(const char *bytes, size_t len, int64_t offset)
{
	if (offset < 0 || (size_t) offset + 4 > len) {
		return 0;
	}

	return (uint32_t) (unsigned char) bytes[offset]
		| ((uint32_t) (unsigned char) bytes[offset + 1] << 8)
		| ((uint32_t) (unsigned char) bytes[offset + 2] << 16)
		| ((uint32_t) (unsigned char) bytes[offset + 3] << 24);
}

uint64_t raidkon_ufsr_wire_u64le(const char *bytes, size_t len, int64_t offset)
{
	if (offset < 0 || (size_t) offset + 8 > len) {
		return 0;
	}

	uint64_t lo = raidkon_ufsr_wire_u32le(bytes, len, offset);
	uint64_t hi = raidkon_ufsr_wire_u32le(bytes, len, offset + 4);

	return lo | (hi << 32);
}

zend_string *raidkon_ufsr_wire_pack_u8(int value)
{
	char buf[1];

	buf[0] = (char) (value & 0xFF);

	return zend_string_init(buf, 1, 0);
}

zend_string *raidkon_ufsr_wire_pack_u16le(int value)
{
	char buf[2];

	buf[0] = (char) (value & 0xFF);
	buf[1] = (char) ((value >> 8) & 0xFF);

	return zend_string_init(buf, 2, 0);
}

zend_string *raidkon_ufsr_wire_pack_u32le(int value)
{
	char buf[4];

	buf[0] = (char) (value & 0xFF);
	buf[1] = (char) ((value >> 8) & 0xFF);
	buf[2] = (char) ((value >> 16) & 0xFF);
	buf[3] = (char) ((value >> 24) & 0xFF);

	return zend_string_init(buf, 4, 0);
}

zend_string *raidkon_ufsr_wire_pack_u64le(uint64_t value)
{
	char buf[8];
	uint32_t lo = (uint32_t) (value & 0xFFFFFFFFu);
	uint32_t hi = (uint32_t) (value >> 32);
	zend_string *part;

	part = raidkon_ufsr_wire_pack_u32le((int) lo);
	memcpy(buf, ZSTR_VAL(part), 4);
	zend_string_release(part);
	part = raidkon_ufsr_wire_pack_u32le((int) hi);
	memcpy(buf + 4, ZSTR_VAL(part), 4);
	zend_string_release(part);

	return zend_string_init(buf, 8, 0);
}

zend_string *raidkon_ufsr_wire_pack_u(int bits, int value)
{
	int bytes = (bits + 7) / 8;
	char buf[8] = {0};
	int i;

	if (bytes > 8) {
		bytes = 8;
	}
	for (i = 0; i < bytes; i++) {
		buf[i] = (char) ((value >> (8 * i)) & 0xFF);
	}

	return zend_string_init(buf, bytes, 0);
}

int raidkon_ufsr_wire_u_le(const char *bytes, size_t len, int offset, int bits)
{
	int bytes_count = (bits + 7) / 8;
	int value = 0;
	int i;

	for (i = 0; i < bytes_count; i++) {
		if ((size_t) offset + i >= len) {
			break;
		}
		value |= (int) (unsigned char) bytes[offset + i] << (8 * i);
	}

	return value;
}

zend_class_entry *raidkon_ufsr_lookup_class(const char *suffix)
{
	char name[256];
	zend_string *zs;
	zend_class_entry *ce;

	snprintf(name, sizeof(name), "%s%s", RAIDKON_UFSR_NS, suffix);
	zs = zend_string_init(name, strlen(name), 0);
	ce = zend_lookup_class(zs);
	zend_string_release(zs);

	return ce;
}

void raidkon_ufsr_throw_runtime(const char *message)
{
	zend_throw_exception(zend_ce_exception, message, 0);
}
