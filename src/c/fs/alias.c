/*
 * C canonical alias registry (present mount ↔ stream path).
 * Semantics ported from inc/fs/alias.inc without change.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "ext/standard/php_string.h"
#include "api.h"

#include <string.h>

typedef struct {
	char *mount;
	char **streams;
	size_t stream_count;
	char *primary_stream;
} raidkon_fs_alias_entry_t;

static raidkon_fs_alias_entry_t *raidkon_fs_alias_entries = NULL;
static size_t raidkon_fs_alias_entry_count = 0;

static char *raidkon_fs_strdup(const char *s)
{
	size_t len = strlen(s);
	char *out = emalloc(len + 1);
	memcpy(out, s, len + 1);
	return out;
}

static zend_string *raidkon_fs_process_cwd_zstr(void)
{
	zval func;
	zval ret;

	ZVAL_UNDEF(&ret);
	ZVAL_STRING(&func, "getcwd");
	if (call_user_function(CG(function_table), NULL, &func, &ret, 0, NULL) == SUCCESS
		&& Z_TYPE(ret) == IS_STRING
		&& Z_STRLEN(ret) > 0) {
		zend_string *out = zend_string_copy(Z_STR(ret));

		zval_ptr_dtor(&func);
		zval_ptr_dtor(&ret);
		return out;
	}
	zval_ptr_dtor(&func);
	zval_ptr_dtor(&ret);

	{
		char cwd_buf[4096];

		if (VCWD_GETCWD(cwd_buf, sizeof(cwd_buf))) {
			return zend_string_init(cwd_buf, strlen(cwd_buf), 0);
		}
	}

	return NULL;
}

static void raidkon_fs_normalize_slashes(char *path)
{
	(void) path;
	/* Intentionally no-op: on Linux '\' is a valid filename character (e.g. tempnam prefix). */
}

/**
 * Collapse ., .. and repeated / in a path (present or stream).
 * Does not resolve symlinks (unlike realpath).
 */
static char *raidkon_fs_collapse_path_dup(const char *path)
{
	size_t path_len = strlen(path);
	char *work;
	const char *path_body;
	size_t scheme_prefix_len = 0;
	bool absolute;
	char *suffix_copy;
	char *token;
	char *saveptr = NULL;
	char *parts[512];
	size_t part_count = 0;
	char *out_buf;
	size_t out_cap;
	size_t out_pos = 0;
	size_t i;
	size_t part_len;

	if (path_len == 0) {
		return raidkon_fs_strdup("");
	}

	work = raidkon_fs_strdup(path);
	raidkon_fs_normalize_slashes(work);

	{
		const char *scheme = strstr(work, "://");

		if (scheme) {
			scheme_prefix_len = (size_t) (scheme - work) + 3;
			path_body = work + scheme_prefix_len;
		} else {
			path_body = work;
		}
	}

	absolute = (path_body[0] == '/');
	suffix_copy = estrdup(absolute ? path_body + 1 : path_body);
	token = strtok_r(suffix_copy, "/", &saveptr);
	while (token != NULL && part_count < 512) {
		if (strcmp(token, ".") == 0 || token[0] == '\0') {
			token = strtok_r(NULL, "/", &saveptr);
			continue;
		}
		if (strcmp(token, "..") == 0) {
			if (part_count > 0) {
				part_count--;
			}
			token = strtok_r(NULL, "/", &saveptr);
			continue;
		}
		parts[part_count++] = token;
		token = strtok_r(NULL, "/", &saveptr);
	}

	/* Collapse never grows the path; one byte for NUL. */
	out_cap = path_len + 1;
	out_buf = emalloc(out_cap);

	if (scheme_prefix_len > 0) {
		memcpy(out_buf, work, scheme_prefix_len);
		out_pos = scheme_prefix_len;
	}
	if (absolute) {
		out_buf[out_pos++] = '/';
	}
	for (i = 0; i < part_count; i++) {
		part_len = strlen(parts[i]);
		if (out_pos > 0 && out_buf[out_pos - 1] != '/') {
			out_buf[out_pos++] = '/';
		}
		if (out_pos + part_len >= out_cap) {
			efree(out_buf);
			efree(suffix_copy);
			efree(work);
			return raidkon_fs_strdup(path);
		}
		memcpy(out_buf + out_pos, parts[i], part_len);
		out_pos += part_len;
	}
	out_buf[out_pos] = '\0';

	efree(suffix_copy);
	efree(work);

	if (out_pos == 0) {
		efree(out_buf);
		return raidkon_fs_strdup(".");
	}

	{
		char *result = emalloc(out_pos + 1);
		memcpy(result, out_buf, out_pos + 1);
		efree(out_buf);
		return result;
	}
}

static char *raidkon_fs_norm_mount(const char *path)
{
	char *out = raidkon_fs_strdup(path);
	size_t len;

	raidkon_fs_normalize_slashes(out);
	len = strlen(out);
	while (len > 0 && out[len - 1] == '/') {
		out[--len] = '\0';
	}
	return out;
}

static char *raidkon_fs_norm_stream(const char *path)
{
	return raidkon_fs_norm_mount(path);
}

static int raidkon_fs_strcmp_mount_len(const void *a, const void *b)
{
	const raidkon_fs_alias_entry_t *ea = (const raidkon_fs_alias_entry_t *) a;
	const raidkon_fs_alias_entry_t *eb = (const raidkon_fs_alias_entry_t *) b;
	size_t la = strlen(ea->mount);
	size_t lb = strlen(eb->mount);

	if (la > lb) {
		return -1;
	}
	if (la < lb) {
		return 1;
	}
	return strcmp(ea->mount, eb->mount);
}

static int raidkon_fs_strcmp_str_len(const void *a, const void *b)
{
	const char *sa = *(const char * const *) a;
	const char *sb = *(const char * const *) b;
	size_t la = strlen(sa);
	size_t lb = strlen(sb);

	if (la > lb) {
		return -1;
	}
	if (la < lb) {
		return 1;
	}
	return strcmp(sa, sb);
}

static void raidkon_fs_alias_free_entry(raidkon_fs_alias_entry_t *entry)
{
	if (entry->mount) {
		efree(entry->mount);
		entry->mount = NULL;
	}
	for (size_t i = 0; i < entry->stream_count; i++) {
		efree(entry->streams[i]);
	}
	if (entry->streams) {
		efree(entry->streams);
		entry->streams = NULL;
	}
	entry->stream_count = 0;
	if (entry->primary_stream) {
		efree(entry->primary_stream);
		entry->primary_stream = NULL;
	}
}

static const char *raidkon_fs_alias_entry_resolve_stream(const raidkon_fs_alias_entry_t *entry)
{
	if (entry->primary_stream) {
		return entry->primary_stream;
	}
	if (entry->stream_count > 0) {
		return entry->streams[0];
	}
	return NULL;
}

static void raidkon_fs_alias_free_all(void)
{
	for (size_t i = 0; i < raidkon_fs_alias_entry_count; i++) {
		raidkon_fs_alias_free_entry(&raidkon_fs_alias_entries[i]);
	}
	if (raidkon_fs_alias_entries) {
		efree(raidkon_fs_alias_entries);
		raidkon_fs_alias_entries = NULL;
	}
	raidkon_fs_alias_entry_count = 0;
}

static char **raidkon_fs_uniq_streams(char **streams, size_t stream_count, size_t *out_count)
{
	char **result;
	size_t n = 0;

	result = ecalloc(stream_count, sizeof(char *));
	for (size_t i = 0; i < stream_count; i++) {
		char *norm = raidkon_fs_norm_stream(streams[i]);
		bool dup = 0;

		if (norm[0] == '\0') {
			efree(norm);
			continue;
		}
		for (size_t j = 0; j < n; j++) {
			if (strcmp(result[j], norm) == 0) {
				dup = 1;
				break;
			}
		}
		if (dup) {
			efree(norm);
			continue;
		}
		result[n++] = norm;
	}

	*out_count = n;
	return result;
}

static char **raidkon_fs_streams_append_unique(char **existing, size_t existing_count, char **add, size_t add_count, size_t *out_count)
{
	char **combined;
	size_t combined_count = 0;
	size_t i;

	if (existing_count + add_count > 64) {
		*out_count = 0;
		return NULL;
	}

	combined = emalloc((existing_count + add_count) * sizeof(char *));
	for (i = 0; i < existing_count; i++) {
		combined[combined_count++] = existing[i];
	}
	for (i = 0; i < add_count; i++) {
		combined[combined_count++] = add[i];
	}

	return raidkon_fs_uniq_streams(combined, combined_count, out_count);
}

static bool raidkon_fs_alias_entry_set_default(raidkon_fs_alias_entry_t *entry, const char *default_norm)
{
	size_t i;

	for (i = 0; i < entry->stream_count; i++) {
		if (strcmp(entry->streams[i], default_norm) == 0) {
			if (entry->primary_stream) {
				efree(entry->primary_stream);
			}
			entry->primary_stream = raidkon_fs_strdup(default_norm);
			return 1;
		}
	}

	zend_error(E_WARNING, "raidkon_fs_alias_register: default stream is not in dest list");
	return 0;
}

static void raidkon_fs_alias_entry_replace_streams(
	raidkon_fs_alias_entry_t *entry,
	char **streams,
	size_t stream_count
)
{
	size_t i;

	for (i = 0; i < entry->stream_count; i++) {
		efree(entry->streams[i]);
	}
	if (entry->streams) {
		efree(entry->streams);
	}

	entry->streams = streams;
	entry->stream_count = stream_count;
}

static void raidkon_fs_alias_sort_entries(void)
{
	if (raidkon_fs_alias_entry_count < 2) {
		if (raidkon_fs_alias_entry_count == 1) {
			qsort(
				raidkon_fs_alias_entries[0].streams,
				raidkon_fs_alias_entries[0].stream_count,
				sizeof(char *),
				raidkon_fs_strcmp_str_len
			);
		}
		return;
	}

	qsort(raidkon_fs_alias_entries, raidkon_fs_alias_entry_count, sizeof(raidkon_fs_alias_entry_t), raidkon_fs_strcmp_mount_len);
	for (size_t i = 0; i < raidkon_fs_alias_entry_count; i++) {
		qsort(
			raidkon_fs_alias_entries[i].streams,
			raidkon_fs_alias_entries[i].stream_count,
			sizeof(char *),
			raidkon_fs_strcmp_str_len
		);
	}
}

static bool raidkon_fs_path_starts_with(const char *path, const char *prefix, size_t prefix_len)
{
	if (strcmp(path, prefix) == 0) {
		return 1;
	}
	if (prefix_len == 0) {
		return 0;
	}
	return strncmp(path, prefix, prefix_len) == 0 && path[prefix_len] == '/';
}

static zend_string *raidkon_fs_concat_stream_suffix(const char *stream, const char *suffix)
{
	size_t stream_len = strlen(stream);
	size_t suffix_len = strlen(suffix);
	zend_string *result;
	char *p;

	if (suffix_len == 0 || strcmp(suffix, "/") == 0) {
		result = zend_string_alloc(stream_len + 1, 0);
		memcpy(ZSTR_VAL(result), stream, stream_len);
		if (stream_len == 0 || ZSTR_VAL(result)[stream_len - 1] != '/') {
			ZSTR_VAL(result)[stream_len] = '/';
			ZSTR_LEN(result) = stream_len + 1;
		} else {
			ZSTR_LEN(result) = stream_len;
		}
		ZSTR_VAL(result)[ZSTR_LEN(result)] = '\0';
		return result;
	}

	result = zend_string_alloc(stream_len + suffix_len, 0);
	p = ZSTR_VAL(result);
	memcpy(p, stream, stream_len);
	memcpy(p + stream_len, suffix, suffix_len);
	ZSTR_VAL(result)[stream_len + suffix_len] = '\0';
	return result;
}

void raidkon_fs_alias_minit(void)
{
}

void raidkon_fs_alias_mshutdown(void)
{
	raidkon_fs_alias_free_all();
}

void raidkon_fs_alias_rshutdown(void)
{
	raidkon_fs_alias_clear();
}

void raidkon_fs_alias_clear(void)
{
	raidkon_fs_alias_free_all();
}

void raidkon_fs_alias_register(
	const char *mount,
	const char **streams,
	size_t stream_count,
	bool replace,
	const char *default_stream
)
{
	char *norm_mount;
	char **norm_streams = NULL;
	size_t norm_count = 0;
	char *norm_default = NULL;
	size_t i;
	raidkon_fs_alias_entry_t *entry = NULL;

	if (!mount || !streams || stream_count == 0) {
		return;
	}

	norm_mount = raidkon_fs_norm_mount(mount);
	if (norm_mount[0] == '\0') {
		efree(norm_mount);
		zend_error(E_WARNING, "raidkon_fs_alias_register: mount must not be empty");
		return;
	}

	norm_streams = emalloc(stream_count * sizeof(char *));
	for (i = 0; i < stream_count; i++) {
		norm_streams[i] = raidkon_fs_norm_stream(streams[i]);
		if (norm_streams[i][0] == '\0') {
			for (size_t j = 0; j <= i; j++) {
				efree(norm_streams[j]);
			}
			efree(norm_streams);
			efree(norm_mount);
			zend_error(E_WARNING, "raidkon_fs_alias_register: stream root must not be empty");
			return;
		}
	}

	{
		char **uniq;
		size_t uniq_count;

		uniq = raidkon_fs_uniq_streams(norm_streams, stream_count, &uniq_count);
		for (i = 0; i < stream_count; i++) {
			efree(norm_streams[i]);
		}
		efree(norm_streams);
		norm_streams = uniq;
		norm_count = uniq_count;
	}

	if (norm_count == 0) {
		efree(norm_mount);
		return;
	}

	if (default_stream) {
		norm_default = raidkon_fs_norm_stream(default_stream);
		if (norm_default[0] == '\0') {
			efree(norm_default);
			norm_default = NULL;
		}
	}

	for (i = 0; i < raidkon_fs_alias_entry_count; i++) {
		if (strcmp(raidkon_fs_alias_entries[i].mount, norm_mount) == 0) {
			entry = &raidkon_fs_alias_entries[i];
			break;
		}
	}

	if (entry) {
		if (replace) {
			char **replaced = emalloc(norm_count * sizeof(char *));
			for (i = 0; i < norm_count; i++) {
				replaced[i] = norm_streams[i];
			}
			efree(norm_streams);
			raidkon_fs_alias_entry_replace_streams(entry, replaced, norm_count);
		} else {
			char **merged;
			size_t merged_count;

			merged = raidkon_fs_streams_append_unique(entry->streams, entry->stream_count, norm_streams, norm_count, &merged_count);
			for (i = 0; i < norm_count; i++) {
				efree(norm_streams[i]);
			}
			efree(norm_streams);
			raidkon_fs_alias_entry_replace_streams(entry, merged, merged_count);
		}
	} else {
		raidkon_fs_alias_entries = erealloc(
			raidkon_fs_alias_entries,
			(raidkon_fs_alias_entry_count + 1) * sizeof(raidkon_fs_alias_entry_t)
		);
		entry = &raidkon_fs_alias_entries[raidkon_fs_alias_entry_count++];
		entry->mount = norm_mount;
		entry->streams = norm_streams;
		entry->stream_count = norm_count;
		entry->primary_stream = NULL;
		norm_mount = NULL;
		replace = 1;
	}

	if (norm_default) {
		raidkon_fs_alias_entry_set_default(entry, norm_default);
		efree(norm_default);
	} else if (replace && entry->stream_count > 0) {
		if (entry->primary_stream) {
			efree(entry->primary_stream);
		}
		entry->primary_stream = raidkon_fs_strdup(entry->streams[0]);
	}

	if (norm_mount) {
		efree(norm_mount);
	}
	raidkon_fs_alias_sort_entries();
}

void raidkon_fs_alias_unregister(const char *mount)
{
	char *norm_mount;
	size_t write = 0;

	if (!mount) {
		return;
	}

	norm_mount = raidkon_fs_norm_mount(mount);
	for (size_t i = 0; i < raidkon_fs_alias_entry_count; i++) {
		if (strcmp(raidkon_fs_alias_entries[i].mount, norm_mount) == 0) {
			raidkon_fs_alias_free_entry(&raidkon_fs_alias_entries[i]);
			continue;
		}
		if (write != i) {
			raidkon_fs_alias_entries[write] = raidkon_fs_alias_entries[i];
		}
		write++;
	}
	raidkon_fs_alias_entry_count = write;
	efree(norm_mount);
}

bool raidkon_fs_alias_has(const char *mount)
{
	char *norm_mount;
	bool found = 0;

	if (!mount) {
		return 0;
	}

	norm_mount = raidkon_fs_norm_mount(mount);
	for (size_t i = 0; i < raidkon_fs_alias_entry_count; i++) {
		if (strcmp(raidkon_fs_alias_entries[i].mount, norm_mount) == 0) {
			found = 1;
			break;
		}
	}
	efree(norm_mount);
	return found;
}

zend_array *raidkon_fs_alias_list(void)
{
	zend_array *list = zend_new_array((uint32_t) raidkon_fs_alias_entry_count);
	zval list_zv;

	ZVAL_ARR(&list_zv, list);
	for (size_t i = 0; i < raidkon_fs_alias_entry_count; i++) {
		add_next_index_string(&list_zv, raidkon_fs_alias_entries[i].mount);
	}

	return list;
}

zend_array *raidkon_fs_alias_get(const char *mount)
{
	char *norm_mount;
	zend_array *streams = NULL;

	if (!mount) {
		return NULL;
	}

	norm_mount = raidkon_fs_norm_mount(mount);
	for (size_t i = 0; i < raidkon_fs_alias_entry_count; i++) {
		if (strcmp(raidkon_fs_alias_entries[i].mount, norm_mount) == 0) {
			zval streams_zv;

			streams = zend_new_array((uint32_t) raidkon_fs_alias_entries[i].stream_count);
			ZVAL_ARR(&streams_zv, streams);
			for (size_t j = 0; j < raidkon_fs_alias_entries[i].stream_count; j++) {
				add_next_index_string(&streams_zv, raidkon_fs_alias_entries[i].streams[j]);
			}
			break;
		}
	}
	efree(norm_mount);
	return streams;
}

static zend_string *raidkon_fs_normalize_present(zend_string *present)
{
	const char *norm_path = ZSTR_VAL(present);
	size_t norm_len = ZSTR_LEN(present);
	char *path_copy = NULL;
	zend_string *result;

	if (memchr(norm_path, '\\', norm_len) != NULL) {
		path_copy = estrndup(norm_path, norm_len);
		raidkon_fs_normalize_slashes(path_copy);
	}

	if (path_copy) {
		result = zend_string_init(path_copy, strlen(path_copy), 0);
		efree(path_copy);
		return raidkon_fs_normalize_mount_path(result);
	}

	return raidkon_fs_normalize_mount_path(zend_string_copy(present));
}

zend_string *raidkon_fs_resolve(zend_string *stream)
{
	const char *norm_path = ZSTR_VAL(stream);
	size_t norm_len = ZSTR_LEN(stream);
	char *path_copy = NULL;
	zend_string *result;

	if (memchr(norm_path, '\\', norm_len) != NULL) {
		path_copy = estrndup(norm_path, norm_len);
		raidkon_fs_normalize_slashes(path_copy);
		norm_path = path_copy;
	}

	for (size_t i = 0; i < raidkon_fs_alias_entry_count; i++) {
		for (size_t j = 0; j < raidkon_fs_alias_entries[i].stream_count; j++) {
			const char *stream_root = raidkon_fs_alias_entries[i].streams[j];
			size_t stream_len = strlen(stream_root);

			if (!raidkon_fs_path_starts_with(norm_path, stream_root, stream_len)) {
				continue;
			}

			const char *suffix = norm_path + stream_len;
			size_t mount_len = strlen(raidkon_fs_alias_entries[i].mount);
			size_t suffix_len = strlen(suffix);
			char *mount_path;

			mount_path = emalloc(mount_len + suffix_len + 1);
			memcpy(mount_path, raidkon_fs_alias_entries[i].mount, mount_len);
			memcpy(mount_path + mount_len, suffix, suffix_len + 1);

			if (path_copy) {
				efree(path_copy);
			}
			result = raidkon_fs_normalize_mount_path(zend_string_init(mount_path, mount_len + suffix_len, 0));
			efree(mount_path);
			return result;
		}
	}

	if (path_copy) {
		efree(path_copy);
	}
	return raidkon_fs_normalize_mount_path(zend_string_copy(stream));
}

zend_string *raidkon_fs_normalize_mount_path(zend_string *path)
{
	const char *norm_path = ZSTR_VAL(path);
	size_t norm_len = ZSTR_LEN(path);
	char *path_copy = NULL;
	const char *collapse_src;
	char *collapsed;
	zend_string *result;

	if (norm_len == 0) {
		return zend_string_copy(path);
	}

	if (memchr(norm_path, '\\', norm_len) != NULL) {
		path_copy = estrndup(norm_path, norm_len);
		raidkon_fs_normalize_slashes(path_copy);
	}

	collapse_src = path_copy ? path_copy : ZSTR_VAL(path);
	collapsed = raidkon_fs_collapse_path_dup(collapse_src);
	result = zend_string_init(collapsed, strlen(collapsed), 0);

	efree(collapsed);
	if (path_copy) {
		efree(path_copy);
	}
	return result;
}

zend_string *raidkon_fs_resolve_mount_path(zend_string *path)
{
	const char *norm_path = ZSTR_VAL(path);
	size_t norm_len = ZSTR_LEN(path);
	char *path_copy = NULL;
	zend_string *result;

	if (memchr(norm_path, '\\', norm_len) != NULL) {
		path_copy = estrndup(norm_path, norm_len);
		raidkon_fs_normalize_slashes(path_copy);
		norm_path = path_copy;
	}

	if (norm_path[0] == '\0' || norm_path[0] == '/' || strstr(norm_path, "://") != NULL) {
		if (path_copy) {
			result = raidkon_fs_normalize_mount_path(zend_string_init(path_copy, strlen(path_copy), 0));
			efree(path_copy);
			return result;
		}
		return raidkon_fs_normalize_mount_path(zend_string_copy(path));
	}

	{
		zend_string *joined;
		zend_string *cwd_zs;
		zend_string *cwd_present;
		zend_string *cwd_stream;
		size_t join_len;

		cwd_zs = raidkon_fs_process_cwd_zstr();
		if (!cwd_zs) {
			if (path_copy) {
				result = raidkon_fs_normalize_mount_path(zend_string_init(path_copy, strlen(path_copy), 0));
				efree(path_copy);
				return result;
			}
			return raidkon_fs_normalize_mount_path(zend_string_copy(path));
		}

		cwd_present = raidkon_fs_resolve(cwd_zs);
		cwd_stream = raidkon_fs_normalize_present(cwd_present);

		zend_string_release(cwd_zs);
		zend_string_release(cwd_present);

		if (strcmp(ZSTR_VAL(cwd_stream), "/") == 0) {
			join_len = 1 + norm_len;
			joined = zend_string_alloc(join_len, 0);
			ZSTR_VAL(joined)[0] = '/';
			memcpy(ZSTR_VAL(joined) + 1, norm_path, norm_len);
		} else {
			join_len = ZSTR_LEN(cwd_stream) + 1 + norm_len;
			joined = zend_string_alloc(join_len, 0);
			memcpy(ZSTR_VAL(joined), ZSTR_VAL(cwd_stream), ZSTR_LEN(cwd_stream));
			ZSTR_VAL(joined)[ZSTR_LEN(cwd_stream)] = '/';
			memcpy(ZSTR_VAL(joined) + ZSTR_LEN(cwd_stream) + 1, norm_path, norm_len);
		}
		ZSTR_VAL(joined)[join_len] = '\0';
		zend_string_release(cwd_stream);

		result = raidkon_fs_normalize_mount_path(joined);
		zend_string_release(joined);
	}

	if (path_copy) {
		efree(path_copy);
	}
	return result;
}

bool raidkon_fs_matches_mount_or_stream(const char *path, size_t path_len)
{
	char *path_copy = NULL;
	const char *norm_path = path;
	bool matched = 0;

	if (memchr(path, '\\', path_len) != NULL) {
		path_copy = estrndup(path, path_len);
		raidkon_fs_normalize_slashes(path_copy);
		norm_path = path_copy;
	}

	for (size_t i = 0; i < raidkon_fs_alias_entry_count; i++) {
		const char *mount = raidkon_fs_alias_entries[i].mount;
		size_t mount_len = strlen(mount);

		if (raidkon_fs_path_starts_with(norm_path, mount, mount_len)) {
			matched = 1;
			break;
		}
		for (size_t j = 0; j < raidkon_fs_alias_entries[i].stream_count; j++) {
			const char *stream = raidkon_fs_alias_entries[i].streams[j];
			size_t stream_len = strlen(stream);
			if (raidkon_fs_path_starts_with(norm_path, stream, stream_len)) {
				matched = 1;
				break;
			}
		}
		if (matched) {
			break;
		}
	}

	if (path_copy) {
		efree(path_copy);
	}
	return matched;
}
