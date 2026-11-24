/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <string.h>

#include <zephyr/sys/util.h>
#include <zephyr/ztest.h>

#include "headers/http3_internal.h"

ZTEST(http3_frame, test_varint_encode)
{
	/* The examples of RFC 9000 Appendix A.1 and the limits of each size */
	static const struct {
		uint64_t value;
		size_t len;
		uint8_t encoded[H3_VARINT_MAX_SIZE];
	} cases[] = {
		{ 0, 1, { 0x00 } },
		{ 37, 1, { 0x25 } },
		{ 63, 1, { 0x3f } },
		{ 64, 2, { 0x40, 0x40 } },
		{ 15293, 2, { 0x7b, 0xbd } },
		{ 16383, 2, { 0x7f, 0xff } },
		{ 16384, 4, { 0x80, 0x00, 0x40, 0x00 } },
		{ 494878333, 4, { 0x9d, 0x7f, 0x3e, 0x7d } },
		{ 1073741823, 4, { 0xbf, 0xff, 0xff, 0xff } },
		{ 1073741824, 8, { 0xc0, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00 } },
		{ 151288809941952652ULL, 8, { 0xc2, 0x19, 0x7c, 0x5e, 0xff, 0x14, 0xe8, 0x8c } },
		{ 4611686018427387903ULL, 8, { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff } },
	};

	ARRAY_FOR_EACH_PTR(cases, c) {
		uint8_t buf[H3_VARINT_MAX_SIZE];
		uint64_t value = UINT64_MAX;
		int ret;

		zassert_equal(h3_varint_size(c->value), c->len, "Wrong size for %llu", c->value);

		ret = h3_encode_varint(buf, sizeof(buf), c->value);
		zassert_equal(ret, c->len, "Encoding %llu returned %d", c->value, ret);
		zassert_mem_equal(buf, c->encoded, c->len, "Wrong encoding of %llu", c->value);

		ret = h3_encode_varint(buf, c->len - 1, c->value);
		zassert_equal(ret, -ENOSPC, "Encoding %llu into %zu bytes returned %d", c->value,
			      c->len - 1, ret);

		ret = h3_parse_varint(c->encoded, c->len, &value);
		zassert_equal(ret, c->len, "Parsing %llu returned %d", c->value, ret);
		zassert_equal(value, c->value, "Parsed %llu as %llu", c->value, value);

		ret = h3_parse_varint(c->encoded, c->len - 1, &value);
		zassert_equal(ret, -EINVAL, "Parsing %zu bytes of %llu returned %d", c->len - 1,
			      c->value, ret);
	}
}

ZTEST(http3_frame, test_varint_parse_longer_form)
{
	/* A value does not have to use its shortest form (RFC 9000 Section 16) */
	static const uint8_t two_bytes[] = { 0x40, 0x25 };
	static const uint8_t eight_bytes[] = { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x25 };
	uint64_t value;
	int ret;

	ret = h3_parse_varint(two_bytes, sizeof(two_bytes), &value);
	zassert_equal(ret, sizeof(two_bytes), "Parsing returned %d", ret);
	zassert_equal(value, 37, "Parsed %llu", value);

	ret = h3_parse_varint(eight_bytes, sizeof(eight_bytes), &value);
	zassert_equal(ret, sizeof(eight_bytes), "Parsing returned %d", ret);
	zassert_equal(value, 37, "Parsed %llu", value);
}

ZTEST(http3_frame, test_varint_parse_stops_at_end)
{
	/* What follows the integer is left alone */
	static const uint8_t data[] = { 0x7b, 0xbd, 0xff, 0xff };
	uint64_t value;
	int ret;

	ret = h3_parse_varint(data, sizeof(data), &value);
	zassert_equal(ret, 2, "Parsing returned %d", ret);
	zassert_equal(value, 15293, "Parsed %llu", value);
}

ZTEST(http3_frame, test_frame_header)
{
	static const uint8_t headers_300[] = { H3_FRAME_HEADERS, 0x41, 0x2c };
	static const uint8_t data_0[] = { H3_FRAME_DATA, 0x00 };
	/* A reserved frame type, 0x1f * N + 0x21 (RFC 9114 Section 7.2.8) */
	static const uint8_t reserved_5[] = { 0x40, 0x40, 0x05 };
	uint8_t buf[H3_FRAME_HEADER_MAX_SIZE];
	uint64_t type;
	uint64_t len;
	int ret;

	ret = h3_encode_frame_header(buf, sizeof(buf), H3_FRAME_HEADERS, 300);
	zassert_equal(ret, sizeof(headers_300), "Encoding returned %d", ret);
	zassert_mem_equal(buf, headers_300, sizeof(headers_300), "Wrong HEADERS frame header");

	ret = h3_encode_frame_header(buf, sizeof(buf), H3_FRAME_DATA, 0);
	zassert_equal(ret, sizeof(data_0), "Encoding returned %d", ret);
	zassert_mem_equal(buf, data_0, sizeof(data_0), "Wrong DATA frame header");

	ret = h3_encode_frame_header(buf, sizeof(buf), 0x40, 5);
	zassert_equal(ret, sizeof(reserved_5), "Encoding returned %d", ret);
	zassert_mem_equal(buf, reserved_5, sizeof(reserved_5), "Wrong reserved frame header");

	ret = h3_encode_frame_header(buf, sizeof(buf), UINT32_MAX, UINT32_MAX);
	zassert_equal(ret, H3_FRAME_HEADER_MAX_SIZE, "Encoding returned %d", ret);

	ret = h3_parse_frame_header(headers_300, sizeof(headers_300), &type, &len);
	zassert_equal(ret, sizeof(headers_300), "Parsing returned %d", ret);
	zassert_equal(type, H3_FRAME_HEADERS, "Parsed type %llu", type);
	zassert_equal(len, 300, "Parsed length %llu", len);

	ret = h3_parse_frame_header(reserved_5, sizeof(reserved_5), &type, &len);
	zassert_equal(ret, sizeof(reserved_5), "Parsing returned %d", ret);
	zassert_equal(type, 0x40, "Parsed type %llu", type);
	zassert_equal(len, 5, "Parsed length %llu", len);
}

ZTEST(http3_frame, test_frame_header_no_space)
{
	uint8_t buf[H3_FRAME_HEADER_MAX_SIZE];
	int ret;

	/* No room for the type, then none for the length */
	ret = h3_encode_frame_header(buf, 0, H3_FRAME_HEADERS, 300);
	zassert_equal(ret, -ENOSPC, "Encoding into no buffer returned %d", ret);

	ret = h3_encode_frame_header(buf, 1, H3_FRAME_HEADERS, 300);
	zassert_equal(ret, -ENOSPC, "Encoding into 1 byte returned %d", ret);

	ret = h3_encode_frame_header(buf, 2, H3_FRAME_HEADERS, 300);
	zassert_equal(ret, -ENOSPC, "Encoding into 2 bytes returned %d", ret);
}

ZTEST(http3_frame, test_frame_header_incomplete)
{
	static const uint8_t headers_300[] = { H3_FRAME_HEADERS, 0x41, 0x2c };
	uint64_t type;
	uint64_t len;

	for (size_t i = 0; i < sizeof(headers_300); i++) {
		int ret = h3_parse_frame_header(headers_300, i, &type, &len);

		zassert_equal(ret, -EINVAL, "Parsing %zu bytes returned %d", i, ret);
	}
}

ZTEST(http3_frame, test_settings_frame)
{
	static const struct h3_setting settings[] = {
		{ .id = H3_SETTINGS_QPACK_MAX_TABLE_CAPACITY, .value = 0 },
		{ .id = H3_SETTINGS_MAX_FIELD_SECTION_SIZE, .value = 16384 },
		{ .id = H3_SETTINGS_QPACK_BLOCKED_STREAMS, .value = 0 },
	};
	static const uint8_t expected[] = {
		H3_FRAME_SETTINGS, 0x09,
		0x01, 0x00,
		0x06, 0x80, 0x00, 0x40, 0x00,
		0x07, 0x00,
	};
	static const uint8_t empty[] = { H3_FRAME_SETTINGS, 0x00 };
	uint8_t buf[32];
	int ret;

	ret = h3_encode_settings_frame(buf, sizeof(buf), settings, ARRAY_SIZE(settings));
	zassert_equal(ret, sizeof(expected), "Encoding returned %d", ret);
	zassert_mem_equal(buf, expected, sizeof(expected), "Wrong SETTINGS frame");

	ret = h3_encode_settings_frame(buf, sizeof(buf), NULL, 0);
	zassert_equal(ret, sizeof(empty), "Encoding no settings returned %d", ret);
	zassert_mem_equal(buf, empty, sizeof(empty), "Wrong empty SETTINGS frame");

	for (size_t i = 0; i < sizeof(expected); i++) {
		ret = h3_encode_settings_frame(buf, i, settings, ARRAY_SIZE(settings));
		zassert_equal(ret, -ENOSPC, "Encoding into %zu bytes returned %d", i, ret);
	}
}

ZTEST(http3_frame, test_setting_parse)
{
	/* The payload of a SETTINGS frame, with an identifier that needs two
	 * bytes at the end
	 */
	static const uint8_t payload[] = {
		0x01, 0x00,
		0x06, 0x80, 0x00, 0x40, 0x00,
		0x40, 0x40, 0x7b, 0xbd,
	};
	static const struct h3_setting expected[] = {
		{ .id = H3_SETTINGS_QPACK_MAX_TABLE_CAPACITY, .value = 0 },
		{ .id = H3_SETTINGS_MAX_FIELD_SECTION_SIZE, .value = 16384 },
		{ .id = 0x40, .value = 15293 },
	};
	struct h3_setting setting;
	size_t pos = 0;
	int ret;

	ARRAY_FOR_EACH_PTR(expected, e) {
		ret = h3_parse_setting(payload + pos, sizeof(payload) - pos, &setting);
		zassert_true(ret > 0, "Parsing at %zu returned %d", pos, ret);
		zassert_equal(setting.id, e->id, "Parsed identifier %llu", setting.id);
		zassert_equal(setting.value, e->value, "Parsed value %llu", setting.value);

		pos += ret;
	}

	zassert_equal(pos, sizeof(payload), "Parsed %zu bytes", pos);

	/* A parameter cut short, in its identifier or in its value */
	for (size_t i = 0; i < 4; i++) {
		ret = h3_parse_setting(payload + 7, i, &setting);
		zassert_equal(ret, -EINVAL, "Parsing %zu bytes returned %d", i, ret);
	}
}

ZTEST_SUITE(http3_frame, NULL, NULL, NULL, NULL, NULL);
