/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include <zephyr/net/http/hpack.h>
#include <zephyr/sys/util.h>

#include "headers/qpack_internal.h"

struct qpack_static_entry {
	const char *name;
	const char *value;
};

static const struct qpack_static_entry qpack_static_table[] = {
	[0] = { .name = ":authority", .value = NULL },
	[1] = { .name = ":path", .value = "/" },
	[2] = { .name = "age", .value = "0" },
	[3] = { .name = "content-disposition", .value = NULL },
	[4] = { .name = "content-length", .value = "0" },
	[5] = { .name = "cookie", .value = NULL },
	[6] = { .name = "date", .value = NULL },
	[7] = { .name = "etag", .value = NULL },
	[8] = { .name = "if-modified-since", .value = NULL },
	[9] = { .name = "if-none-match", .value = NULL },
	[10] = { .name = "last-modified", .value = NULL },
	[11] = { .name = "link", .value = NULL },
	[12] = { .name = "location", .value = NULL },
	[13] = { .name = "referer", .value = NULL },
	[14] = { .name = "set-cookie", .value = NULL },
	[15] = { .name = ":method", .value = "CONNECT" },
	[16] = { .name = ":method", .value = "DELETE" },
	[17] = { .name = ":method", .value = "GET" },
	[18] = { .name = ":method", .value = "HEAD" },
	[19] = { .name = ":method", .value = "OPTIONS" },
	[20] = { .name = ":method", .value = "POST" },
	[21] = { .name = ":method", .value = "PUT" },
	[22] = { .name = ":scheme", .value = "http" },
	[23] = { .name = ":scheme", .value = "https" },
	[24] = { .name = ":status", .value = "103" },
	[25] = { .name = ":status", .value = "200" },
	[26] = { .name = ":status", .value = "304" },
	[27] = { .name = ":status", .value = "404" },
	[28] = { .name = ":status", .value = "503" },
	[29] = { .name = "accept", .value = "*/*" },
	[30] = { .name = "accept", .value = "application/dns-message" },
	[31] = { .name = "accept-encoding", .value = "gzip, deflate, br" },
	[32] = { .name = "accept-ranges", .value = "bytes" },
	[33] = { .name = "access-control-allow-headers", .value = "cache-control" },
	[34] = { .name = "access-control-allow-headers", .value = "content-type" },
	[35] = { .name = "access-control-allow-origin", .value = "*" },
	[36] = { .name = "cache-control", .value = "max-age=0" },
	[37] = { .name = "cache-control", .value = "max-age=2592000" },
	[38] = { .name = "cache-control", .value = "max-age=604800" },
	[39] = { .name = "cache-control", .value = "no-cache" },
	[40] = { .name = "cache-control", .value = "no-store" },
	[41] = { .name = "cache-control", .value = "public, max-age=31536000" },
	[42] = { .name = "content-encoding", .value = "br" },
	[43] = { .name = "content-encoding", .value = "gzip" },
	[44] = { .name = "content-type", .value = "application/dns-message" },
	[45] = { .name = "content-type", .value = "application/javascript" },
	[46] = { .name = "content-type", .value = "application/json" },
	[47] = { .name = "content-type", .value = "application/x-www-form-urlencoded" },
	[48] = { .name = "content-type", .value = "image/gif" },
	[49] = { .name = "content-type", .value = "image/jpeg" },
	[50] = { .name = "content-type", .value = "image/png" },
	[51] = { .name = "content-type", .value = "text/css" },
	[52] = { .name = "content-type", .value = "text/html; charset=utf-8" },
	[53] = { .name = "content-type", .value = "text/plain" },
	[54] = { .name = "content-type", .value = "text/plain;charset=utf-8" },
	[55] = { .name = "range", .value = "bytes=0-" },
	[56] = { .name = "strict-transport-security", .value = "max-age=31536000" },
	[57] = {
		.name = "strict-transport-security",
		.value = "max-age=31536000; includesubdomains",
	},
	[58] = {
		.name = "strict-transport-security",
		.value = "max-age=31536000; includesubdomains; preload",
	},
	[59] = { .name = "vary", .value = "accept-encoding" },
	[60] = { .name = "vary", .value = "origin" },
	[61] = { .name = "x-content-type-options", .value = "nosniff" },
	[62] = { .name = "x-xss-protection", .value = "1; mode=block" },
	[63] = { .name = ":status", .value = "100" },
	[64] = { .name = ":status", .value = "204" },
	[65] = { .name = ":status", .value = "206" },
	[66] = { .name = ":status", .value = "302" },
	[67] = { .name = ":status", .value = "400" },
	[68] = { .name = ":status", .value = "403" },
	[69] = { .name = ":status", .value = "421" },
	[70] = { .name = ":status", .value = "425" },
	[71] = { .name = ":status", .value = "500" },
	[72] = { .name = "accept-language", .value = NULL },
	[73] = { .name = "access-control-allow-credentials", .value = "FALSE" },
	[74] = { .name = "access-control-allow-credentials", .value = "TRUE" },
	[75] = { .name = "access-control-allow-headers", .value = "*" },
	[76] = { .name = "access-control-allow-methods", .value = "get" },
	[77] = { .name = "access-control-allow-methods", .value = "get, post, options" },
	[78] = { .name = "access-control-allow-methods", .value = "options" },
	[79] = { .name = "access-control-expose-headers", .value = "content-length" },
	[80] = { .name = "access-control-request-headers", .value = "content-type" },
	[81] = { .name = "access-control-request-method", .value = "get" },
	[82] = { .name = "access-control-request-method", .value = "post" },
	[83] = { .name = "alt-svc", .value = "clear" },
	[84] = { .name = "authorization", .value = NULL },
	[85] = {
		.name = "content-security-policy",
		.value = "script-src 'none'; object-src 'none'; base-uri 'none'",
	},
	[86] = { .name = "early-data", .value = "1" },
	[87] = { .name = "expect-ct", .value = NULL },
	[88] = { .name = "forwarded", .value = NULL },
	[89] = { .name = "if-range", .value = NULL },
	[90] = { .name = "origin", .value = NULL },
	[91] = { .name = "purpose", .value = "prefetch" },
	[92] = { .name = "server", .value = NULL },
	[93] = { .name = "timing-allow-origin", .value = "*" },
	[94] = { .name = "upgrade-insecure-requests", .value = "1" },
	[95] = { .name = "user-agent", .value = NULL },
	[96] = { .name = "x-forwarded-for", .value = NULL },
	[97] = { .name = "x-frame-options", .value = "deny" },
	[98] = { .name = "x-frame-options", .value = "sameorigin" },
};

int qpack_decode_int(const uint8_t *buf, size_t buflen, int prefix_n, uint64_t *value)
{
	uint8_t max_first;
	int consumed;
	uint64_t shift;
	uint8_t b;

	if (buflen == 0) {
		return -EINVAL;
	}

	max_first = (1 << prefix_n) - 1;
	*value = buf[0] & max_first;
	consumed = 1;

	if (*value < max_first) {
		return consumed;
	}

	/* Multi-byte integer */
	shift = 0;

	do {
		if (consumed >= (int)buflen) {
			return -EINVAL;
		}

		/* Nine continuation bytes carry 63 bits, which cannot overflow the
		 * accumulator. Anything longer is too large to be a valid length or
		 * index, so reject it rather than let the value wrap.
		 */
		if (shift > 56U) {
			return -EBADMSG;
		}

		b = buf[consumed];
		*value += (uint64_t)(b & 0x7f) << shift;
		shift += 7;
		consumed++;
	} while (b & 0x80);

	return consumed;
}

int qpack_encode_int(uint8_t *buf, size_t buflen, int prefix_n, uint8_t prefix, uint64_t value)
{
	uint8_t max_first;
	int pos = 0;

	if (buflen == 0) {
		return -ENOSPC;
	}

	max_first = (1 << prefix_n) - 1;

	if (value < max_first) {
		buf[0] = prefix | (uint8_t)value;
		return 1;
	}

	buf[pos++] = prefix | max_first;
	value -= max_first;

	while (value >= 128) {
		if (pos >= (int)buflen) {
			return -ENOSPC;
		}

		buf[pos++] = (uint8_t)(0x80 | (value & 0x7f));
		value >>= 7;
	}

	if (pos >= (int)buflen) {
		return -ENOSPC;
	}

	buf[pos++] = (uint8_t)value;

	return pos;
}

static int qpack_static_entry_get(uint64_t index,
				  const struct qpack_static_entry **entry)
{
	if (index >= ARRAY_SIZE(qpack_static_table)) {
		return -ENOENT;
	}

	*entry = &qpack_static_table[index];

	if ((*entry)->name == NULL) {
		return -ENOENT;
	}

	return 0;
}

/* Write a string literal: its length, with a prefix of prefix_n bits below
 * the bits given in prefix, then the string itself.
 */
static int qpack_encode_string(uint8_t *buf, size_t buflen, int prefix_n, uint8_t prefix,
			       const char *str, size_t len, bool lowercase)
{
	int pos;

	pos = qpack_encode_int(buf, buflen, prefix_n, prefix, len);
	if (pos < 0) {
		return pos;
	}

	if (len > buflen - pos) {
		return -ENOSPC;
	}

	if (lowercase) {
		for (size_t i = 0; i < len; i++) {
			buf[pos + i] = tolower((unsigned char)str[i]);
		}
	} else {
		memcpy(buf + pos, str, len);
	}

	return pos + len;
}

int qpack_encode_section_prefix(uint8_t *buf, size_t buflen)
{
	if (buflen < 2) {
		return -ENOSPC;
	}

	buf[0] = 0x00; /* Required Insert Count = 0 */
	buf[1] = 0x00; /* Delta Base = 0 */

	return 2;
}

int qpack_encode_indexed_field(uint8_t *buf, size_t buflen, uint64_t index)
{
	return qpack_encode_int(buf, buflen, 6, QPACK_INDEXED_STATIC, index);
}

int qpack_encode_literal_field_name_ref(uint8_t *buf, size_t buflen, uint64_t name_index,
					const char *value, size_t value_len)
{
	int pos;
	int ret;

	pos = qpack_encode_int(buf, buflen, 4, QPACK_LIT_NAME_REF_STATIC, name_index);
	if (pos < 0) {
		return pos;
	}

	ret = qpack_encode_string(buf + pos, buflen - pos, 7, 0x00, value, value_len, false);
	if (ret < 0) {
		return ret;
	}

	return pos + ret;
}

int qpack_encode_literal_field(uint8_t *buf, size_t buflen, const char *name, size_t name_len,
			       const char *value, size_t value_len)
{
	int pos;
	int ret;

	pos = qpack_encode_string(buf, buflen, 3, QPACK_LIT_WITHOUT_NAME_REF, name, name_len, true);
	if (pos < 0) {
		return pos;
	}

	ret = qpack_encode_string(buf + pos, buflen - pos, 7, 0x00, value, value_len, false);
	if (ret < 0) {
		return ret;
	}

	return pos + ret;
}

/* Read a string literal whose length has a prefix of prefix_n bits, with the
 * Huffman flag in the bit above it. A Huffman-coded string is decoded into
 * the scratch space.
 */
static int qpack_decode_string(const uint8_t *buf, size_t buflen, int prefix_n, uint8_t *scratch,
			       size_t scratch_len, const char **str, size_t *str_len)
{
	uint64_t len;
	bool huffman;
	int pos;
	int ret;

	if (buflen == 0) {
		return -EINVAL;
	}

	huffman = (buf[0] & BIT(prefix_n)) != 0;

	pos = qpack_decode_int(buf, buflen, prefix_n, &len);
	if (pos < 0) {
		return pos;
	}

	if (len > buflen - pos) {
		return -EINVAL;
	}

	/* An empty string is the same in either coding */
	if (huffman && len > 0) {
		ret = http_hpack_huffman_decode(buf + pos, len, scratch, scratch_len);
		if (ret < 0) {
			return ret;
		}

		*str = scratch;
		*str_len = ret;
	} else {
		*str = buf + pos;
		*str_len = len;
	}

	return pos + len;
}

int qpack_decode_section_prefix(const uint8_t *buf, size_t buflen)
{
	uint64_t required_insert_count;
	uint64_t delta_base;
	int pos;
	int ret;

	pos = qpack_decode_int(buf, buflen, 8, &required_insert_count);
	if (pos < 0) {
		return pos;
	}

	if (required_insert_count != 0) {
		return -ENOTSUP;
	}

	ret = qpack_decode_int(buf + pos, buflen - pos, 7, &delta_base);
	if (ret < 0) {
		return ret;
	}

	return pos + ret;
}

int qpack_decode_field_line(const uint8_t *buf, size_t buflen, struct qpack_field *field,
			    struct qpack_scratch *scratch)
{
	const struct qpack_static_entry *entry;
	uint64_t index;
	int pos;
	int ret;

	if (buflen == 0) {
		return -EINVAL;
	}

	if ((buf[0] & QPACK_INDEXED_STATIC_MASK) == QPACK_INDEXED_STATIC) {
		pos = qpack_decode_int(buf, buflen, 6, &index);
		if (pos < 0) {
			return pos;
		}

		ret = qpack_static_entry_get(index, &entry);
		if (ret < 0) {
			return ret;
		}

		field->name = entry->name;
		field->name_len = strlen(entry->name);
		field->value = entry->value != NULL ? entry->value : "";
		field->value_len = strlen(field->value);

		return pos;
	}

	if ((buf[0] & QPACK_LIT_NAME_REF_MASK) == QPACK_LIT_NAME_REF_STATIC) {
		pos = qpack_decode_int(buf, buflen, 4, &index);
		if (pos < 0) {
			return pos;
		}

		ret = qpack_static_entry_get(index, &entry);
		if (ret < 0) {
			return ret;
		}

		field->name = entry->name;
		field->name_len = strlen(entry->name);
	} else if ((buf[0] & QPACK_LIT_WITHOUT_NAME_MASK) == QPACK_LIT_WITHOUT_NAME_REF) {
		pos = qpack_decode_string(buf, buflen, 3, scratch->name, sizeof(scratch->name),
					  &field->name, &field->name_len);
		if (pos < 0) {
			return pos;
		}
	} else {
		/* A reference to the dynamic table */
		return -ENOTSUP;
	}

	ret = qpack_decode_string(buf + pos, buflen - pos, 7, scratch->value,
				  sizeof(scratch->value), &field->value, &field->value_len);
	if (ret < 0) {
		return ret;
	}

	return pos + ret;
}
