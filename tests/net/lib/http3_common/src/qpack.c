/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <string.h>

#include <zephyr/sys/util.h>
#include <zephyr/ztest.h>

#include "headers/qpack_internal.h"

/* "www.example.com", "custom-key" and "custom-value" in Huffman code, from
 * RFC 7541 Appendix C.4: QPACK uses the Huffman code of HPACK.
 */
#define HUFFMAN_WWW_EXAMPLE_COM                                                                    \
	0xf1, 0xe3, 0xc2, 0xe5, 0xf2, 0x3a, 0x6b, 0xa0, 0xab, 0x90, 0xf4, 0xff
#define HUFFMAN_CUSTOM_KEY   0x25, 0xa8, 0x49, 0xe9, 0x5b, 0xa9, 0x7d, 0x7f
#define HUFFMAN_CUSTOM_VALUE 0x25, 0xa8, 0x49, 0xe9, 0x5b, 0xb8, 0xe8, 0xb4, 0xbf

static struct qpack_scratch scratch;

static void expect_field(const struct qpack_field *field, const char *name, const char *value)
{
	zassert_equal(field->name_len, strlen(name), "Name of %zu bytes, expected %s",
		      field->name_len, name);
	zassert_mem_equal(field->name, name, field->name_len, "Wrong name, expected %s", name);
	zassert_equal(field->value_len, strlen(value), "Value of %zu bytes, expected %s",
		      field->value_len, value);
	zassert_mem_equal(field->value, value, field->value_len, "Wrong value, expected %s", value);
}

ZTEST(http3_qpack, test_int)
{
	/* The examples of RFC 7541 Appendix C.1, whose integers QPACK takes
	 * over, and the limits of a prefix
	 */
	static const struct {
		uint64_t value;
		int prefix_n;
		uint8_t prefix;
		size_t len;
		uint8_t encoded[4];
	} cases[] = {
		{ 10, 5, 0x00, 1, { 0x0a } },
		{ 10, 5, 0xe0, 1, { 0xea } },
		{ 1337, 5, 0x00, 3, { 0x1f, 0x9a, 0x0a } },
		{ 1337, 5, 0x20, 3, { 0x3f, 0x9a, 0x0a } },
		{ 42, 8, 0x00, 1, { 0x2a } },
		{ 6, 3, 0x20, 1, { 0x26 } },
		{ 7, 3, 0x20, 2, { 0x27, 0x00 } },
		{ 134, 3, 0x20, 2, { 0x27, 0x7f } },
		{ 135, 3, 0x20, 3, { 0x27, 0x80, 0x01 } },
		{ 254, 8, 0x00, 1, { 0xfe } },
		{ 255, 8, 0x00, 2, { 0xff, 0x00 } },
	};

	ARRAY_FOR_EACH_PTR(cases, c) {
		uint8_t buf[4];
		uint64_t value = UINT64_MAX;
		int ret;

		ret = qpack_encode_int(buf, sizeof(buf), c->prefix_n, c->prefix, c->value);
		zassert_equal(ret, c->len, "Encoding %llu returned %d", c->value, ret);
		zassert_mem_equal(buf, c->encoded, c->len, "Wrong encoding of %llu", c->value);

		ret = qpack_encode_int(buf, c->len - 1, c->prefix_n, c->prefix, c->value);
		zassert_equal(ret, -ENOSPC, "Encoding %llu into %zu bytes returned %d", c->value,
			      c->len - 1, ret);

		ret = qpack_decode_int(c->encoded, c->len, c->prefix_n, &value);
		zassert_equal(ret, c->len, "Decoding %llu returned %d", c->value, ret);
		zassert_equal(value, c->value, "Decoded %llu as %llu", c->value, value);

		ret = qpack_decode_int(c->encoded, c->len - 1, c->prefix_n, &value);
		zassert_equal(ret, -EINVAL, "Decoding %zu bytes of %llu returned %d", c->len - 1,
			      c->value, ret);
	}
}

ZTEST(http3_qpack, test_int_too_large)
{
	/* More continuation bytes than 64 bits can take */
	static const uint8_t encoded[] = {
		0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01,
	};
	uint64_t value;
	int ret;

	ret = qpack_decode_int(encoded, sizeof(encoded), 8, &value);
	zassert_equal(ret, -EBADMSG, "Decoding returned %d", ret);
}

ZTEST(http3_qpack, test_section_prefix)
{
	static const uint8_t no_dynamic_table[] = { 0x00, 0x00 };
	static const uint8_t dynamic_table[] = { 0x02, 0x00 };
	uint8_t buf[2];
	int ret;

	ret = qpack_encode_section_prefix(buf, sizeof(buf));
	zassert_equal(ret, sizeof(no_dynamic_table), "Encoding returned %d", ret);
	zassert_mem_equal(buf, no_dynamic_table, sizeof(no_dynamic_table), "Wrong prefix");

	ret = qpack_encode_section_prefix(buf, 1);
	zassert_equal(ret, -ENOSPC, "Encoding into 1 byte returned %d", ret);

	ret = qpack_decode_section_prefix(no_dynamic_table, sizeof(no_dynamic_table));
	zassert_equal(ret, sizeof(no_dynamic_table), "Decoding returned %d", ret);

	ret = qpack_decode_section_prefix(no_dynamic_table, 1);
	zassert_equal(ret, -EINVAL, "Decoding 1 byte returned %d", ret);

	ret = qpack_decode_section_prefix(no_dynamic_table, 0);
	zassert_equal(ret, -EINVAL, "Decoding nothing returned %d", ret);

	/* A Required Insert Count: the section needs the dynamic table */
	ret = qpack_decode_section_prefix(dynamic_table, sizeof(dynamic_table));
	zassert_equal(ret, -ENOTSUP, "Decoding a dynamic table prefix returned %d", ret);
}

ZTEST(http3_qpack, test_encode_field_lines)
{
	/* :status 200, entry 25, and :status 425, entry 70 that does not fit
	 * the prefix
	 */
	static const uint8_t indexed_25[] = { 0xd9 };
	static const uint8_t indexed_70[] = { 0xff, 0x07 };
	/* :status, taken from entry 25, with the value 201 */
	static const uint8_t name_ref[] = { 0x5f, 0x0a, 0x03, '2', '0', '1' };
	static const uint8_t literal[] = {
		0x27, 0x05, 'c', 'o', 'n', 't', 'e', 'n', 't', '-', 't', 'y', 'p', 'e',
		0x0a, 't', 'e', 'x', 't', '/', 'p', 'l', 'a', 'i', 'n',
	};
	static const uint8_t literal_empty_value[] = { 0x23, 'x', '-', 'a', 0x00 };
	uint8_t buf[32];
	int ret;

	ret = qpack_encode_indexed_field(buf, sizeof(buf), QPACK_STATIC_STATUS_200);
	zassert_equal(ret, sizeof(indexed_25), "Encoding returned %d", ret);
	zassert_mem_equal(buf, indexed_25, sizeof(indexed_25), "Wrong indexed field line");

	ret = qpack_encode_indexed_field(buf, sizeof(buf), QPACK_STATIC_STATUS_425);
	zassert_equal(ret, sizeof(indexed_70), "Encoding returned %d", ret);
	zassert_mem_equal(buf, indexed_70, sizeof(indexed_70), "Wrong indexed field line");

	ret = qpack_encode_literal_field_name_ref(buf, sizeof(buf), QPACK_STATIC_STATUS_200, "201",
						  3);
	zassert_equal(ret, sizeof(name_ref), "Encoding returned %d", ret);
	zassert_mem_equal(buf, name_ref, sizeof(name_ref), "Wrong literal with name reference");

	/* The name is written in lowercase, the value as it is */
	ret = qpack_encode_literal_field(buf, sizeof(buf), "Content-Type", 12, "text/plain", 10);
	zassert_equal(ret, sizeof(literal), "Encoding returned %d", ret);
	zassert_mem_equal(buf, literal, sizeof(literal), "Wrong literal field line");

	ret = qpack_encode_literal_field(buf, sizeof(buf), "x-a", 3, "", 0);
	zassert_equal(ret, sizeof(literal_empty_value), "Encoding returned %d", ret);
	zassert_mem_equal(buf, literal_empty_value, sizeof(literal_empty_value),
			  "Wrong literal field line without a value");
}

ZTEST(http3_qpack, test_encode_field_lines_no_space)
{
	uint8_t buf[32];
	int ret;

	ret = qpack_encode_indexed_field(buf, 0, QPACK_STATIC_STATUS_200);
	zassert_equal(ret, -ENOSPC, "Encoding into no buffer returned %d", ret);

	ret = qpack_encode_indexed_field(buf, 1, QPACK_STATIC_STATUS_425);
	zassert_equal(ret, -ENOSPC, "Encoding into 1 byte returned %d", ret);

	for (size_t i = 0; i < 6; i++) {
		ret = qpack_encode_literal_field_name_ref(buf, i, QPACK_STATIC_STATUS_200, "201",
							  3);
		zassert_equal(ret, -ENOSPC, "Encoding into %zu bytes returned %d", i, ret);
	}

	for (size_t i = 0; i < 25; i++) {
		ret = qpack_encode_literal_field(buf, i, "Content-Type", 12, "text/plain", 10);
		zassert_equal(ret, -ENOSPC, "Encoding into %zu bytes returned %d", i, ret);
	}
}

ZTEST(http3_qpack, test_decode_indexed_field)
{
	static const uint8_t method_get[] = { 0xd1 };
	static const uint8_t authority[] = { 0xc0 };
	static const uint8_t status_425[] = { 0xff, 0x07 };
	/* The static table ends at entry 98 */
	static const uint8_t entry_99[] = { 0xff, 0x24 };
	struct qpack_field field;
	int ret;

	ret = qpack_decode_field_line(method_get, sizeof(method_get), &field, &scratch);
	zassert_equal(ret, sizeof(method_get), "Decoding returned %d", ret);
	expect_field(&field, ":method", "GET");

	/* An entry without a value */
	ret = qpack_decode_field_line(authority, sizeof(authority), &field, &scratch);
	zassert_equal(ret, sizeof(authority), "Decoding returned %d", ret);
	expect_field(&field, ":authority", "");

	ret = qpack_decode_field_line(status_425, sizeof(status_425), &field, &scratch);
	zassert_equal(ret, sizeof(status_425), "Decoding returned %d", ret);
	expect_field(&field, ":status", "425");

	ret = qpack_decode_field_line(status_425, 1, &field, &scratch);
	zassert_equal(ret, -EINVAL, "Decoding a cut index returned %d", ret);

	ret = qpack_decode_field_line(entry_99, sizeof(entry_99), &field, &scratch);
	zassert_equal(ret, -ENOENT, "Decoding an unknown entry returned %d", ret);
}

ZTEST(http3_qpack, test_decode_literal_field_name_ref)
{
	static const uint8_t path[] = { 0x51, 0x05, '/', 't', 'e', 's', 't' };
	static const uint8_t authority_huffman[] = { 0x50, 0x8c, HUFFMAN_WWW_EXAMPLE_COM };
	/* user-agent, entry 95, that does not fit the prefix */
	static const uint8_t user_agent[] = { 0x5f, 0x50, 0x01, 'z' };
	static const uint8_t entry_99[] = { 0x5f, 0x54, 0x01, 'z' };
	/* An empty value with the Huffman flag */
	static const uint8_t empty_huffman_value[] = { 0x51, 0x80 };
	/* The N bit, never-indexed: authorization, entry 84, as encoders
	 * send it
	 */
	static const uint8_t never_indexed[] = { 0x7f, 0x45, 0x03, 'a', 'b', 'c' };
	static const uint8_t never_indexed_path[] = { 0x71, 0x01, '/' };
	struct qpack_field field;
	int ret;

	ret = qpack_decode_field_line(path, sizeof(path), &field, &scratch);
	zassert_equal(ret, sizeof(path), "Decoding returned %d", ret);
	expect_field(&field, ":path", "/test");

	ret = qpack_decode_field_line(empty_huffman_value, sizeof(empty_huffman_value), &field,
				      &scratch);
	zassert_equal(ret, sizeof(empty_huffman_value), "Decoding returned %d", ret);
	expect_field(&field, ":path", "");

	ret = qpack_decode_field_line(never_indexed, sizeof(never_indexed), &field, &scratch);
	zassert_equal(ret, sizeof(never_indexed), "Decoding returned %d", ret);
	expect_field(&field, "authorization", "abc");

	ret = qpack_decode_field_line(never_indexed_path, sizeof(never_indexed_path), &field,
				      &scratch);
	zassert_equal(ret, sizeof(never_indexed_path), "Decoding returned %d", ret);
	expect_field(&field, ":path", "/");

	ret = qpack_decode_field_line(authority_huffman, sizeof(authority_huffman), &field,
				      &scratch);
	zassert_equal(ret, sizeof(authority_huffman), "Decoding returned %d", ret);
	expect_field(&field, ":authority", "www.example.com");

	ret = qpack_decode_field_line(user_agent, sizeof(user_agent), &field, &scratch);
	zassert_equal(ret, sizeof(user_agent), "Decoding returned %d", ret);
	expect_field(&field, "user-agent", "z");

	ret = qpack_decode_field_line(entry_99, sizeof(entry_99), &field, &scratch);
	zassert_equal(ret, -ENOENT, "Decoding an unknown entry returned %d", ret);

	/* Cut anywhere, the field line is refused */
	for (size_t i = 0; i < sizeof(path); i++) {
		ret = qpack_decode_field_line(path, i, &field, &scratch);
		zassert_equal(ret, -EINVAL, "Decoding %zu bytes returned %d", i, ret);
	}
}

ZTEST(http3_qpack, test_decode_literal_field)
{
	static const uint8_t plain[] = { 0x26, 'x', '-', 't', 'e', 's', 't', 0x01, '1' };
	static const uint8_t huffman[] = {
		0x2f, 0x01, HUFFMAN_CUSTOM_KEY, 0x89, HUFFMAN_CUSTOM_VALUE,
	};
	/* The never-indexed flag makes no difference without a dynamic table */
	static const uint8_t never_indexed[] = { 0x33, 'x', '-', 'a', 0x01, 'b' };
	static const uint8_t empty_value[] = { 0x23, 'x', '-', 'a', 0x00 };
	static const uint8_t empty_huffman_value[] = { 0x23, 'x', '-', 'a', 0x80 };
	struct qpack_field field;
	int ret;

	ret = qpack_decode_field_line(plain, sizeof(plain), &field, &scratch);
	zassert_equal(ret, sizeof(plain), "Decoding returned %d", ret);
	expect_field(&field, "x-test", "1");

	ret = qpack_decode_field_line(huffman, sizeof(huffman), &field, &scratch);
	zassert_equal(ret, sizeof(huffman), "Decoding returned %d", ret);
	expect_field(&field, "custom-key", "custom-value");

	ret = qpack_decode_field_line(never_indexed, sizeof(never_indexed), &field, &scratch);
	zassert_equal(ret, sizeof(never_indexed), "Decoding returned %d", ret);
	expect_field(&field, "x-a", "b");

	ret = qpack_decode_field_line(empty_value, sizeof(empty_value), &field, &scratch);
	zassert_equal(ret, sizeof(empty_value), "Decoding returned %d", ret);
	expect_field(&field, "x-a", "");

	ret = qpack_decode_field_line(empty_huffman_value, sizeof(empty_huffman_value), &field,
				      &scratch);
	zassert_equal(ret, sizeof(empty_huffman_value), "Decoding returned %d", ret);
	expect_field(&field, "x-a", "");

	for (size_t i = 0; i < sizeof(plain); i++) {
		ret = qpack_decode_field_line(plain, i, &field, &scratch);
		zassert_equal(ret, -EINVAL, "Decoding %zu bytes returned %d", i, ret);
	}
}

ZTEST(http3_qpack, test_decode_dynamic_table_refused)
{
	/* An indexed field line and a literal with a name reference into the
	 * dynamic table, the latter also with the N bit, and their post-base
	 * forms (RFC 9204 Section 4.5)
	 */
	static const uint8_t field_lines[][4] = {
		{ 0x80 },
		{ 0x40, 0x01, 'a' },
		{ 0x60, 0x01, 'a' },
		{ 0x10 },
		{ 0x00, 0x01, 'a' },
	};
	struct qpack_field field;

	ARRAY_FOR_EACH_PTR(field_lines, line) {
		int ret = qpack_decode_field_line(*line, sizeof(*line), &field, &scratch);

		zassert_equal(ret, -ENOTSUP, "Decoding 0x%02x returned %d", (*line)[0], ret);
	}
}

ZTEST(http3_qpack, test_decode_huffman_string_limit)
{
	/* The 5-bit Huffman code of '0' is all zeroes: 160 bytes of it are
	 * 256 characters, as many as the scratch space holds, and 320 bytes
	 * are 512
	 */
	static uint8_t encoded[4 + 320];
	struct qpack_field field;
	int ret;

	encoded[0] = 0x51;
	encoded[1] = 0xff;
	encoded[2] = 0x21;

	ret = qpack_decode_field_line(encoded, 3 + 160, &field, &scratch);
	zassert_equal(ret, 3 + 160, "Decoding 256 characters returned %d", ret);
	zassert_equal(field.value_len, QPACK_HUFFMAN_DECODE_BUF_SIZE, "Decoded %zu characters",
		      field.value_len);
	zassert_equal(field.value[0], '0', "Decoded 0x%02x", field.value[0]);
	zassert_equal(field.value[field.value_len - 1], '0', "Decoded 0x%02x",
		      field.value[field.value_len - 1]);

	encoded[2] = 0xc1;
	encoded[3] = 0x01;

	ret = qpack_decode_field_line(encoded, sizeof(encoded), &field, &scratch);
	zassert_true(ret < 0, "Decoding 512 characters returned %d", ret);
}

ZTEST(http3_qpack, test_field_section)
{
	/* What an encoder writes, the decoder reads back */
	static const struct {
		const char *name;
		const char *value;
	} expected[] = {
		{ ":status", "200" },
		{ ":status", "418" },
		{ "content-type", "text/html; charset=utf-8" },
		{ "x-custom", "Value With Case" },
	};
	struct qpack_field field;
	uint8_t buf[128];
	size_t count = 0;
	int len = 0;
	int pos;
	int ret;

	ret = qpack_encode_section_prefix(buf, sizeof(buf));
	zassert_true(ret > 0, "Encoding the prefix returned %d", ret);
	len += ret;

	ret = qpack_encode_indexed_field(buf + len, sizeof(buf) - len, QPACK_STATIC_STATUS_200);
	zassert_true(ret > 0, "Encoding an indexed field line returned %d", ret);
	len += ret;

	ret = qpack_encode_literal_field_name_ref(buf + len, sizeof(buf) - len,
						  QPACK_STATIC_STATUS_200, "418", 3);
	zassert_true(ret > 0, "Encoding a literal with name reference returned %d", ret);
	len += ret;

	ret = qpack_encode_literal_field(buf + len, sizeof(buf) - len, "Content-Type", 12,
					 "text/html; charset=utf-8", 24);
	zassert_true(ret > 0, "Encoding a literal field line returned %d", ret);
	len += ret;

	ret = qpack_encode_literal_field(buf + len, sizeof(buf) - len, "X-Custom", 8,
					 "Value With Case", 15);
	zassert_true(ret > 0, "Encoding a literal field line returned %d", ret);
	len += ret;

	pos = qpack_decode_section_prefix(buf, len);
	zassert_equal(pos, 2, "Decoding the prefix returned %d", pos);

	while (pos < len) {
		zassert_true(count < ARRAY_SIZE(expected), "More field lines than encoded");

		ret = qpack_decode_field_line(buf + pos, len - pos, &field, &scratch);
		zassert_true(ret > 0, "Decoding field line %zu returned %d", count, ret);
		expect_field(&field, expected[count].name, expected[count].value);

		pos += ret;
		count++;
	}

	zassert_equal(count, ARRAY_SIZE(expected), "Decoded %zu field lines", count);
}

ZTEST_SUITE(http3_qpack, NULL, NULL, NULL, NULL, NULL);
