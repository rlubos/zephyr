/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>

#include "headers/http3_internal.h"

size_t h3_varint_size(uint64_t value)
{
	if (value <= 0x3f) {
		return 1;
	}

	if (value <= 0x3fff) {
		return 2;
	}

	if (value <= 0x3fffffff) {
		return 4;
	}

	return 8;
}

int h3_parse_varint(const uint8_t *buf, size_t buflen, uint64_t *value)
{
	uint8_t prefix;
	int len;

	if (buflen == 0) {
		return -EINVAL;
	}

	prefix = buf[0] >> 6;
	len = 1 << prefix;

	if ((size_t)len > buflen) {
		return -EINVAL;
	}

	*value = buf[0] & (0x3f);

	for (int i = 1; i < len; i++) {
		*value = (*value << 8) | buf[i];
	}

	return len;
}

int h3_encode_varint(uint8_t *buf, size_t buflen, uint64_t value)
{
	if (value <= 0x3f) {
		if (buflen < 1) {
			return -ENOSPC;
		}

		buf[0] = (uint8_t)value;
		return 1;
	}

	if (value <= 0x3fff) {
		if (buflen < 2) {
			return -ENOSPC;
		}

		buf[0] = (uint8_t)((value >> 8) | 0x40);
		buf[1] = (uint8_t)(value & 0xff);
		return 2;
	}

	if (value <= 0x3fffffff) {
		if (buflen < 4) {
			return -ENOSPC;
		}

		buf[0] = (uint8_t)((value >> 24) | 0x80);
		buf[1] = (uint8_t)((value >> 16) & 0xff);
		buf[2] = (uint8_t)((value >> 8) & 0xff);
		buf[3] = (uint8_t)(value & 0xff);
		return 4;
	}

	if (buflen < 8) {
		return -ENOSPC;
	}

	buf[0] = (uint8_t)((value >> 56) | 0xc0);
	buf[1] = (uint8_t)((value >> 48) & 0xff);
	buf[2] = (uint8_t)((value >> 40) & 0xff);
	buf[3] = (uint8_t)((value >> 32) & 0xff);
	buf[4] = (uint8_t)((value >> 24) & 0xff);
	buf[5] = (uint8_t)((value >> 16) & 0xff);
	buf[6] = (uint8_t)((value >> 8) & 0xff);
	buf[7] = (uint8_t)(value & 0xff);
	return 8;
}

int h3_encode_frame_header(uint8_t *buf, size_t buflen, uint64_t type, uint64_t payload_len)
{
	int type_len;
	int ret;

	type_len = h3_encode_varint(buf, buflen, type);
	if (type_len < 0) {
		return type_len;
	}

	ret = h3_encode_varint(buf + type_len, buflen - type_len, payload_len);
	if (ret < 0) {
		return ret;
	}

	return type_len + ret;
}

int h3_parse_frame_header(const uint8_t *buf, size_t buflen, uint64_t *type, uint64_t *frame_len)
{
	int consumed = 0;
	int ret;

	ret = h3_parse_varint(buf, buflen, type);
	if (ret < 0) {
		return ret;
	}

	consumed += ret;

	ret = h3_parse_varint(buf + consumed, buflen - consumed, frame_len);
	if (ret < 0) {
		return ret;
	}

	consumed += ret;

	return consumed;
}

int h3_encode_settings_frame(uint8_t *buf, size_t buflen, const struct h3_setting *settings,
			     size_t count)
{
	size_t payload_len = 0;
	int pos;
	int ret;

	for (size_t i = 0; i < count; i++) {
		payload_len += h3_varint_size(settings[i].id) + h3_varint_size(settings[i].value);
	}

	pos = h3_encode_frame_header(buf, buflen, H3_FRAME_SETTINGS, payload_len);
	if (pos < 0) {
		return pos;
	}

	for (size_t i = 0; i < count; i++) {
		ret = h3_encode_varint(buf + pos, buflen - pos, settings[i].id);
		if (ret < 0) {
			return ret;
		}

		pos += ret;

		ret = h3_encode_varint(buf + pos, buflen - pos, settings[i].value);
		if (ret < 0) {
			return ret;
		}

		pos += ret;
	}

	return pos;
}

int h3_parse_setting(const uint8_t *buf, size_t buflen, struct h3_setting *setting)
{
	int consumed;
	int ret;

	consumed = h3_parse_varint(buf, buflen, &setting->id);
	if (consumed < 0) {
		return consumed;
	}

	ret = h3_parse_varint(buf + consumed, buflen - consumed, &setting->value);
	if (ret < 0) {
		return ret;
	}

	return consumed + ret;
}
