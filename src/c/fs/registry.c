/*
 * C canonical Fs handler registry (stream prefix → PHP FsInterface).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "ext/standard/php_string.h"
#include "api.h"
#include "native.h"

#include <string.h>

typedef struct {
	char *prefix;
	zval handler;
	int priority;
} raidkon_fs_registry_entry_t;

static raidkon_fs_registry_entry_t *raidkon_fs_registry_entries = NULL;
static size_t raidkon_fs_registry_entry_count = 0;

static char *raidkon_fs_registry_strdup(const char *s)
{
	size_t len = strlen(s);
	char *out = emalloc(len + 1);
	memcpy(out, s, len + 1);
	return out;
}

static char *raidkon_fs_registry_norm_prefix(const char *path)
{
	char *out = raidkon_fs_registry_strdup(path);
	size_t len;

	len = strlen(out);
	while (len > 0 && out[len - 1] == '/') {
		out[--len] = '\0';
	}
	return out;
}

static int raidkon_fs_registry_cmp_prefix_len(const void *a, const void *b)
{
	const raidkon_fs_registry_entry_t *ea = (const raidkon_fs_registry_entry_t *) a;
	const raidkon_fs_registry_entry_t *eb = (const raidkon_fs_registry_entry_t *) b;
	size_t la = strlen(ea->prefix);
	size_t lb = strlen(eb->prefix);

	if (la > lb) {
		return -1;
	}
	if (la < lb) {
		return 1;
	}
	if (ea->priority > eb->priority) {
		return -1;
	}
	if (ea->priority < eb->priority) {
		return 1;
	}
	return strcmp(ea->prefix, eb->prefix);
}

static void raidkon_fs_registry_sort(void)
{
	if (raidkon_fs_registry_entry_count < 2) {
		return;
	}
	qsort(
		raidkon_fs_registry_entries,
		raidkon_fs_registry_entry_count,
		sizeof(raidkon_fs_registry_entry_t),
		raidkon_fs_registry_cmp_prefix_len
	);
}

static void raidkon_fs_registry_free_all(void)
{
	for (size_t i = 0; i < raidkon_fs_registry_entry_count; i++) {
		efree(raidkon_fs_registry_entries[i].prefix);
		zval_ptr_dtor(&raidkon_fs_registry_entries[i].handler);
	}
	if (raidkon_fs_registry_entries) {
		efree(raidkon_fs_registry_entries);
	}
	raidkon_fs_registry_entries = NULL;
	raidkon_fs_registry_entry_count = 0;
}

static bool raidkon_fs_registry_path_starts_with(const char *path, const char *prefix, size_t prefix_len)
{
	if (prefix_len == 0) {
		return 1;
	}
	if (strncmp(path, prefix, prefix_len) != 0) {
		return 0;
	}
	return path[prefix_len] == '\0' || path[prefix_len] == '/';
}

void raidkon_fs_registry_minit(void)
{
}

void raidkon_fs_registry_mshutdown(void)
{
	raidkon_fs_registry_free_all();
}

void raidkon_fs_registry_rshutdown(void)
{
	raidkon_fs_registry_clear();
}

void raidkon_fs_registry_clear(void)
{
	raidkon_fs_registry_free_all();
}

void raidkon_fs_handler_register(const char *prefix, zval *handler, int priority)
{
	char *norm_prefix;
	size_t new_count;
	raidkon_fs_registry_entry_t *new_entries;

	if (!prefix || !handler) {
		return;
	}

	norm_prefix = raidkon_fs_registry_norm_prefix(prefix);
	for (size_t i = 0; i < raidkon_fs_registry_entry_count; i++) {
		if (strcmp(raidkon_fs_registry_entries[i].prefix, norm_prefix) == 0) {
			zval_ptr_dtor(&raidkon_fs_registry_entries[i].handler);
			ZVAL_COPY(&raidkon_fs_registry_entries[i].handler, handler);
			raidkon_fs_registry_entries[i].priority = priority;
			efree(norm_prefix);
			raidkon_fs_registry_sort();
			return;
		}
	}

	new_count = raidkon_fs_registry_entry_count + 1;
	new_entries = erealloc(
		raidkon_fs_registry_entries,
		new_count * sizeof(raidkon_fs_registry_entry_t)
	);
	raidkon_fs_registry_entries = new_entries;
	raidkon_fs_registry_entries[raidkon_fs_registry_entry_count].prefix = norm_prefix;
	ZVAL_COPY(&raidkon_fs_registry_entries[raidkon_fs_registry_entry_count].handler, handler);
	raidkon_fs_registry_entries[raidkon_fs_registry_entry_count].priority = priority;
	raidkon_fs_registry_entry_count = new_count;
	raidkon_fs_registry_sort();
}

void raidkon_fs_handler_unregister(zval *handler)
{
	if (!handler) {
		return;
	}

	size_t write = 0;
	for (size_t i = 0; i < raidkon_fs_registry_entry_count; i++) {
		if (Z_TYPE(raidkon_fs_registry_entries[i].handler) == Z_TYPE_P(handler)
			&& Z_OBJ(raidkon_fs_registry_entries[i].handler) == Z_OBJ_P(handler)) {
			efree(raidkon_fs_registry_entries[i].prefix);
			zval_ptr_dtor(&raidkon_fs_registry_entries[i].handler);
			continue;
		}
		if (write != i) {
			raidkon_fs_registry_entries[write] = raidkon_fs_registry_entries[i];
		}
		write++;
	}
	raidkon_fs_registry_entry_count = write;
}

void raidkon_fs_handler_unregister_by_prefix(const char *prefix)
{
	char *norm_prefix;
	size_t write = 0;

	if (!prefix) {
		return;
	}

	norm_prefix = raidkon_fs_registry_norm_prefix(prefix);
	for (size_t i = 0; i < raidkon_fs_registry_entry_count; i++) {
		if (strcmp(raidkon_fs_registry_entries[i].prefix, norm_prefix) == 0) {
			efree(raidkon_fs_registry_entries[i].prefix);
			zval_ptr_dtor(&raidkon_fs_registry_entries[i].handler);
			continue;
		}
		if (write != i) {
			raidkon_fs_registry_entries[write] = raidkon_fs_registry_entries[i];
		}
		write++;
	}
	raidkon_fs_registry_entry_count = write;
	efree(norm_prefix);
}

bool raidkon_fs_handler_has(const char *prefix)
{
	char *norm_prefix;
	bool found = 0;

	if (!prefix) {
		return 0;
	}

	norm_prefix = raidkon_fs_registry_norm_prefix(prefix);
	for (size_t i = 0; i < raidkon_fs_registry_entry_count; i++) {
		if (strcmp(raidkon_fs_registry_entries[i].prefix, norm_prefix) == 0) {
			found = 1;
			break;
		}
	}
	efree(norm_prefix);
	return found;
}

zend_array *raidkon_fs_handler_list(void)
{
	zend_array *list = zend_new_array((uint32_t) raidkon_fs_registry_entry_count);

	for (size_t i = 0; i < raidkon_fs_registry_entry_count; i++) {
		zval zv;
		ZVAL_STRING(&zv, raidkon_fs_registry_entries[i].prefix);
		zend_hash_next_index_insert(list, &zv);
	}

	return list;
}

bool raidkon_fs_handler_get_zval(const char *prefix, zval *out)
{
	char *norm_prefix;

	if (!prefix || !out) {
		return 0;
	}

	norm_prefix = raidkon_fs_registry_norm_prefix(prefix);
	for (size_t i = 0; i < raidkon_fs_registry_entry_count; i++) {
		if (strcmp(raidkon_fs_registry_entries[i].prefix, norm_prefix) == 0) {
			ZVAL_COPY(out, &raidkon_fs_registry_entries[i].handler);
			efree(norm_prefix);
			return 1;
		}
	}
	efree(norm_prefix);
	return 0;
}

bool raidkon_fs_handler_resolve_stream(zend_string *stream_path, zval *handler_out)
{
	const char *path;
	size_t path_len;

	if (!stream_path || !handler_out) {
		return 0;
	}

	path = ZSTR_VAL(stream_path);
	path_len = ZSTR_LEN(stream_path);

	for (size_t i = 0; i < raidkon_fs_registry_entry_count; i++) {
		const char *prefix = raidkon_fs_registry_entries[i].prefix;
		size_t prefix_len = strlen(prefix);

		if (raidkon_fs_registry_path_starts_with(path, prefix, prefix_len)) {
			ZVAL_COPY(handler_out, &raidkon_fs_registry_entries[i].handler);
			return 1;
		}
	}

	raidkon_fs_native_handler_zval(handler_out);
	return 1;
}

bool raidkon_fs_handler_resolve_present(zend_string *present_path, zval *handler_out)
{
	zend_string *stream;

	if (!present_path || !handler_out) {
		return 0;
	}

	stream = raidkon_fs_resolve(present_path);
	raidkon_fs_handler_resolve_stream(stream, handler_out);
	zend_string_release(stream);
	return 1;
}

bool raidkon_fs_handler_path_has_registered(const char *path, size_t path_len)
{
	zend_string *norm = NULL;
	const char *check_path = path;
	size_t check_len = path_len;
	bool found = 0;

	if (!path || path_len == 0 || raidkon_fs_registry_entry_count == 0) {
		return 0;
	}

	if (path_len >= 2) {
		for (size_t i = 0; i + 1 < path_len; i++) {
			if (path[i] == '/' && path[i + 1] == '.') {
				zend_string *raw = zend_string_init(path, path_len, 0);

				norm = raidkon_fs_normalize_mount_path(raw);
				zend_string_release(raw);
				check_path = ZSTR_VAL(norm);
				check_len = ZSTR_LEN(norm);
				break;
			}
		}
	}

	for (size_t i = 0; i < raidkon_fs_registry_entry_count; i++) {
		const char *prefix = raidkon_fs_registry_entries[i].prefix;
		size_t prefix_len = strlen(prefix);

		if (raidkon_fs_registry_path_starts_with(check_path, prefix, prefix_len)) {
			found = 1;
			break;
		}
	}

	if (norm) {
		zend_string_release(norm);
	}

	return found;
}
