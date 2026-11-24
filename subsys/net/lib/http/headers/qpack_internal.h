/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef QPACK_INTERNAL_H_
#define QPACK_INTERNAL_H_

#include <stddef.h>
#include <stdint.h>

/* QPACK field section encoding and decoding (RFC 9204) shared by the HTTP/3
 * implementations. Only the static table is supported: a field section that
 * refers to the dynamic table is refused. All functions work on
 * caller-provided buffers and perform no I/O.
 */

/* QPACK error codes (RFC 9204 Section 6) */
#define QPACK_DECOMPRESSION_FAILED   0x0200
#define QPACK_ENCODER_STREAM_ERROR   0x0201
#define QPACK_DECODER_STREAM_ERROR   0x0202

/* QPACK static table indices (RFC 9204 Appendix A) */
#define QPACK_STATIC_AUTHORITY          0
#define QPACK_STATIC_PATH_SLASH         1
#define QPACK_STATIC_METHOD_CONNECT     15
#define QPACK_STATIC_METHOD_DELETE      16
#define QPACK_STATIC_METHOD_GET         17
#define QPACK_STATIC_METHOD_HEAD        18
#define QPACK_STATIC_METHOD_OPTIONS     19
#define QPACK_STATIC_METHOD_POST        20
#define QPACK_STATIC_METHOD_PUT         21
#define QPACK_STATIC_SCHEME_HTTP        22
#define QPACK_STATIC_SCHEME_HTTPS       23
#define QPACK_STATIC_STATUS_200         25
#define QPACK_STATIC_STATUS_304         26
#define QPACK_STATIC_STATUS_404         27
#define QPACK_STATIC_STATUS_425         70
#define QPACK_STATIC_STATUS_503         28
#define QPACK_STATIC_CONTENT_TYPE_HTML  52
#define QPACK_STATIC_PATH_INDEX_HTML    63

/* QPACK header field representation prefixes (RFC 9204 Section 4.5) */
#define QPACK_INDEXED_STATIC         0xc0  /* 11xxxxxx: indexed, static table */
#define QPACK_INDEXED_STATIC_MASK    0xc0
#define QPACK_LIT_NAME_REF_STATIC    0x50  /* 01N1xxxx: literal with name ref, static */
#define QPACK_LIT_NAME_REF_MASK      0xd0
#define QPACK_LIT_WITHOUT_NAME_REF   0x20  /* 001xxxxx: literal without name ref */
#define QPACK_LIT_WITHOUT_NAME_MASK  0xe0

/* Longest string a Huffman-coded name or value may decode to. */
#define QPACK_HUFFMAN_DECODE_BUF_SIZE 256

/* A decoded field line. The strings are not NUL-terminated and point into the
 * static table, the encoded field section or the scratch space.
 */
struct qpack_field {
	const char *name;
	size_t name_len;
	const char *value;
	size_t value_len;
};

/* Room for the Huffman-coded strings of one field line. */
struct qpack_scratch {
	uint8_t name[QPACK_HUFFMAN_DECODE_BUF_SIZE];
	uint8_t value[QPACK_HUFFMAN_DECODE_BUF_SIZE];
};

/* Read an integer with a prefix of prefix_n bits (RFC 9204 Section 4.1.1).
 *
 * Returns the number of bytes consumed, -EINVAL when the buffer does not hold
 * all of it, -EBADMSG when it does not fit 64 bits.
 */
int qpack_decode_int(const uint8_t *buf, size_t buflen, int prefix_n, uint64_t *value);

/* Write an integer with a prefix of prefix_n bits. prefix holds the bits of
 * the first byte above the integer.
 *
 * Returns the number of bytes written, -ENOSPC when buflen is too small.
 */
int qpack_encode_int(uint8_t *buf, size_t buflen, int prefix_n, uint8_t prefix, uint64_t value);

/* Field section encoding. Each function writes one item and returns the
 * number of bytes written, -ENOSPC when buflen is too small. Strings are
 * written as they are, without Huffman coding.
 */

/* The prefix of a field section that does not refer to the dynamic table
 * (RFC 9204 Section 4.5.1).
 */
int qpack_encode_section_prefix(uint8_t *buf, size_t buflen);

/* An indexed field line: an entry of the static table (Section 4.5.2). */
int qpack_encode_indexed_field(uint8_t *buf, size_t buflen, uint64_t index);

/* A literal field line with the name of a static table entry
 * (Section 4.5.4).
 */
int qpack_encode_literal_field_name_ref(uint8_t *buf, size_t buflen, uint64_t name_index,
					const char *value, size_t value_len);

/* A literal field line with a literal name (Section 4.5.6). The name is
 * written in lowercase, as HTTP/3 requires (RFC 9114 Section 4.2).
 */
int qpack_encode_literal_field(uint8_t *buf, size_t buflen, const char *name, size_t name_len,
			       const char *value, size_t value_len);

/* Read the prefix of a field section.
 *
 * Returns the number of bytes consumed, -ENOTSUP when the section refers to
 * the dynamic table, another negative value when the prefix is malformed.
 */
int qpack_decode_section_prefix(const uint8_t *buf, size_t buflen);

/* Read one field line.
 *
 * Returns the number of bytes consumed, -ENOTSUP for a field line that refers
 * to the dynamic table, -ENOENT for an index the static table does not have,
 * another negative value when the field line is malformed or a string does
 * not fit the scratch space.
 */
int qpack_decode_field_line(const uint8_t *buf, size_t buflen, struct qpack_field *field,
			    struct qpack_scratch *scratch);

#endif /* QPACK_INTERNAL_H_ */
