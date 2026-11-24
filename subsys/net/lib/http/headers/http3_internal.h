/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef HTTP3_INTERNAL_H_
#define HTTP3_INTERNAL_H_

#include <stddef.h>
#include <stdint.h>

/* HTTP/3 frame encoding and parsing shared by the HTTP/3 implementations.
 * All functions work on caller-provided buffers and perform no I/O.
 */

/* HTTP/3 frame types (RFC 9114 Section 7.2) */
#define H3_FRAME_DATA           0x00
#define H3_FRAME_HEADERS        0x01
#define H3_FRAME_CANCEL_PUSH    0x03
#define H3_FRAME_SETTINGS       0x04
#define H3_FRAME_PUSH_PROMISE   0x05
#define H3_FRAME_GOAWAY         0x07
#define H3_FRAME_MAX_PUSH_ID    0x0d

/* HTTP/3 settings identifiers (RFC 9114 Section 7.2.4.1, RFC 9204 Section 5) */
#define H3_SETTINGS_QPACK_MAX_TABLE_CAPACITY  0x01
#define H3_SETTINGS_MAX_FIELD_SECTION_SIZE    0x06
#define H3_SETTINGS_QPACK_BLOCKED_STREAMS     0x07

/* HTTP/3 unidirectional stream types (RFC 9114 Section 6.2) */
#define H3_UNI_STREAM_CONTROL        0x00
#define H3_UNI_STREAM_PUSH           0x01
#define H3_UNI_STREAM_QPACK_ENCODER  0x02
#define H3_UNI_STREAM_QPACK_DECODER  0x03

/* HTTP/3 error codes (RFC 9114 Section 8.1) */
#define H3_NO_ERROR                  0x0100
#define H3_GENERAL_PROTOCOL_ERROR    0x0101
#define H3_INTERNAL_ERROR            0x0102
#define H3_STREAM_CREATION_ERROR     0x0103
#define H3_CLOSED_CRITICAL_STREAM    0x0104
#define H3_FRAME_UNEXPECTED          0x0105
#define H3_FRAME_ERROR               0x0106
#define H3_EXCESSIVE_LOAD            0x0107
#define H3_ID_ERROR                  0x0108
#define H3_SETTINGS_ERROR            0x0109
#define H3_MISSING_SETTINGS          0x010a
#define H3_REQUEST_REJECTED          0x010b
#define H3_REQUEST_CANCELLED         0x010c
#define H3_REQUEST_INCOMPLETE        0x010d
#define H3_MESSAGE_ERROR             0x010e
#define H3_CONNECT_ERROR             0x010f
#define H3_VERSION_FALLBACK          0x0110

/* Largest encoded size of a variable-length integer (RFC 9000 Section 16). */
#define H3_VARINT_MAX_SIZE 8

/* Largest frame header: two variable-length integers, type and length. */
#define H3_FRAME_HEADER_MAX_SIZE (2 * H3_VARINT_MAX_SIZE)

/* A SETTINGS parameter. */
struct h3_setting {
	uint64_t id;
	uint64_t value;
};

/* Size of a variable-length integer on the wire. */
size_t h3_varint_size(uint64_t value);

/* Write a variable-length integer in its shortest form.
 *
 * Returns the number of bytes written, -ENOSPC when buflen is too small.
 */
int h3_encode_varint(uint8_t *buf, size_t buflen, uint64_t value);

/* Read a variable-length integer.
 *
 * Returns the number of bytes consumed, -EINVAL when the buffer does not hold
 * all of it.
 */
int h3_parse_varint(const uint8_t *buf, size_t buflen, uint64_t *value);

/* Write a frame header, the type of a frame and the length of its payload.
 *
 * Returns the number of bytes written, -ENOSPC when buflen is too small.
 */
int h3_encode_frame_header(uint8_t *buf, size_t buflen, uint64_t type, uint64_t payload_len);

/* Read a frame header.
 *
 * Returns the number of bytes consumed, -EINVAL when the buffer does not hold
 * all of it.
 */
int h3_parse_frame_header(const uint8_t *buf, size_t buflen, uint64_t *type, uint64_t *frame_len);

/* Write a complete SETTINGS frame.
 *
 * Returns the number of bytes written, -ENOSPC when buflen is too small.
 */
int h3_encode_settings_frame(uint8_t *buf, size_t buflen, const struct h3_setting *settings,
			     size_t count);

/* Read one parameter from the payload of a SETTINGS frame.
 *
 * Returns the number of bytes consumed, -EINVAL when the buffer does not hold
 * all of it.
 */
int h3_parse_setting(const uint8_t *buf, size_t buflen, struct h3_setting *setting);

#endif /* HTTP3_INTERNAL_H_ */
