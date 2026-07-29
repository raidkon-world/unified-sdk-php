#ifndef ST_MSGPACK_H
#define ST_MSGPACK_H

#include "php.h"

#define ST_FRAME_CTRL        0x01
#define ST_FRAME_BLOB_STREAM 0x02
#define ST_FRAME_BLOB_FD     0x03
#define ST_BLOB_INLINE_MAX   65536

int st_frame_write(int fd, uint8_t type, const uint8_t *body, size_t body_len);
int st_frame_read(int fd, uint8_t *type_out, uint8_t **body_out, size_t *body_len_out);

int st_mp_pack_env(const char *op, const char *conn, uint64_t req, zval *body_zv, uint8_t **out, size_t *out_len);
int st_mp_unpack_env(const uint8_t *in, size_t in_len, const char *expect_op, char *op_out, size_t op_cap,
	char *conn_out, size_t conn_cap, uint64_t *req_out, zval *body_out);

int st_send_blobs_for_array(int fd, zval *arr, uint32_t *next_id);

void st_blobs_reset_inbound(void);

#endif
