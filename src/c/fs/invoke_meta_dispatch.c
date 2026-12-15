/*
 * InvokeMeta::forward / dispatch — C port of polyfill/fs/invoke.inc.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_API.h"
#include "Zend/zend_enum.h"
#include "Zend/zend_interfaces.h"
#include "Zend/zend_operators.h"
#include "ext/standard/file.h"
#include "ext/standard/php_string.h"
#include <limits.h>
#include <unistd.h>
#include "../raidkon_php_compat.h"
#include "orig_handlers.h"
#include "invoke_meta.h"
#include "internal.h"
#include "api.h"
#include "../bootstrap.h"
#include "../spl/fs/fs.h"
#include "../spl/fs/common.h"
#include "../stream/stream_entity_directory.h"
#include "../spl/fs/polyfill/polyfill.h"
#include "../stream/stream_classes.h"
#include "main/php_output.h"
#include "main/php_streams.h"

#define RAIDKON_POLYFILL_FS_NS "raidkon\\unified\\polyfill\\fs"

enum {
	RAIDKON_INVOKE_DISPATCH_START = 0,
	RAIDKON_INVOKE_DISPATCH_MERGE = 1,
	RAIDKON_INVOKE_KIND_PATH = 0,
	RAIDKON_INVOKE_KIND_PATTERN = 1,
};

typedef struct {
	const char *name;
	uint8_t dispatch;
	int8_t path_slots[2];
	uint8_t slot_kinds[2];
	uint8_t num_slots;
} raidkon_fs_invoke_meta_row;

static const raidkon_fs_invoke_meta_row raidkon_fs_invoke_meta_table[] = {
	{"glob", RAIDKON_INVOKE_DISPATCH_MERGE, {0, -1}, {RAIDKON_INVOKE_KIND_PATTERN, 0}, 1},
	{"realpath", RAIDKON_INVOKE_DISPATCH_START, {0, -1}, {RAIDKON_INVOKE_KIND_PATH, 0}, 1},
	{"scandir", RAIDKON_INVOKE_DISPATCH_START, {0, -1}, {RAIDKON_INVOKE_KIND_PATH, 0}, 1},
	{"is_file", RAIDKON_INVOKE_DISPATCH_START, {0, -1}, {RAIDKON_INVOKE_KIND_PATH, 0}, 1},
	{"is_dir", RAIDKON_INVOKE_DISPATCH_START, {0, -1}, {RAIDKON_INVOKE_KIND_PATH, 0}, 1},
	{"is_link", RAIDKON_INVOKE_DISPATCH_START, {0, -1}, {RAIDKON_INVOKE_KIND_PATH, 0}, 1},
	{"is_readable", RAIDKON_INVOKE_DISPATCH_START, {0, -1}, {RAIDKON_INVOKE_KIND_PATH, 0}, 1},
	{"is_writable", RAIDKON_INVOKE_DISPATCH_START, {0, -1}, {RAIDKON_INVOKE_KIND_PATH, 0}, 1},
	{"file_exists", RAIDKON_INVOKE_DISPATCH_START, {0, -1}, {RAIDKON_INVOKE_KIND_PATH, 0}, 1},
	{"chdir", RAIDKON_INVOKE_DISPATCH_START, {0, -1}, {RAIDKON_INVOKE_KIND_PATH, 0}, 1},
	{"getcwd", RAIDKON_INVOKE_DISPATCH_START, {-1, -1}, {0, 0}, 0},
	{"pathinfo", RAIDKON_INVOKE_DISPATCH_START, {0, -1}, {RAIDKON_INVOKE_KIND_PATH, 0}, 1},
};

static const char *raidkon_fs_invoke_two_path[] = {"copy", "rename", "link", "symlink", NULL};
static const char *raidkon_fs_invoke_native_cwd_names[] = {"chdir", "getcwd", NULL};

static void raidkon_fs_invoke_lower_name(char *buf, size_t buf_size, const char *func)
{
	size_t i = 0;
	const char *p = func;

	while (*p == '\\') {
		p++;
	}
	while (*p && i + 1 < buf_size) {
		buf[i++] = (char) zend_tolower_ascii((int) *p);
		p++;
	}
	buf[i] = '\0';
}

static bool raidkon_fs_invoke_name_in_list(const char *name, const char **list)
{
	for (size_t i = 0; list[i] != NULL; i++) {
		if (strcmp(name, list[i]) == 0) {
			return 1;
		}
	}
	return 0;
}

static const raidkon_fs_invoke_meta_row *raidkon_fs_invoke_meta_lookup(const char *func_lc)
{
	for (size_t i = 0; i < sizeof(raidkon_fs_invoke_meta_table) / sizeof(raidkon_fs_invoke_meta_table[0]); i++) {
		if (strcmp(raidkon_fs_invoke_meta_table[i].name, func_lc) == 0) {
			return &raidkon_fs_invoke_meta_table[i];
		}
	}
	return NULL;
}

static const raidkon_fs_invoke_meta_row *raidkon_fs_invoke_meta_default(const char *func_lc)
{
	static raidkon_fs_invoke_meta_row row;

	if (raidkon_fs_invoke_name_in_list(func_lc, raidkon_fs_invoke_two_path)) {
		row.name = func_lc;
		row.dispatch = RAIDKON_INVOKE_DISPATCH_START;
		row.path_slots[0] = 0;
		row.path_slots[1] = 1;
		row.slot_kinds[0] = RAIDKON_INVOKE_KIND_PATH;
		row.slot_kinds[1] = RAIDKON_INVOKE_KIND_PATH;
		row.num_slots = 2;
		return &row;
	}

	row.name = func_lc;
	row.dispatch = RAIDKON_INVOKE_DISPATCH_START;
	row.path_slots[0] = 0;
	row.path_slots[1] = -1;
	row.slot_kinds[0] = RAIDKON_INVOKE_KIND_PATH;
	row.slot_kinds[1] = 0;
	row.num_slots = 1;
	return &row;
}

static const raidkon_fs_invoke_meta_row *raidkon_fs_invoke_meta_get(const char *func_lc)
{
	const raidkon_fs_invoke_meta_row *row = raidkon_fs_invoke_meta_lookup(func_lc);

	return row ? row : raidkon_fs_invoke_meta_default(func_lc);
}

static bool raidkon_fs_invoke_is_stream_wrapper_path(const char *path, size_t len)
{
	if (len < 4) {
		return 0;
	}

	for (size_t i = 0; i + 2 < len; i++) {
		if (path[i] == ':' && path[i + 1] == '/' && path[i + 2] == '/') {
			return i > 0;
		}
	}

	return 0;
}

static void raidkon_fs_invoke_materialize_args(zval *args, uint32_t num_args, zval *out)
{
	for (uint32_t i = 0; i < num_args; i++) {
		if (Z_TYPE(args[i]) == IS_STRING) {
			ZVAL_STR(&out[i], zend_string_dup(Z_STR(args[i]), 0));
		} else {
			ZVAL_COPY(&out[i], &args[i]);
		}
	}
}

static void raidkon_fs_invoke_dtor_args(zval *args, uint32_t num_args)
{
	for (uint32_t i = 0; i < num_args; i++) {
		zval_ptr_dtor(&args[i]);
	}
}

static zend_string *raidkon_fs_invoke_normalize_mount_path(zend_string *path)
{
	zval args[1];
	zval ret;
	zend_string *fallback = zend_string_copy(path);

	if (!raidkon_fs_path_ce) {
		return fallback;
	}

	ZVAL_STR_COPY(&args[0], path);
	if (raidkon_spl_fs_call_static_method(raidkon_fs_path_ce, "normalize", args, 1, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		return fallback;
	}
	zval_ptr_dtor(&args[0]);
	if (Z_TYPE(ret) != IS_STRING) {
		zval_ptr_dtor(&ret);
		return fallback;
	}

	zend_string *out = zend_string_copy(Z_STR(ret));
	zval_ptr_dtor(&ret);
	zend_string_release(fallback);
	return out;
}

static zend_string *raidkon_fs_invoke_normalize_relative_path(const char *path, zend_string *cwd)
{
	if (path[0] == '\0' || raidkon_fs_invoke_is_stream_wrapper_path(path, strlen(path))) {
		zend_string *tmp = zend_string_init(path, strlen(path), 0);
		zend_string *out = raidkon_fs_invoke_normalize_mount_path(tmp);

		zend_string_release(tmp);
		return out;
	}

	if (path[0] != '/') {
		zend_string *joined;
		size_t base_len = cwd ? ZSTR_LEN(cwd) : 0;

		while (base_len > 0 && ZSTR_VAL(cwd)[base_len - 1] == '/') {
			base_len--;
		}

		if (base_len > 0) {
			joined = zend_string_alloc(base_len + 1 + strlen(path) + 1, 0);
			memcpy(ZSTR_VAL(joined), ZSTR_VAL(cwd), base_len);
			ZSTR_VAL(joined)[base_len] = '/';
			strcpy(ZSTR_VAL(joined) + base_len + 1, path);
			ZSTR_LEN(joined) = base_len + 1 + strlen(path);
		} else {
			joined = zend_string_init(path, strlen(path), 0);
		}
		{
			zend_string *out = raidkon_fs_invoke_normalize_mount_path(joined);

			zend_string_release(joined);
			return out;
		}
	}

	{
		zend_string *tmp = zend_string_init(path, strlen(path), 0);
		zend_string *out = raidkon_fs_invoke_normalize_mount_path(tmp);

		zend_string_release(tmp);
		return out;
	}
}

static void raidkon_fs_invoke_normalize_args(
	zval *args,
	uint32_t num_args,
	zend_string *cwd,
	const raidkon_fs_invoke_meta_row *meta,
	zval *normalized
)
{
	for (uint32_t i = 0; i < num_args; i++) {
		ZVAL_COPY(&normalized[i], &args[i]);
	}

	for (uint8_t s = 0; s < meta->num_slots; s++) {
		int8_t slot = meta->path_slots[s];

		if (slot < 0 || slot >= (int8_t) num_args) {
			continue;
		}
		if (Z_TYPE(normalized[slot]) != IS_STRING || Z_STRLEN(normalized[slot]) == 0) {
			continue;
		}

		uint8_t kind = meta->slot_kinds[s];
		if (kind == RAIDKON_INVOKE_KIND_PATTERN && !memchr(Z_STRVAL(normalized[slot]), '/', Z_STRLEN(normalized[slot]))) {
			continue;
		}

		{
			zend_string *norm = raidkon_fs_invoke_normalize_relative_path(
				Z_STRVAL(normalized[slot]),
				cwd
			);
			zval_ptr_dtor(&normalized[slot]);
			ZVAL_STR(&normalized[slot], norm);
		}
	}
}

#include "../stream/stream_classes.h"
#include "main/php_output.h"

static bool raidkon_fs_invoke_php_internal(const char *func, zval *args, uint32_t num_args, zval *return_value)
{
	ZVAL_UNDEF(return_value);
	if (!raidkon_unified_orig_call(func, args, num_args, return_value)) {
		zval_ptr_dtor(return_value);
		return 0;
	}

	if (EG(exception)) {
		zval_ptr_dtor(return_value);
		return 0;
	}

	return 1;
}

static zend_string *raidkon_fs_invoke_process_cwd(void)
{
	zval func;
	zval ret;
	zend_string *out = NULL;

	ZVAL_UNDEF(&ret);
	ZVAL_STRING(&func, "getcwd");
	if (call_user_function(CG(function_table), NULL, &func, &ret, 0, NULL) == SUCCESS
		&& Z_TYPE(ret) == IS_STRING) {
		out = zend_string_copy(Z_STR(ret));
		zval_ptr_dtor(&func);
		zval_ptr_dtor(&ret);
		return out;
	}
	zval_ptr_dtor(&func);
	zval_ptr_dtor(&ret);

	{
		char buf[PATH_MAX > 4096 ? PATH_MAX : 4096];

		if (getcwd(buf, sizeof(buf)) != NULL) {
			return zend_string_init(buf, strlen(buf), 0);
		}
	}

	return NULL;
}

static bool raidkon_fs_invoke_args_need_cwd(
	zval *args,
	uint32_t num_args,
	const raidkon_fs_invoke_meta_row *meta
)
{
	for (uint8_t s = 0; s < meta->num_slots; s++) {
		int8_t slot = meta->path_slots[s];

		if (slot < 0 || (uint32_t) slot >= num_args) {
			continue;
		}
		if (meta->slot_kinds[s] == RAIDKON_INVOKE_KIND_PATTERN
			&& Z_TYPE(args[slot]) == IS_STRING
			&& !memchr(Z_STRVAL(args[slot]), '/', Z_STRLEN(args[slot]))) {
			continue;
		}
		if (Z_TYPE(args[slot]) != IS_STRING || Z_STRLEN(args[slot]) == 0) {
			continue;
		}
		{
			const char *path = Z_STRVAL(args[slot]);

			if (path[0] != '/' && !raidkon_fs_invoke_is_stream_wrapper_path(path, Z_STRLEN(args[slot]))) {
				return 1;
			}
		}
	}

	return 0;
}

static void raidkon_fs_invoke_set_fallback(const char *func_lc, zval *return_value)
{
	if (strcmp(func_lc, "clearstatcache") == 0 || strcmp(func_lc, "fclose") == 0
		|| strcmp(func_lc, "closedir") == 0 || strcmp(func_lc, "rewinddir") == 0) {
		ZVAL_NULL(return_value);
		return;
	}
	if (strcmp(func_lc, "fseek") == 0) {
		ZVAL_LONG(return_value, -1);
		return;
	}
	if (strcmp(func_lc, "umask") == 0) {
		ZVAL_LONG(return_value, 0);
		return;
	}
	if (strcmp(func_lc, "glob") == 0) {
		ZVAL_FALSE(return_value);
		return;
	}
	ZVAL_FALSE(return_value);
}

static void raidkon_fs_invoke_ensure_spl_ce(void)
{
	zend_string *name;

	raidkon_unified_bootstrap_spl_classes_unless_bootstrapping();

	if (!raidkon_fs_path_ce) {
		name = zend_string_init("raidkon\\unified\\fs\\Path", sizeof("raidkon\\unified\\fs\\Path") - 1, 0);
		raidkon_fs_path_ce = zend_lookup_class(name);
		zend_string_release(name);
	}

	if (!raidkon_fs_entity_ce) {
		name = zend_string_init("raidkon\\unified\\fs\\Entity", sizeof("raidkon\\unified\\fs\\Entity") - 1, 0);
		raidkon_fs_entity_ce = zend_lookup_class(name);
		zend_string_release(name);
	}
}

static bool raidkon_fs_invoke_path_absolute_zstr(zend_string *path, zval *return_value)
{
	zval args[1];

	raidkon_fs_invoke_ensure_spl_ce();
	if (!raidkon_fs_path_ce) {
		return 0;
	}

	ZVAL_STR_COPY(&args[0], path);
	if (raidkon_spl_fs_call_static_method(raidkon_fs_path_ce, "absolute", args, 1, return_value) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		return 0;
	}
	zval_ptr_dtor(&args[0]);

	return !EG(exception);
}

static bool raidkon_fs_invoke_path_of_zstr(zend_string *path, zval *return_value)
{
	zval args[1];

	raidkon_fs_invoke_ensure_spl_ce();
	if (!raidkon_fs_path_ce) {
		return 0;
	}

	ZVAL_STR_COPY(&args[0], path);
	if (raidkon_spl_fs_call_static_method(raidkon_fs_path_ce, "of", args, 1, return_value) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		return 0;
	}
	zval_ptr_dtor(&args[0]);

	if (EG(exception) || Z_TYPE_P(return_value) != IS_OBJECT) {
		return 0;
	}

	return 1;
}

static bool raidkon_fs_invoke_path_to_path_obj(zend_string *path, zval *path_obj_out)
{
	zval abs_path;

	raidkon_fs_invoke_ensure_spl_ce();

	if (!raidkon_fs_invoke_path_absolute_zstr(path, &abs_path)) {
		return 0;
	}

	if (!raidkon_fs_invoke_path_of_zstr(Z_STR(abs_path), path_obj_out)) {
		zval_ptr_dtor(&abs_path);
		return 0;
	}
	zval_ptr_dtor(&abs_path);

	return 1;
}

static bool raidkon_fs_invoke_entity_path_str(zval *entity, zend_string **out)
{
	zval path_iface;
	zval path_str;

	ZVAL_UNDEF(&path_iface);
	ZVAL_UNDEF(&path_str);

	zend_call_method_with_0_params(Z_OBJ_P(entity), Z_OBJCE_P(entity), NULL, "getPath", &path_iface);
	if (EG(exception) || Z_TYPE(path_iface) != IS_OBJECT) {
		if (Z_TYPE(path_iface) != IS_UNDEF) {
			zval_ptr_dtor(&path_iface);
		}
		return 0;
	}
	zend_call_method_with_0_params(Z_OBJ(path_iface), Z_OBJCE(path_iface), NULL, "getPath", &path_str);
	zval_ptr_dtor(&path_iface);
	if (EG(exception) || Z_TYPE(path_str) != IS_STRING || Z_STRLEN(path_str) == 0) {
		if (Z_TYPE(path_str) != IS_UNDEF) {
			zval_ptr_dtor(&path_str);
		}
		return 0;
	}

	*out = zend_string_copy(Z_STR(path_str));
	zval_ptr_dtor(&path_str);
	return 1;
}

static bool raidkon_fs_invoke_entity_fs(zval *entity, zval *fs_out)
{
	zval path_iface;
	zval resolve_arg;

	ZVAL_UNDEF(&path_iface);
	ZVAL_UNDEF(&resolve_arg);

	zend_call_method_with_0_params(Z_OBJ_P(entity), Z_OBJCE_P(entity), NULL, "getPath", &path_iface);
	if (EG(exception) || Z_TYPE(path_iface) != IS_OBJECT) {
		if (Z_TYPE(path_iface) != IS_UNDEF) {
			zval_ptr_dtor(&path_iface);
		}
		return 0;
	}

	ZVAL_COPY(&resolve_arg, &path_iface);
	if (!raidkon_fs_fs_registry_ce
		|| raidkon_spl_fs_call_static_method(raidkon_fs_fs_registry_ce, "resolve", &resolve_arg, 1, fs_out) != SUCCESS) {
		zval_ptr_dtor(&path_iface);
		zval_ptr_dtor(&resolve_arg);
		return 0;
	}
	zval_ptr_dtor(&path_iface);
	zval_ptr_dtor(&resolve_arg);

	return !EG(exception) && Z_TYPE_P(fs_out) == IS_OBJECT;
}

static bool raidkon_fs_invoke_entity_has_method(zval *entity, const char *method)
{
	char method_lc[64];
	size_t i = 0;

	while (method[i] != '\0' && i + 1 < sizeof(method_lc)) {
		method_lc[i] = (char) zend_tolower_ascii((int) method[i]);
		i++;
	}
	method_lc[i] = '\0';

	return zend_hash_str_exists(&Z_OBJCE_P(entity)->function_table, method_lc, i);
}

static bool raidkon_fs_invoke_entity_method(zval *entity, const char *method, zval *ret, uint32_t n, zval *args)
{
	if (!raidkon_fs_invoke_entity_has_method(entity, method)) {
		return 0;
	}
	if (n == 0) {
		zend_call_method_with_0_params(Z_OBJ_P(entity), Z_OBJCE_P(entity), NULL, method, ret);
	} else if (n == 1) {
		zend_call_method_with_1_params(Z_OBJ_P(entity), Z_OBJCE_P(entity), NULL, method, ret, &args[0]);
	} else if (n == 2) {
		zend_call_method_with_2_params(Z_OBJ_P(entity), Z_OBJCE_P(entity), NULL, method, ret, &args[0], &args[1]);
	} else if (n == 3) {
		raidkon_zend_call_method_with_3_params(
			Z_OBJ_P(entity), Z_OBJCE_P(entity), NULL, method, ret, &args[0], &args[1], &args[2]);
	} else {
		return 0;
	}

	return !EG(exception);
}

static bool raidkon_fs_invoke_fs_method(zval *entity, const char *method, zval *ret, uint32_t n, zval *args)
{
	zval fs;
	zend_string *path_str = NULL;
	zval path_zv;
	zval call_args[4];
	uint32_t call_n = 0;

	if (!raidkon_fs_invoke_entity_fs(entity, &fs)) {
		return 0;
	}
	if (!raidkon_fs_invoke_entity_path_str(entity, &path_str)) {
		zval_ptr_dtor(&fs);
		return 0;
	}

	ZVAL_STR(&path_zv, path_str);

	ZVAL_COPY(&call_args[call_n++], &path_zv);
	for (uint32_t i = 0; i < n; i++) {
		ZVAL_COPY(&call_args[call_n++], &args[i]);
	}

	if (call_n == 1) {
		zend_call_method_with_1_params(Z_OBJ(fs), Z_OBJCE(fs), NULL, method, ret, &call_args[0]);
	} else if (call_n == 2) {
		zend_call_method_with_2_params(Z_OBJ(fs), Z_OBJCE(fs), NULL, method, ret, &call_args[0], &call_args[1]);
	} else if (call_n == 3) {
		raidkon_zend_call_method_with_3_params(
			Z_OBJ(fs), Z_OBJCE(fs), NULL, method, ret, &call_args[0], &call_args[1], &call_args[2]);
	} else if (call_n == 4) {
		raidkon_zend_call_method_with_4_params(
			Z_OBJ(fs), Z_OBJCE(fs), NULL, method, ret, &call_args[0], &call_args[1], &call_args[2], &call_args[3]);
	} else {
		zval_ptr_dtor(&fs);
		zval_ptr_dtor(&path_zv);
		return 0;
	}

	for (uint32_t i = 0; i < call_n; i++) {
		zval_ptr_dtor(&call_args[i]);
	}
	zval_ptr_dtor(&fs);

	return !EG(exception);
}

static bool raidkon_fs_invoke_entity_op(zval *entity, const char *entity_method, const char *fs_method, zval *ret, uint32_t n, zval *args)
{
	if (raidkon_fs_invoke_entity_method(entity, entity_method, ret, n, args)) {
		return 1;
	}
	if (EG(exception)) {
		return 0;
	}
	return raidkon_fs_invoke_fs_method(entity, fs_method, ret, n, args);
}

static bool raidkon_fs_invoke_entity_bool(zval *entity, const char *entity_method, zval *ret)
{
	if (!raidkon_fs_invoke_entity_method(entity, entity_method, ret, 0, NULL)) {
		if (EG(exception)) {
			zend_clear_exception();
		}
		ZVAL_FALSE(ret);
		return 1;
	}
	return 1;
}

static bool raidkon_fs_invoke_php_or_false(zval *value, zval *ret)
{
	if (Z_TYPE_P(value) == IS_NULL) {
		ZVAL_FALSE(ret);
	} else {
		ZVAL_COPY(ret, value);
	}
	return 1;
}

static bool raidkon_fs_invoke_stat_to_php(zval *stat_iface, zval *ret)
{
	zval func;
	zend_string *fqfn;

	if (!stat_iface || Z_TYPE_P(stat_iface) == IS_NULL) {
		ZVAL_FALSE(ret);
		return 1;
	}

	fqfn = zend_string_init(
		RAIDKON_POLYFILL_FS_NS "\\statInfoToArray",
		sizeof(RAIDKON_POLYFILL_FS_NS "\\statInfoToArray") - 1,
		0
	);
	ZVAL_STR(&func, fqfn);

	if (call_user_function(EG(function_table), NULL, &func, ret, 1, stat_iface) != SUCCESS) {
		zval_ptr_dtor(&func);
		ZVAL_FALSE(ret);
		return 0;
	}
	zval_ptr_dtor(&func);

	if (EG(exception)) {
		return 0;
	}
	if (Z_TYPE_P(ret) == IS_FALSE) {
		return 1;
	}
	return 1;
}

static void raidkon_fs_invoke_invalidate_stat_cache(zend_string *path)
{
	zval args[2];
	zend_string *parent;

	if (path && ZSTR_LEN(path) > 0) {
		ZVAL_TRUE(&args[0]);
		ZVAL_STR(&args[1], path);
		raidkon_fs_invoke_php_internal("clearstatcache", args, 2, &args[0]);
		zval_ptr_dtor(&args[0]);

		parent = zend_string_init(ZSTR_VAL(path), ZSTR_LEN(path), 0);
		ZSTR_LEN(parent) = php_dirname(ZSTR_VAL(parent), ZSTR_LEN(parent));
		if (ZSTR_LEN(parent) > 0 && !zend_string_equals_literal(parent, ".")
			&& !zend_string_equals(parent, path)) {
			ZVAL_TRUE(&args[0]);
			ZVAL_STR(&args[1], parent);
			raidkon_fs_invoke_php_internal("clearstatcache", args, 2, &args[0]);
			zval_ptr_dtor(&args[0]);
		}
		zend_string_release(parent);
	} else {
		raidkon_fs_invoke_php_internal("clearstatcache", NULL, 0, &args[0]);
		zval_ptr_dtor(&args[0]);
	}

	if (raidkon_unified_entity_directory_stream_ce) {
		zval invalidate_args[1];
		ZVAL_STR(&invalidate_args[0], path ? path : zend_empty_string);
		zend_call_method_with_1_params(
			NULL,
			raidkon_unified_entity_directory_stream_ce,
			NULL,
			"invalidateForPathChange",
			NULL,
			&invalidate_args[0]
		);
		zval_ptr_dtor(&invalidate_args[0]);
	}
}

static bool raidkon_fs_invoke_path_under_mount(zend_string *absolute_path)
{
	size_t len;

	if (!absolute_path || ZSTR_LEN(absolute_path) == 0) {
		return 0;
	}

	len = ZSTR_LEN(absolute_path);
	while (len > 0 && ZSTR_VAL(absolute_path)[len - 1] == '/') {
		len--;
	}

	return raidkon_fs_handler_path_has_registered(ZSTR_VAL(absolute_path), len);
}

static bool raidkon_fs_invoke_resolve_entity_at(
	const char *func_lc,
	zval *args,
	uint32_t num_args,
	int slot,
	zval *entity_out
)
{
	zval normalized[32];
	zend_string *cwd_zs = NULL;
	const raidkon_fs_invoke_meta_row *meta;
	zval path_obj;

	if (slot < 0 || slot >= 32 || num_args > 32) {
		return 0;
	}

	meta = raidkon_fs_invoke_meta_get(func_lc);
	if (raidkon_fs_invoke_args_need_cwd(args, num_args, meta)) {
		cwd_zs = raidkon_fs_invoke_process_cwd();
	}

	raidkon_fs_invoke_normalize_args(args, num_args, cwd_zs, meta, normalized);
	if (cwd_zs) {
		zend_string_release(cwd_zs);
	}

	if (Z_TYPE(normalized[slot]) != IS_STRING || Z_STRLEN(normalized[slot]) == 0) {
		raidkon_fs_invoke_dtor_args(normalized, num_args);
		return 0;
	}

	if (!raidkon_fs_invoke_path_to_path_obj(Z_STR(normalized[slot]), &path_obj)) {
		raidkon_fs_invoke_dtor_args(normalized, num_args);
		return 0;
	}

	if (!raidkon_fs_entity_ce) {
		zval_ptr_dtor(&path_obj);
		raidkon_fs_invoke_dtor_args(normalized, num_args);
		return 0;
	}

	object_init_ex(entity_out, raidkon_fs_entity_ce);
	zend_call_method_with_1_params(
		Z_OBJ_P(entity_out), raidkon_fs_entity_ce, NULL, "__construct", NULL, &path_obj);
	if (EG(exception)) {
		zval_ptr_dtor(&path_obj);
		zval_ptr_dtor(entity_out);
		raidkon_fs_invoke_dtor_args(normalized, num_args);
		return 0;
	}
	zval_ptr_dtor(&path_obj);
	raidkon_fs_invoke_dtor_args(normalized, num_args);

	if (EG(exception)) {
		zval_ptr_dtor(entity_out);
		return 0;
	}

	return 1;
}

static zval *raidkon_fs_invoke_read_option(zval *args, uint32_t num_args, zval *opt_storage)
{
	if (!raidkon_fs_read_option_ce) {
		ZVAL_NULL(opt_storage);
		return opt_storage;
	}

	object_init_ex(opt_storage, raidkon_fs_read_option_ce);
	if (num_args > 1) {
		zend_update_property_bool(
			raidkon_fs_read_option_ce, Z_OBJ_P(opt_storage), "useIncludePath", sizeof("useIncludePath") - 1,
			zend_is_true(&args[1]));
	}
	if (num_args > 3) {
		zend_update_property_long(
			raidkon_fs_read_option_ce, Z_OBJ_P(opt_storage), "offset", sizeof("offset") - 1, zval_get_long(&args[3]));
	}
	if (num_args > 4 && Z_TYPE(args[4]) != IS_NULL) {
		zend_update_property_long(
			raidkon_fs_read_option_ce, Z_OBJ_P(opt_storage), "length", sizeof("length") - 1, zval_get_long(&args[4]));
	}

	return opt_storage;
}

static zval *raidkon_fs_invoke_write_option(zval *args, uint32_t num_args, zval *opt_storage)
{
	zend_long flags = num_args > 2 ? zval_get_long(&args[2]) : 0;

	if (!raidkon_fs_write_option_ce || !raidkon_fs_write_mode_ce) {
		ZVAL_NULL(opt_storage);
		return opt_storage;
	}

	object_init_ex(opt_storage, raidkon_fs_write_option_ce);
	{
		zval mode_obj;
		const char *mode_case = ((flags & PHP_FILE_APPEND) != 0) ? "Append" : "Replace";
		zend_object *case_obj = zend_enum_get_case_cstr(raidkon_fs_write_mode_ce, mode_case);

		if (case_obj) {
			/* ZVAL_OBJ_COPY, а не ZVAL_OBJ: zend_enum_get_case_cstr
			 * возвращает КЭШИРОВАННЫЙ объект кейса из таблицы констант
			 * класса и владение им не передаёт. С ZVAL_OBJ следующий
			 * zval_ptr_dtor уменьшал refcount общего объекта; после
			 * нескольких file_put_contents он падал до нуля, объект
			 * освобождался, но оставался в таблице констант — следующее
			 * обращение читало освобождённую память и рушило кучу.
			 *
			 * Именно поэтому падение плавало по номеру записи (второй,
			 * третий) и не воспроизводилось на одиночной записи:
			 * нужно было накопить столько dtor, чтобы refcount дошёл
			 * до нуля. Симптом — zend_mm_heap corrupted + SIGABRT
			 * в flysystem/ramsey-uuid, где тесты пишут файлы повторно.
			 */			ZVAL_OBJ_COPY(&mode_obj, case_obj);
			zend_update_property(raidkon_fs_write_option_ce, Z_OBJ_P(opt_storage), "mode", sizeof("mode") - 1, &mode_obj);
			zval_ptr_dtor(&mode_obj);
		}
	}
	zend_update_property_bool(
		raidkon_fs_write_option_ce, Z_OBJ_P(opt_storage), "lock", sizeof("lock") - 1,
#ifdef LOCK_EX
		(flags & LOCK_EX) != 0
#else
		0
#endif
	);

	return opt_storage;
}

static bool raidkon_fs_invoke_fopen_mode_creates(const char *mode)
{
	char buf[16];
	size_t i = 0;

	while (mode[i] == 'b' || mode[i] == 't') {
		i++;
	}
	if (mode[i] == '\0') {
		return 0;
	}

	return strchr("waxc", mode[i]) != NULL;
}

static bool raidkon_fs_invoke_without_existing_info(const char *func_lc, zval *args, uint32_t num_args)
{
	if (strcmp(func_lc, "file_put_contents") == 0 || strcmp(func_lc, "mkdir") == 0
		|| strcmp(func_lc, "symlink") == 0 || strcmp(func_lc, "touch") == 0
		|| strcmp(func_lc, "link") == 0) {
		return 1;
	}
	if (strcmp(func_lc, "fopen") == 0) {
		const char *mode = "r";
		if (num_args > 1 && Z_TYPE(args[1]) == IS_STRING) {
			mode = Z_STRVAL(args[1]);
		}
		return raidkon_fs_invoke_fopen_mode_creates(mode);
	}
	return 0;
}

static int raidkon_fs_invoke_zval_str_compare(Bucket *a, Bucket *b)
{
	if (Z_TYPE(a->val) != IS_STRING || Z_TYPE(b->val) != IS_STRING) {
		return 0;
	}

	return strcmp(Z_STRVAL(a->val), Z_STRVAL(b->val));
}

static bool raidkon_fs_invoke_args_use_stream_wrapper(
	const char *func_lc,
	zval *args,
	uint32_t num_args
)
{
	const raidkon_fs_invoke_meta_row *meta = raidkon_fs_invoke_meta_get(func_lc);

	for (uint8_t s = 0; s < meta->num_slots; s++) {
		int8_t slot = meta->path_slots[s];

		if (slot < 0 || (uint32_t) slot >= num_args) {
			continue;
		}
		if (meta->slot_kinds[s] != RAIDKON_INVOKE_KIND_PATH) {
			continue;
		}
		if (Z_TYPE(args[slot]) == IS_STRING
			&& Z_STRLEN(args[slot]) > 0
			&& raidkon_fs_invoke_is_stream_wrapper_path(Z_STRVAL(args[slot]), Z_STRLEN(args[slot]))) {
			return 1;
		}
	}

	return 0;
}

static bool raidkon_fs_invoke_php_bool_zval(zval *value, zval *ret)
{
	ZVAL_BOOL(ret, Z_TYPE_P(value) == IS_TRUE);
	return 1;
}

static bool raidkon_fs_invoke_to_resource(zval *handle, zval *ret)
{
	zval args[1];

	ZVAL_COPY(&args[0], handle);
	if (raidkon_spl_fs_call_ns_func(
		"raidkon\\unified\\polyfill\\stream\\toResource",
		args,
		1,
		ret
	) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		return 0;
	}
	zval_ptr_dtor(&args[0]);

	return !EG(exception);
}

static zval *raidkon_fs_invoke_open_option(zval *args, uint32_t num_args, zval *opt_storage)
{
	if (!raidkon_fs_open_option_ce) {
		ZVAL_NULL(opt_storage);
		return opt_storage;
	}

	object_init_ex(opt_storage, raidkon_fs_open_option_ce);
	if (num_args > 2) {
		zend_update_property_bool(
			raidkon_fs_open_option_ce, Z_OBJ_P(opt_storage), "useIncludePath", sizeof("useIncludePath") - 1,
			zend_is_true(&args[2]));
	}
	if (num_args > 3) {
		zend_update_property(
			raidkon_fs_open_option_ce, Z_OBJ_P(opt_storage), "context", sizeof("context") - 1, &args[3]);
	}

	return opt_storage;
}

static zval *raidkon_fs_invoke_dir_option_from_args(zval *args, uint32_t num_args, zval *opt_storage)
{
	if (!raidkon_fs_dir_option_ce) {
		ZVAL_NULL(opt_storage);
		return opt_storage;
	}

	object_init_ex(opt_storage, raidkon_fs_dir_option_ce);
	zend_update_property_long(
		raidkon_fs_dir_option_ce, Z_OBJ_P(opt_storage), "permissions", sizeof("permissions") - 1,
		num_args > 1 ? zval_get_long(&args[1]) : 0777);
	zend_update_property_bool(
		raidkon_fs_dir_option_ce, Z_OBJ_P(opt_storage), "recursive", sizeof("recursive") - 1,
		num_args > 2 ? zend_is_true(&args[2]) : 0);
	if (num_args > 3) {
		zend_update_property(raidkon_fs_dir_option_ce, Z_OBJ_P(opt_storage), "context", sizeof("context") - 1, &args[3]);
	}

	return opt_storage;
}

static zval *raidkon_fs_invoke_hash_option(zval *args, uint32_t num_args, zval *opt_storage)
{
	if (!raidkon_fs_hash_option_ce) {
		ZVAL_NULL(opt_storage);
		return opt_storage;
	}

	object_init_ex(opt_storage, raidkon_fs_hash_option_ce);
	zend_update_property_bool(
		raidkon_fs_hash_option_ce, Z_OBJ_P(opt_storage), "binary", sizeof("binary") - 1,
		num_args > 1 ? zend_is_true(&args[1]) : 0);

	return opt_storage;
}

static bool raidkon_fs_invoke_path_type_to_php(zval *type_zv, zval *ret)
{
	zval type_str;

	if (Z_TYPE_P(type_zv) == IS_NULL) {
		ZVAL_FALSE(ret);
		return 1;
	}

	if (raidkon_fs_path_type_ce && instanceof_function(Z_OBJCE_P(type_zv), raidkon_fs_path_type_ce)) {
		zend_call_method_with_0_params(Z_OBJ_P(type_zv), Z_OBJCE_P(type_zv), NULL, "name", &type_str);
		if (EG(exception) || Z_TYPE(type_str) != IS_STRING) {
			zval_ptr_dtor(&type_str);
			ZVAL_FALSE(ret);
			return 1;
		}
		{
			zend_string *name = Z_STR(type_str);
			if (zend_string_equals_literal(name, "File")) {
				ZVAL_STRING(ret, "file");
			} else if (zend_string_equals_literal(name, "Dir")) {
				ZVAL_STRING(ret, "dir");
			} else if (zend_string_equals_literal(name, "Link")) {
				ZVAL_STRING(ret, "link");
			} else if (zend_string_equals_literal(name, "Fifo")) {
				ZVAL_STRING(ret, "fifo");
			} else if (zend_string_equals_literal(name, "Char")) {
				ZVAL_STRING(ret, "char");
			} else if (zend_string_equals_literal(name, "Block")) {
				ZVAL_STRING(ret, "block");
			} else if (zend_string_equals_literal(name, "Socket")) {
				ZVAL_STRING(ret, "socket");
			} else {
				ZVAL_STRING(ret, "unknown");
			}
		}
		zval_ptr_dtor(&type_str);
		return 1;
	}

	ZVAL_FALSE(ret);
	return 1;
}

static bool raidkon_fs_invoke_file_put_contents_payload(zval *data, zval *out)
{
	if (Z_TYPE_P(data) == IS_STRING) {
		ZVAL_COPY(out, data);
		return 1;
	}
	if (Z_TYPE_P(data) == IS_RESOURCE) {
		zval stream_args[1];
		zval contents;

		ZVAL_COPY(&stream_args[0], data);
		if (!raidkon_unified_orig_call("stream_get_contents", stream_args, 1, &contents)) {
			zval_ptr_dtor(&stream_args[0]);
			ZVAL_EMPTY_STRING(out);
			return 1;
		}
		zval_ptr_dtor(&stream_args[0]);
		if (Z_TYPE(contents) == IS_FALSE) {
			zval_ptr_dtor(&contents);
			ZVAL_EMPTY_STRING(out);
		} else {
			ZVAL_COPY_VALUE(out, &contents);
		}
		return 1;
	}

	ZVAL_COPY(out, data);
	zend_string *cast = zval_get_string(out);
	zval_ptr_dtor(out);
	ZVAL_STR(out, cast);
	return 1;
}

static bool raidkon_fs_invoke_info_method(zval *entity, const char *method, zval *ret)
{
	zval info;

	if (!zend_call_method_with_0_params(Z_OBJ_P(entity), Z_OBJCE_P(entity), NULL, "getInfo", &info)) {
		return 0;
	}
	if (EG(exception)) {
		zval_ptr_dtor(&info);
		return 0;
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, method, ret);
	zval_ptr_dtor(&info);

	return !EG(exception);
}

static bool raidkon_fs_invoke_dispatch_pathinfo(zval *path_obj, zval *args, uint32_t num_args, zval *ret)
{
	zend_long flags = PHP_PATHINFO_ALL;
	zval info;
	zval dirname;
	zval basename;
	zval extension;
	zval filename;

	if (num_args > 1) {
		flags = zval_get_long(&args[1]);
	}
	if (!zend_call_method_with_0_params(Z_OBJ_P(path_obj), Z_OBJCE_P(path_obj), NULL, "getInfo", &info)
		|| EG(exception)) {
		return 0;
	}

	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "getDirname", &dirname);
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "getBasename", &basename);
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "getExtension", &extension);
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "getFilename", &filename);
	zval_ptr_dtor(&info);
	if (EG(exception)) {
		zval_ptr_dtor(&dirname);
		zval_ptr_dtor(&basename);
		zval_ptr_dtor(&extension);
		zval_ptr_dtor(&filename);
		return 0;
	}

	if (flags == PHP_PATHINFO_DIRNAME) {
		ZVAL_COPY_VALUE(ret, &dirname);
		zval_ptr_dtor(&basename);
		zval_ptr_dtor(&extension);
		zval_ptr_dtor(&filename);
		return 1;
	}
	if (flags == PHP_PATHINFO_BASENAME) {
		zval_ptr_dtor(&dirname);
		ZVAL_COPY_VALUE(ret, &basename);
		zval_ptr_dtor(&extension);
		zval_ptr_dtor(&filename);
		return 1;
	}
	if (flags == PHP_PATHINFO_EXTENSION) {
		zval_ptr_dtor(&dirname);
		zval_ptr_dtor(&basename);
		ZVAL_COPY_VALUE(ret, &extension);
		zval_ptr_dtor(&filename);
		return 1;
	}
	if (flags == PHP_PATHINFO_FILENAME) {
		zval_ptr_dtor(&dirname);
		zval_ptr_dtor(&basename);
		zval_ptr_dtor(&extension);
		ZVAL_COPY_VALUE(ret, &filename);
		return 1;
	}

	array_init(ret);
	add_assoc_zval(ret, "dirname", &dirname);
	add_assoc_zval(ret, "basename", &basename);
	add_assoc_zval(ret, "extension", &extension);
	add_assoc_zval(ret, "filename", &filename);
	return 1;
}

static bool raidkon_fs_invoke_scandir_append_from_list_iter(zval *list_iter, zval *tail)
{
	return raidkon_fs_list_iterator_append_entry_basenames(list_iter, tail);
}

static bool raidkon_fs_invoke_scandir_list_from_fs(zval *path_obj, zval *tail)
{
	zval path_str;
	zval resolve_args[1];
	zval fs;
	zval list_iter;

	ZVAL_UNDEF(&path_str);
	ZVAL_UNDEF(&fs);
	ZVAL_UNDEF(&list_iter);

	ZVAL_COPY(&resolve_args[0], path_obj);
	if (!raidkon_fs_fs_registry_ce
		|| raidkon_spl_fs_call_static_method(raidkon_fs_fs_registry_ce, "resolve", resolve_args, 1, &fs) != SUCCESS
		|| EG(exception) || Z_TYPE(fs) != IS_OBJECT) {
		zval_ptr_dtor(&resolve_args[0]);
		return 0;
	}
	zval_ptr_dtor(&resolve_args[0]);

	zend_call_method_with_0_params(Z_OBJ_P(path_obj), Z_OBJCE_P(path_obj), NULL, "getPath", &path_str);
	if (EG(exception) || Z_TYPE(path_str) != IS_STRING) {
		zval_ptr_dtor(&fs);
		zval_ptr_dtor(&path_str);
		return 0;
	}

	zend_call_method_with_1_params(Z_OBJ(fs), Z_OBJCE(fs), NULL, "entities", &list_iter, &path_str);
	zval_ptr_dtor(&fs);
	zval_ptr_dtor(&path_str);
	if (EG(exception) || Z_TYPE(list_iter) != IS_OBJECT) {
		zval_ptr_dtor(&list_iter);
		return 0;
	}

	raidkon_fs_invoke_scandir_append_from_list_iter(&list_iter, tail);
	zval_ptr_dtor(&list_iter);

	return !EG(exception);
}

static bool raidkon_fs_invoke_scandir_from_path(zval *entity, zval *path_obj, zval *args, uint32_t num_args, zval *ret)
{
	zval tail;
	zend_long sort_order = 0;
	zend_ulong idx;
	zend_string *key;
	zval *entry_zv;

	if (!raidkon_fs_invoke_entity_bool(entity, "isDir", ret)) {
		return EG(exception) ? 0 : 1;
	}
	if (Z_TYPE_P(ret) != IS_TRUE) {
		ZVAL_FALSE(ret);
		return 1;
	}

	array_init(&tail);
	if (!raidkon_fs_invoke_scandir_list_from_fs(path_obj, &tail)) {
		zval_ptr_dtor(&tail);
		return 0;
	}

	if (num_args > 1) {
		sort_order = zval_get_long(&args[1]);
	}
#ifdef SCANDIR_SORT_ASCENDING
	if (sort_order == SCANDIR_SORT_ASCENDING) {
		zend_hash_sort(Z_ARRVAL(tail), raidkon_fs_invoke_zval_str_compare, 0);
	} else if (
#ifdef SCANDIR_SORT_DESCENDING
		sort_order == SCANDIR_SORT_DESCENDING
#else
		0
#endif
	) {
		zend_hash_sort(Z_ARRVAL(tail), raidkon_fs_invoke_zval_str_compare, 1);
	} else if (
#ifndef SCANDIR_SORT_NONE
		1
#else
		sort_order != SCANDIR_SORT_NONE
#endif
	) {
		zend_hash_sort(Z_ARRVAL(tail), raidkon_fs_invoke_zval_str_compare, 0);
	}
#else
	(void) sort_order;
	zend_hash_sort(Z_ARRVAL(tail), raidkon_fs_invoke_zval_str_compare, 0);
#endif

	array_init(ret);
	add_index_str(ret, 0, zend_string_init(".", 1, 0));
	add_index_str(ret, 1, zend_string_init("..", 2, 0));
	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL(tail), idx, key, entry_zv) {
		if (Z_TYPE_P(entry_zv) != IS_STRING) {
			continue;
		}
		add_next_index_str(ret, zend_string_copy(Z_STR_P(entry_zv)));
	} ZEND_HASH_FOREACH_END();
	zval_ptr_dtor(&tail);

	return 1;
}

static bool raidkon_fs_invoke_dispatch_readfile(zval *entity, zval *args, uint32_t num_args, zval *ret)
{
	zval read_opt;
	zval content;

	raidkon_fs_invoke_read_option(args, num_args, &read_opt);
	if (!raidkon_fs_invoke_entity_op(entity, "getContent", "getContent", &content, 1, &read_opt)) {
		zval_ptr_dtor(&read_opt);
		return 0;
	}
	zval_ptr_dtor(&read_opt);

	if (Z_TYPE(content) == IS_NULL) {
		zval_ptr_dtor(&content);
		ZVAL_FALSE(ret);
		return 1;
	}
	if (Z_TYPE(content) == IS_STRING && Z_STRLEN(content) > 0) {
		php_output_write(Z_STRVAL(content), Z_STRLEN(content));
	}
	if (Z_TYPE(content) == IS_STRING) {
		ZVAL_LONG(ret, (zend_long) Z_STRLEN(content));
	} else {
		zend_string *s = zval_get_string(&content);
		php_output_write(ZSTR_VAL(s), ZSTR_LEN(s));
		ZVAL_LONG(ret, (zend_long) ZSTR_LEN(s));
		zend_string_release(s);
	}
	zval_ptr_dtor(&content);
	return 1;
}

static bool raidkon_fs_invoke_dispatch_highlight_file(zval *entity, zval *args, uint32_t num_args, zval *ret)
{
	zval content;

	if (!raidkon_fs_invoke_entity_op(entity, "getContent", "getContent", &content, 0, NULL)) {
		return 0;
	}
	if (Z_TYPE(content) == IS_NULL) {
		zval_ptr_dtor(&content);
		ZVAL_FALSE(ret);
		return 1;
	}
	if (num_args > 1 && zend_is_true(&args[1])) {
		ZVAL_COPY_VALUE(ret, &content);
		return 1;
	}
	if (Z_TYPE(content) == IS_STRING && Z_STRLEN(content) > 0) {
		php_output_write(Z_STRVAL(content), Z_STRLEN(content));
	}
	zval_ptr_dtor(&content);
	ZVAL_TRUE(ret);
	return 1;
}

static bool raidkon_fs_invoke_dispatch_fopen(zval *entity, zval *args, uint32_t num_args, zval *ret)
{
	zval open_opt;
	zval mode_zv;
	zval handle;
	zval open_args[2];
	const char *mode = "r";

	if (num_args > 1 && Z_TYPE(args[1]) == IS_STRING) {
		mode = Z_STRVAL(args[1]);
	}

	raidkon_fs_invoke_open_option(args, num_args, &open_opt);
	ZVAL_STRING(&mode_zv, mode);
	ZVAL_COPY(&open_args[0], &mode_zv);
	ZVAL_COPY(&open_args[1], &open_opt);
	raidkon_fs_invoke_ensure_spl_ce();
	if (raidkon_fs_entity_ce && instanceof_function(Z_OBJCE_P(entity), raidkon_fs_entity_ce)) {
		if (!raidkon_fs_invoke_entity_method(entity, "open", &handle, 2, open_args)) {
			zval_ptr_dtor(&mode_zv);
			zval_ptr_dtor(&open_args[0]);
			zval_ptr_dtor(&open_args[1]);
			zval_ptr_dtor(&open_opt);
			return 0;
		}
	} else if (!raidkon_fs_invoke_fs_method(entity, "open", &handle, 2, open_args)) {
		zval_ptr_dtor(&mode_zv);
		zval_ptr_dtor(&open_args[0]);
		zval_ptr_dtor(&open_args[1]);
		zval_ptr_dtor(&open_opt);
		return 0;
	}
	zval_ptr_dtor(&mode_zv);
	zval_ptr_dtor(&open_args[0]);
	zval_ptr_dtor(&open_args[1]);
	zval_ptr_dtor(&open_opt);

	if (Z_TYPE(handle) == IS_NULL) {
		zval_ptr_dtor(&handle);
		ZVAL_FALSE(ret);
		return 1;
	}
	if (!raidkon_fs_invoke_to_resource(&handle, ret)) {
		zval_ptr_dtor(&handle);
		ZVAL_FALSE(ret);
		return 1;
	}
	zval_ptr_dtor(&handle);
	return 1;
}

static bool raidkon_fs_invoke_dispatch_opendir(zval *entity, zval *entity_path, zval *ret)
{
	zval is_dir;
	zval eds;
	zval proxy;
	zval to_res;

	if (!raidkon_fs_invoke_entity_bool(entity, "isDir", &is_dir)) {
		return EG(exception) ? 0 : 1;
	}
	if (Z_TYPE(is_dir) != IS_TRUE) {
		ZVAL_FALSE(ret);
		return 1;
	}

	if (!raidkon_unified_entity_directory_stream_ce || !raidkon_unified_directory_proxy_stream_ce) {
		ZVAL_FALSE(ret);
		return 1;
	}

	object_init_ex(&eds, raidkon_unified_entity_directory_stream_ce);
	zend_call_method_with_1_params(
		Z_OBJ(eds), raidkon_unified_entity_directory_stream_ce, NULL, "__construct", NULL, entity_path);
	if (EG(exception)) {
		zval_ptr_dtor(&eds);
		ZVAL_FALSE(ret);
		return 1;
	}

	object_init_ex(&proxy, raidkon_unified_directory_proxy_stream_ce);
	zend_call_method_with_1_params(
		Z_OBJ(proxy), raidkon_unified_directory_proxy_stream_ce, NULL, "__construct", NULL, &eds);
	zval_ptr_dtor(&eds);
	if (EG(exception)) {
		zval_ptr_dtor(&proxy);
		ZVAL_FALSE(ret);
		return 1;
	}

	if (!raidkon_fs_invoke_to_resource(&proxy, &to_res)) {
		zval_ptr_dtor(&proxy);
		ZVAL_FALSE(ret);
		return 1;
	}
	zval_ptr_dtor(&proxy);
	ZVAL_COPY_VALUE(ret, &to_res);
	return 1;
}

static bool raidkon_fs_invoke_dispatch_dir(zval *entity_path, zval *ret)
{
	zval path_str;
	zval args[1];

	zend_call_method_with_0_params(Z_OBJ_P(entity_path), Z_OBJCE_P(entity_path), NULL, "getPath", &path_str);
	if (EG(exception) || Z_TYPE(path_str) != IS_STRING) {
		if (Z_TYPE(path_str) != IS_UNDEF) {
			zval_ptr_dtor(&path_str);
		}
		return 0;
	}

	ZVAL_COPY(&args[0], &path_str);
	if (!raidkon_unified_orig_call("dir", args, 1, ret)) {
		zval_ptr_dtor(&args[0]);
		zval_ptr_dtor(&path_str);
		if (Z_TYPE_P(ret) != IS_UNDEF) {
			zval_ptr_dtor(ret);
		}
		ZVAL_FALSE(ret);
		return 1;
	}
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&path_str);

	if (EG(exception)) {
		if (Z_TYPE_P(ret) != IS_UNDEF) {
			zval_ptr_dtor(ret);
		}
		return 0;
	}

	return 1;
}

static bool raidkon_fs_invoke_dispatch_filesize(zval *entity, zval *ret)
{
	zval info;
	zval exists;
	zval size;

	if (!zend_call_method_with_0_params(Z_OBJ_P(entity), Z_OBJCE_P(entity), NULL, "getInfo", &info)) {
		return 0;
	}
	if (EG(exception)) {
		zval_ptr_dtor(&info);
		return 0;
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "exists", &exists);
	if (EG(exception) || !zend_is_true(&exists)) {
		zval_ptr_dtor(&exists);
		zval_ptr_dtor(&info);
		ZVAL_FALSE(ret);
		return 1;
	}
	zval_ptr_dtor(&exists);
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "getSize", &size);
	zval_ptr_dtor(&info);
	if (EG(exception)) {
		return 0;
	}
	raidkon_fs_invoke_php_or_false(&size, ret);
	zval_ptr_dtor(&size);
	return 1;
}

static bool raidkon_fs_invoke_dispatch_touch(zval *entity, zval *entity_path, zval *args, uint32_t num_args, zval *ret)
{
	zval touch_args[2];
	uint32_t n = 0;
	zval tmp;

	if (num_args > 1) {
		ZVAL_COPY(&touch_args[n++], &args[1]);
	}
	if (num_args > 2) {
		ZVAL_COPY(&touch_args[n++], &args[2]);
	}

	if (!raidkon_fs_invoke_entity_op(entity, "touch", "touch", &tmp, n, n > 0 ? touch_args : NULL)) {
		for (uint32_t i = 0; i < n; i++) {
			zval_ptr_dtor(&touch_args[i]);
		}
		return 0;
	}
	for (uint32_t i = 0; i < n; i++) {
		zval_ptr_dtor(&touch_args[i]);
	}

	raidkon_fs_invoke_php_bool_zval(&tmp, ret);
	if (Z_TYPE_P(ret) == IS_TRUE) {
		zend_string *p;
		if (raidkon_fs_invoke_entity_path_str(entity, &p)) {
			raidkon_fs_invoke_invalidate_stat_cache(p);
			zend_string_release(p);
		}
	}
	zval_ptr_dtor(&tmp);
	return 1;
}

static bool raidkon_fs_invoke_file_from_entity(zval *entity, zval *args, uint32_t num_args, zval *ret)
{
	zval content;
	zend_long flags = num_args > 1 ? zval_get_long(&args[1]) : 0;

	if (!raidkon_fs_invoke_entity_op(entity, "getContent", "getContent", &content, 0, NULL)) {
		return 0;
	}
	if (Z_TYPE(content) == IS_NULL) {
		zval_ptr_dtor(&content);
		ZVAL_FALSE(ret);
		return 1;
	}
	if (Z_TYPE(content) == IS_STRING && Z_STRLEN(content) == 0) {
		if ((flags & PHP_FILE_SKIP_EMPTY_LINES) != 0) {
			zval_ptr_dtor(&content);
			array_init(ret);
			return 1;
		}
		zval_ptr_dtor(&content);
		array_init(ret);
		add_index_str(ret, 0, zend_empty_string);
		return 1;
	}

	{
		zend_string *s = zval_get_string(&content);
		const char *eol = strstr(ZSTR_VAL(s), "\r\n") ? "\r\n" : "\n";
		zval lines_zv;
		zval split_args[2];

		ZVAL_STRING(&split_args[0], eol);
		ZVAL_STR(&split_args[1], s);
		if (!raidkon_unified_orig_call("explode", split_args, 2, &lines_zv)) {
			zval_ptr_dtor(&split_args[0]);
			zval_ptr_dtor(&split_args[1]);
			zval_ptr_dtor(&content);
			return 0;
		}
		zval_ptr_dtor(&split_args[0]);
		zval_ptr_dtor(&split_args[1]);
		zval_ptr_dtor(&content);

		if ((flags & PHP_FILE_IGNORE_NEW_LINES) != 0 && Z_TYPE(lines_zv) == IS_ARRAY) {
			zval *line_zv;
			ZEND_HASH_FOREACH_VAL(Z_ARRVAL(lines_zv), line_zv) {
				if (Z_TYPE_P(line_zv) == IS_STRING) {
					zval rtrim_args[2];
					zval trimmed;

					ZVAL_COPY(&rtrim_args[0], line_zv);
					ZVAL_STRING(&rtrim_args[1], "\r");
					if (raidkon_unified_orig_call("rtrim", rtrim_args, 2, &trimmed)) {
						zval_ptr_dtor(line_zv);
						ZVAL_COPY_VALUE(line_zv, &trimmed);
					} else {
						zval_ptr_dtor(&trimmed);
					}
					zval_ptr_dtor(&rtrim_args[0]);
					zval_ptr_dtor(&rtrim_args[1]);
				}
			} ZEND_HASH_FOREACH_END();
		}

		ZVAL_COPY_VALUE(ret, &lines_zv);
		return 1;
	}
}

static bool raidkon_fs_invoke_dispatch_file_get_contents(zval *entity, zval *args, uint32_t num_args, zval *ret)
{
	zval read_opt;
	zval content;

	ZVAL_UNDEF(&content);
	raidkon_fs_invoke_read_option(args, num_args, &read_opt);
	if (!raidkon_fs_invoke_entity_op(entity, "getContent", "getContent", &content, 1, &read_opt)) {
		zval_ptr_dtor(&read_opt);
		return 0;
	}
	zval_ptr_dtor(&read_opt);

	if (Z_TYPE(content) == IS_NULL) {
		zval_ptr_dtor(&content);
		ZVAL_FALSE(ret);
		return 1;
	}

	if (num_args > 3) {
		zend_long offset = zval_get_long(&args[3]);
		zend_long length = (num_args > 4 && Z_TYPE(args[4]) != IS_NULL) ? zval_get_long(&args[4]) : -1;

		if (Z_TYPE(content) == IS_STRING) {
			zend_string *s = Z_STR(content);
			size_t off = (size_t) offset;
			if (off > ZSTR_LEN(s)) {
				off = ZSTR_LEN(s);
			}
			if (length >= 0) {
				size_t len = (size_t) length;
				if (off + len > ZSTR_LEN(s)) {
					len = ZSTR_LEN(s) - off;
				}
				ZVAL_STRINGL(ret, ZSTR_VAL(s) + off, len);
			} else {
				ZVAL_STRINGL(ret, ZSTR_VAL(s) + off, ZSTR_LEN(s) - off);
			}
			zval_ptr_dtor(&content);
			return 1;
		}
	}

	ZVAL_COPY_VALUE(ret, &content);
	return 1;
}

static bool raidkon_fs_invoke_dispatch_start_existing(
	const char *func_lc,
	zval *entity,
	zval *path_obj,
	zval *args,
	uint32_t num_args,
	zval *ret
)
{
	zval info;
	zval tmp;
	zval entity_path;

	ZVAL_UNDEF(&entity_path);

	if (strcmp(func_lc, "is_writable") == 0) {
		return raidkon_fs_invoke_entity_bool(entity, "isWritable", ret);
	}
	if (strcmp(func_lc, "is_readable") == 0) {
		return raidkon_fs_invoke_entity_bool(entity, "isReadable", ret);
	}
	if (strcmp(func_lc, "file_exists") == 0) {
		return raidkon_fs_invoke_entity_bool(entity, "exists", ret);
	}
	if (strcmp(func_lc, "is_dir") == 0) {
		return raidkon_fs_invoke_entity_bool(entity, "isDir", ret);
	}
	if (strcmp(func_lc, "is_file") == 0) {
		return raidkon_fs_invoke_entity_bool(entity, "isFile", ret);
	}
	if (strcmp(func_lc, "is_link") == 0) {
		return raidkon_fs_invoke_entity_bool(entity, "isLink", ret);
	}
	if (strcmp(func_lc, "file_get_contents") == 0) {
		return raidkon_fs_invoke_dispatch_file_get_contents(entity, args, num_args, ret);
	}
	if (strcmp(func_lc, "scandir") == 0) {
		return raidkon_fs_invoke_scandir_from_path(entity, path_obj, args, num_args, ret);
	}

	zend_call_method_with_0_params(Z_OBJ_P(entity), Z_OBJCE_P(entity), NULL, "getPath", &entity_path);
	if (EG(exception) || Z_TYPE(entity_path) != IS_OBJECT) {
		if (Z_TYPE(entity_path) != IS_UNDEF) {
			zval_ptr_dtor(&entity_path);
		}
		return 0;
	}

	if (strcmp(func_lc, "is_executable") == 0) {
		if (raidkon_fs_invoke_info_method(entity, "isExecutable", ret)) {
			zval_ptr_dtor(&entity_path);
			return 1;
		}
		zval_ptr_dtor(&entity_path);
		return 0;
	}
	if (strcmp(func_lc, "realpath") == 0) {
		if (raidkon_fs_invoke_entity_op(entity, "realpath", "realpath", &tmp, 0, NULL)) {
			raidkon_fs_invoke_php_or_false(&tmp, ret);
			zval_ptr_dtor(&tmp);
			zval_ptr_dtor(&entity_path);
			return 1;
		}
		zval_ptr_dtor(&entity_path);
		return 0;
	}
	if (strcmp(func_lc, "stat") == 0 || strcmp(func_lc, "lstat") == 0) {
		const char *info_method = strcmp(func_lc, "lstat") == 0 ? "getLstat" : "getStat";
		if (!zend_call_method_with_0_params(Z_OBJ_P(entity), Z_OBJCE_P(entity), NULL, "getInfo", &info)) {
			zval_ptr_dtor(&entity_path);
			return 0;
		}
		if (EG(exception)) {
			zval_ptr_dtor(&entity_path);
			return 0;
		}
		zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, info_method, &tmp);
		zval_ptr_dtor(&info);
		if (EG(exception)) {
			zval_ptr_dtor(&entity_path);
			return 0;
		}
		raidkon_fs_invoke_stat_to_php(&tmp, ret);
		zval_ptr_dtor(&tmp);
		zval_ptr_dtor(&entity_path);
		return 1;
	}
	if (strcmp(func_lc, "unlink") == 0) {
		zval ctx = (num_args > 1) ? args[1] : *((zval *) &zend_empty_array);
		if (raidkon_fs_invoke_entity_op(entity, "unlink", "unlink", &tmp, num_args > 1 ? 1 : 0, num_args > 1 ? &args[1] : NULL)) {
			ZVAL_BOOL(ret, Z_TYPE(tmp) == IS_TRUE);
			zval_ptr_dtor(&tmp);
			if (Z_TYPE_P(ret) == IS_TRUE) {
				zend_string *p;
				if (raidkon_fs_invoke_entity_path_str(entity, &p)) {
					raidkon_fs_invoke_invalidate_stat_cache(p);
					zend_string_release(p);
				}
			}
			zval_ptr_dtor(&entity_path);
			return 1;
		}
		(void) ctx;
		zval_ptr_dtor(&entity_path);
		return 0;
	}
	if (strcmp(func_lc, "readfile") == 0) {
		bool ok = raidkon_fs_invoke_dispatch_readfile(entity, args, num_args, ret);
		zval_ptr_dtor(&entity_path);
		return ok;
	}
	if (strcmp(func_lc, "file") == 0) {
		bool ok = raidkon_fs_invoke_file_from_entity(entity, args, num_args, ret);
		zval_ptr_dtor(&entity_path);
		return ok;
	}
	if (strcmp(func_lc, "fopen") == 0) {
		bool ok = raidkon_fs_invoke_dispatch_fopen(entity, args, num_args, ret);
		zval_ptr_dtor(&entity_path);
		return ok;
	}
	if (strcmp(func_lc, "filesize") == 0) {
		bool ok = raidkon_fs_invoke_dispatch_filesize(entity, ret);
		zval_ptr_dtor(&entity_path);
		return ok;
	}
	if (strcmp(func_lc, "filetype") == 0) {
		zval type_zv;
		if (raidkon_fs_invoke_info_method(entity, "getType", &type_zv)) {
			raidkon_fs_invoke_path_type_to_php(&type_zv, ret);
			zval_ptr_dtor(&type_zv);
			zval_ptr_dtor(&entity_path);
			return 1;
		}
		zval_ptr_dtor(&entity_path);
		return 0;
	}
	if (strcmp(func_lc, "filemtime") == 0 || strcmp(func_lc, "fileatime") == 0 || strcmp(func_lc, "filectime") == 0) {
		const char *method = strcmp(func_lc, "filemtime") == 0 ? "getModificationTime"
			: (strcmp(func_lc, "fileatime") == 0 ? "getAccessTime" : "getMetadataChangeTime");
		if (raidkon_fs_invoke_info_method(entity, method, &tmp)) {
			raidkon_fs_invoke_php_or_false(&tmp, ret);
			zval_ptr_dtor(&tmp);
			zval_ptr_dtor(&entity_path);
			return 1;
		}
		zval_ptr_dtor(&entity_path);
		return 0;
	}
	if (strcmp(func_lc, "fileperms") == 0 || strcmp(func_lc, "fileowner") == 0
		|| strcmp(func_lc, "filegroup") == 0 || strcmp(func_lc, "fileinode") == 0) {
		const char *method = strcmp(func_lc, "fileperms") == 0 ? "getPerms"
			: (strcmp(func_lc, "fileowner") == 0 ? "getOwner"
			: (strcmp(func_lc, "filegroup") == 0 ? "getGroup" : "getInode"));
		if (raidkon_fs_invoke_info_method(entity, method, &tmp)) {
			raidkon_fs_invoke_php_or_false(&tmp, ret);
			zval_ptr_dtor(&tmp);
			zval_ptr_dtor(&entity_path);
			return 1;
		}
		zval_ptr_dtor(&entity_path);
		return 0;
	}
	if (strcmp(func_lc, "readlink") == 0) {
		if (raidkon_fs_invoke_info_method(entity, "getLinkTarget", &tmp)) {
			raidkon_fs_invoke_php_or_false(&tmp, ret);
			zval_ptr_dtor(&tmp);
			zval_ptr_dtor(&entity_path);
			return 1;
		}
		zval_ptr_dtor(&entity_path);
		return 0;
	}
	if (strcmp(func_lc, "linkinfo") == 0) {
		if (raidkon_fs_invoke_info_method(entity, "getLinkInfo", &tmp)) {
			raidkon_fs_invoke_php_or_false(&tmp, ret);
			zval_ptr_dtor(&tmp);
			zval_ptr_dtor(&entity_path);
			return 1;
		}
		zval_ptr_dtor(&entity_path);
		return 0;
	}
	if (strcmp(func_lc, "mime_content_type") == 0) {
		if (raidkon_fs_invoke_info_method(entity, "getMimeContentType", &tmp)) {
			raidkon_fs_invoke_php_or_false(&tmp, ret);
			zval_ptr_dtor(&tmp);
			zval_ptr_dtor(&entity_path);
			return 1;
		}
		zval_ptr_dtor(&entity_path);
		return 0;
	}
	if (strcmp(func_lc, "md5_file") == 0) {
		zval hash_opt;
		zval hash_args[2];
		raidkon_fs_invoke_hash_option(args, num_args, &hash_opt);
		ZVAL_STRING(&hash_args[0], "md5");
		ZVAL_COPY(&hash_args[1], &hash_opt);
		if (raidkon_fs_invoke_entity_op(entity, "hash", "hash", &tmp, 2, hash_args)) {
			raidkon_fs_invoke_php_or_false(&tmp, ret);
			zval_ptr_dtor(&tmp);
		} else {
			ZVAL_FALSE(ret);
		}
		zval_ptr_dtor(&hash_args[0]);
		zval_ptr_dtor(&hash_args[1]);
		zval_ptr_dtor(&hash_opt);
		zval_ptr_dtor(&entity_path);
		return 1;
	}
	if (strcmp(func_lc, "rmdir") == 0) {
		if (raidkon_fs_invoke_entity_op(entity, "rmdir", "rmdir", &tmp, num_args > 1 ? 1 : 0, num_args > 1 ? &args[1] : NULL)) {
			raidkon_fs_invoke_php_bool_zval(&tmp, ret);
			zval_ptr_dtor(&tmp);
			if (Z_TYPE_P(ret) == IS_TRUE) {
				zend_string *p;
				if (raidkon_fs_invoke_entity_path_str(entity, &p)) {
					raidkon_fs_invoke_invalidate_stat_cache(p);
					zend_string_release(p);
				}
			}
			zval_ptr_dtor(&entity_path);
			return 1;
		}
		zval_ptr_dtor(&entity_path);
		return 0;
	}
	if (strcmp(func_lc, "chmod") == 0) {
		zval perm;
		ZVAL_LONG(&perm, num_args > 1 ? zval_get_long(&args[1]) : 0);
		if (raidkon_fs_invoke_entity_op(entity, "setChmod", "setChmod", &tmp, 1, &perm)) {
			raidkon_fs_invoke_php_bool_zval(&tmp, ret);
			zval_ptr_dtor(&tmp);
			if (Z_TYPE_P(ret) == IS_TRUE) {
				zend_string *p;
				if (raidkon_fs_invoke_entity_path_str(entity, &p)) {
					raidkon_fs_invoke_invalidate_stat_cache(p);
					zend_string_release(p);
				}
			}
		} else {
			ZVAL_FALSE(ret);
		}
		zval_ptr_dtor(&perm);
		zval_ptr_dtor(&entity_path);
		return 1;
	}
	if (strcmp(func_lc, "chown") == 0) {
		if (num_args < 2) {
			ZVAL_FALSE(ret);
		} else if (raidkon_fs_invoke_entity_op(entity, "setChown", "setChown", &tmp, 1, &args[1])) {
			raidkon_fs_invoke_php_bool_zval(&tmp, ret);
			zval_ptr_dtor(&tmp);
			if (Z_TYPE_P(ret) == IS_TRUE) {
				zend_string *p;
				if (raidkon_fs_invoke_entity_path_str(entity, &p)) {
					raidkon_fs_invoke_invalidate_stat_cache(p);
					zend_string_release(p);
				}
			}
		} else {
			ZVAL_FALSE(ret);
		}
		zval_ptr_dtor(&entity_path);
		return 1;
	}
	if (strcmp(func_lc, "chgrp") == 0) {
		if (num_args < 2) {
			ZVAL_FALSE(ret);
		} else if (raidkon_fs_invoke_entity_op(entity, "setChgrp", "setChgrp", &tmp, 1, &args[1])) {
			raidkon_fs_invoke_php_bool_zval(&tmp, ret);
			zval_ptr_dtor(&tmp);
			if (Z_TYPE_P(ret) == IS_TRUE) {
				zend_string *p;
				if (raidkon_fs_invoke_entity_path_str(entity, &p)) {
					raidkon_fs_invoke_invalidate_stat_cache(p);
					zend_string_release(p);
				}
			}
		} else {
			ZVAL_FALSE(ret);
		}
		zval_ptr_dtor(&entity_path);
		return 1;
	}
	if (strcmp(func_lc, "opendir") == 0) {
		bool ok = raidkon_fs_invoke_dispatch_opendir(entity, &entity_path, ret);
		zval_ptr_dtor(&entity_path);
		return ok;
	}
	if (strcmp(func_lc, "rename") == 0) {
		zval dest_entity;
		if (raidkon_fs_invoke_resolve_entity_at("rename", args, num_args, 1, &dest_entity)) {
			zval rename_args[2];
			uint32_t rn = 1;
			ZVAL_COPY(&rename_args[0], &dest_entity);
			if (num_args > 2) {
				ZVAL_COPY(&rename_args[1], &args[2]);
				rn = 2;
			}
			if (raidkon_fs_invoke_entity_method(entity, "renameTo", &tmp, rn, rename_args)) {
				raidkon_fs_invoke_php_bool_zval(&tmp, ret);
				zval_ptr_dtor(&tmp);
				if (Z_TYPE_P(ret) == IS_TRUE) {
					zend_string *p;
					if (raidkon_fs_invoke_entity_path_str(entity, &p)) {
						raidkon_fs_invoke_invalidate_stat_cache(p);
						zend_string_release(p);
					}
				}
			} else {
				ZVAL_FALSE(ret);
			}
			for (uint32_t i = 0; i < rn; i++) {
				zval_ptr_dtor(&rename_args[i]);
			}
			zval_ptr_dtor(&dest_entity);
		} else {
			ZVAL_FALSE(ret);
		}
		zval_ptr_dtor(&entity_path);
		return 1;
	}
	if (strcmp(func_lc, "highlight_file") == 0 || strcmp(func_lc, "show_source") == 0) {
		bool ok = raidkon_fs_invoke_dispatch_highlight_file(entity, args, num_args, ret);
		zval_ptr_dtor(&entity_path);
		return ok;
	}
	if (strcmp(func_lc, "disk_free_space") == 0 || strcmp(func_lc, "diskfreespace") == 0) {
		zval fs;
		if (raidkon_fs_invoke_entity_fs(entity, &fs)) {
			zend_call_method_with_1_params(
				Z_OBJ(fs), Z_OBJCE(fs), NULL, "diskFreeSpace", &tmp, &entity_path);
			zval_ptr_dtor(&fs);
			if (!EG(exception)) {
				raidkon_fs_invoke_php_or_false(&tmp, ret);
				zval_ptr_dtor(&tmp);
				zval_ptr_dtor(&entity_path);
				return 1;
			}
			zval_ptr_dtor(&fs);
		}
		zval_ptr_dtor(&entity_path);
		return 0;
	}
	if (strcmp(func_lc, "disk_total_space") == 0) {
		zval fs;
		if (raidkon_fs_invoke_entity_fs(entity, &fs)) {
			zend_call_method_with_1_params(
				Z_OBJ(fs), Z_OBJCE(fs), NULL, "diskTotalSpace", &tmp, &entity_path);
			zval_ptr_dtor(&fs);
			if (!EG(exception)) {
				raidkon_fs_invoke_php_or_false(&tmp, ret);
				zval_ptr_dtor(&tmp);
				zval_ptr_dtor(&entity_path);
				return 1;
			}
			zval_ptr_dtor(&fs);
		}
		zval_ptr_dtor(&entity_path);
		return 0;
	}
	if (strcmp(func_lc, "dir") == 0) {
		bool ok = raidkon_fs_invoke_dispatch_dir(&entity_path, ret);
		zval_ptr_dtor(&entity_path);
		return ok;
	}
	if (strcmp(func_lc, "chroot") == 0) {
		zval fs;
		zval chmod_arg;
		if (num_args > 1) {
			ZVAL_COPY(&chmod_arg, &args[1]);
		} else {
			ZVAL_LONG(&chmod_arg, 0);
		}
		if (raidkon_fs_invoke_entity_fs(entity, &fs)) {
			zend_call_method_with_2_params(
				Z_OBJ(fs), Z_OBJCE(fs), NULL, "setChmod", ret, &entity_path, &chmod_arg);
			zval_ptr_dtor(&fs);
		} else {
			ZVAL_FALSE(ret);
		}
		zval_ptr_dtor(&chmod_arg);
		zval_ptr_dtor(&entity_path);
		return !EG(exception);
	}
	if (strcmp(func_lc, "tempnam") == 0) {
		zval is_dir;
		zval is_writable;
		if (!raidkon_fs_invoke_entity_bool(entity, "isDir", &is_dir)
			|| !raidkon_fs_invoke_entity_bool(entity, "isWritable", &is_writable)) {
			zval_ptr_dtor(&entity_path);
			return 0;
		}
		if (Z_TYPE(is_dir) != IS_TRUE || Z_TYPE(is_writable) != IS_TRUE) {
			zval_ptr_dtor(&is_dir);
			zval_ptr_dtor(&is_writable);
			ZVAL_FALSE(ret);
			zval_ptr_dtor(&entity_path);
			return 1;
		}
		zval_ptr_dtor(&is_dir);
		zval_ptr_dtor(&is_writable);
		{
			zend_string *dir_path;
			zend_string *prefix;
			size_t prefix_len;
			int attempt;

			if (!raidkon_fs_invoke_entity_path_str(entity, &dir_path)) {
				zval_ptr_dtor(&entity_path);
				ZVAL_FALSE(ret);
				return 1;
			}
			prefix = num_args > 1 && Z_TYPE(args[1]) == IS_STRING
				? Z_STR(args[1]) : zend_string_init("tmp", 3, 0);
			prefix_len = ZSTR_LEN(prefix);
			if (prefix_len > 63) {
				prefix_len = 63;
			}

			for (attempt = 0; attempt < 100; attempt++) {
				zval random_bytes_args[1];
				zval random_bytes;
				zval bin2hex_args[1];
				zval hex;
				zend_string *candidate_path;
				zval path_obj;
				zval candidate_entity;
				zval empty;
				zval written;

				ZVAL_LONG(&random_bytes_args[0], 8);
				if (!raidkon_unified_orig_call("random_bytes", random_bytes_args, 1, &random_bytes)) {
					zval_ptr_dtor(&random_bytes_args[0]);
					break;
				}
				zval_ptr_dtor(&random_bytes_args[0]);
				ZVAL_COPY(&bin2hex_args[0], &random_bytes);
				if (!raidkon_unified_orig_call("bin2hex", bin2hex_args, 1, &hex)) {
					zval_ptr_dtor(&bin2hex_args[0]);
					zval_ptr_dtor(&random_bytes);
					break;
				}
				zval_ptr_dtor(&bin2hex_args[0]);
				zval_ptr_dtor(&random_bytes);

				candidate_path = zend_string_alloc(ZSTR_LEN(dir_path) + 1 + prefix_len + Z_STRLEN(hex) + 1, 0);
				memcpy(ZSTR_VAL(candidate_path), ZSTR_VAL(dir_path), ZSTR_LEN(dir_path));
				ZSTR_VAL(candidate_path)[ZSTR_LEN(dir_path)] = '/';
				memcpy(ZSTR_VAL(candidate_path) + ZSTR_LEN(dir_path) + 1, ZSTR_VAL(prefix), prefix_len);
				memcpy(
					ZSTR_VAL(candidate_path) + ZSTR_LEN(dir_path) + 1 + prefix_len,
					Z_STRVAL(hex),
					Z_STRLEN(hex)
				);
				ZSTR_LEN(candidate_path) = ZSTR_LEN(dir_path) + 1 + prefix_len + Z_STRLEN(hex);
				ZSTR_VAL(candidate_path)[ZSTR_LEN(candidate_path)] = '\0';
				zval_ptr_dtor(&hex);

				if (!raidkon_fs_invoke_path_of_zstr(candidate_path, &path_obj)) {
					zend_string_release(candidate_path);
					break;
				}
				zend_string_release(candidate_path);

				object_init_ex(&candidate_entity, raidkon_fs_entity_ce);
				zend_call_method_with_1_params(
					Z_OBJ(candidate_entity), raidkon_fs_entity_ce, NULL, "__construct", NULL, &path_obj);
				zval_ptr_dtor(&path_obj);
				if (EG(exception)) {
					zval_ptr_dtor(&candidate_entity);
					break;
				}

				if (raidkon_fs_invoke_entity_bool(&candidate_entity, "exists", &tmp) && Z_TYPE(tmp) == IS_TRUE) {
					zval_ptr_dtor(&tmp);
					zval_ptr_dtor(&candidate_entity);
					continue;
				}
				zval_ptr_dtor(&tmp);

				ZVAL_EMPTY_STRING(&empty);
				if (raidkon_fs_invoke_entity_op(&candidate_entity, "putContent", "putContent", &written, 1, &empty)) {
					if (Z_TYPE(written) != IS_NULL && Z_TYPE(written) != IS_FALSE) {
						zend_string *cp;
						if (raidkon_fs_invoke_entity_path_str(&candidate_entity, &cp)) {
							ZVAL_STR(ret, cp);
							zend_string_release(cp);
						} else {
							ZVAL_FALSE(ret);
						}
					} else {
						ZVAL_FALSE(ret);
					}
					zval_ptr_dtor(&written);
				} else {
					ZVAL_FALSE(ret);
				}
				zval_ptr_dtor(&candidate_entity);
				if (num_args <= 1 || Z_TYPE(args[1]) != IS_STRING) {
					zend_string_release(prefix);
				}
				zend_string_release(dir_path);
				zval_ptr_dtor(&entity_path);
				return 1;
			}

			if (num_args <= 1 || Z_TYPE(args[1]) != IS_STRING) {
				zend_string_release(prefix);
			}
			zend_string_release(dir_path);
			ZVAL_FALSE(ret);
		}
		zval_ptr_dtor(&entity_path);
		return 1;
	}

	zval_ptr_dtor(&entity_path);
	(void) path_obj;
	return 0;
}

static bool raidkon_fs_invoke_dispatch_start(
	zval *path_obj,
	const char *func_lc,
	zval *args,
	uint32_t num_args,
	zval *ret
)
{
	zval entity;

	ZVAL_UNDEF(&entity);

	if (strcmp(func_lc, "pathinfo") == 0) {
		return raidkon_fs_invoke_dispatch_pathinfo(path_obj, args, num_args, ret);
	}

	raidkon_fs_invoke_ensure_spl_ce();
	if (!raidkon_fs_entity_ce || Z_TYPE_P(path_obj) != IS_OBJECT) {
		return 0;
	}

	zend_call_method_with_0_params(Z_OBJ_P(path_obj), Z_OBJCE_P(path_obj), NULL, "entity", &entity);
	if (EG(exception) || Z_TYPE(entity) != IS_OBJECT) {
		if (Z_TYPE(entity) != IS_UNDEF) {
			zval_ptr_dtor(&entity);
		}
		return 0;
	}

	if (raidkon_fs_invoke_without_existing_info(func_lc, args, num_args)) {
		zval entity_path;
		bool invalidate = 0;

		if (!zend_call_method_with_0_params(Z_OBJ(entity), Z_OBJCE(entity), NULL, "getPath", &entity_path)
			|| EG(exception)) {
			zval_ptr_dtor(&entity);
			return 0;
		}

		if (strcmp(func_lc, "file_put_contents") == 0) {
			zval write_opt;
			zval data_zv;
			zval payload;
			zval written;
			zval put_args[2];

			if (num_args < 2) {
				ZVAL_EMPTY_STRING(&data_zv);
			} else {
				ZVAL_COPY(&data_zv, &args[1]);
			}
			raidkon_fs_invoke_file_put_contents_payload(&data_zv, &payload);
			zval_ptr_dtor(&data_zv);
			raidkon_fs_invoke_write_option(args, num_args, &write_opt);
			ZVAL_COPY(&put_args[0], &payload);
			ZVAL_COPY(&put_args[1], &write_opt);
			if (raidkon_fs_invoke_entity_op(&entity, "putContent", "putContent", &written, 2, put_args)) {
				if (Z_TYPE(written) != IS_NULL && Z_TYPE(written) != IS_FALSE) {
					zend_string *p;
					if (raidkon_fs_invoke_entity_path_str(&entity, &p)) {
						raidkon_fs_invoke_invalidate_stat_cache(p);
						zend_string_release(p);
					}
				}
				ZVAL_COPY_VALUE(ret, &written);
			} else {
				ZVAL_FALSE(ret);
			}
			zval_ptr_dtor(&put_args[0]);
			zval_ptr_dtor(&put_args[1]);
			zval_ptr_dtor(&payload);
			zval_ptr_dtor(&write_opt);
			zval_ptr_dtor(&entity_path);
			zval_ptr_dtor(&entity);
			return 1;
		}
		if (strcmp(func_lc, "mkdir") == 0) {
			zval dir_opt;
			zval tmp_mk;
			raidkon_fs_invoke_dir_option_from_args(args, num_args, &dir_opt);
			if (raidkon_fs_invoke_entity_op(&entity, "mkdir", "mkdir", &tmp_mk, 1, &dir_opt)) {
				raidkon_fs_invoke_php_bool_zval(&tmp_mk, ret);
				invalidate = Z_TYPE_P(ret) == IS_TRUE;
				zval_ptr_dtor(&tmp_mk);
			} else {
				ZVAL_FALSE(ret);
			}
			zval_ptr_dtor(&dir_opt);
		} else if (strcmp(func_lc, "symlink") == 0) {
			zval target;
			zval tmp_sy;
			ZVAL_STRING(
				&target,
				num_args > 0 && Z_TYPE(args[0]) == IS_STRING ? Z_STRVAL(args[0]) : "");
			if (raidkon_fs_invoke_entity_op(&entity, "symlinkTo", "symlinkTo", &tmp_sy, 1, &target)) {
				raidkon_fs_invoke_php_bool_zval(&tmp_sy, ret);
				invalidate = Z_TYPE_P(ret) == IS_TRUE;
				zval_ptr_dtor(&tmp_sy);
			} else {
				ZVAL_FALSE(ret);
			}
			zval_ptr_dtor(&target);
		} else if (strcmp(func_lc, "touch") == 0) {
			bool ok = raidkon_fs_invoke_dispatch_touch(&entity, &entity_path, args, num_args, ret);
			zval_ptr_dtor(&entity_path);
			zval_ptr_dtor(&entity);
			return ok;
		} else if (strcmp(func_lc, "link") == 0) {
			zval target_entity;
			zval tmp_lk;
			if (raidkon_fs_invoke_resolve_entity_at("link", args, num_args, 0, &target_entity)) {
				zval link_args[2];
				uint32_t ln = 1;
				ZVAL_COPY(&link_args[0], &target_entity);
				if (num_args > 2) {
					ZVAL_COPY(&link_args[1], &args[2]);
					ln = 2;
				}
				if (raidkon_fs_invoke_entity_method(&target_entity, "linkTo", &tmp_lk, ln, link_args)) {
					raidkon_fs_invoke_php_bool_zval(&tmp_lk, ret);
					invalidate = Z_TYPE_P(ret) == IS_TRUE;
					zval_ptr_dtor(&tmp_lk);
				} else {
					ZVAL_FALSE(ret);
				}
				for (uint32_t i = 0; i < ln; i++) {
					zval_ptr_dtor(&link_args[i]);
				}
				zval_ptr_dtor(&target_entity);
			} else {
				ZVAL_FALSE(ret);
			}
		} else if (strcmp(func_lc, "fopen") == 0) {
			bool ok = raidkon_fs_invoke_dispatch_fopen(&entity, args, num_args, ret);
			zval_ptr_dtor(&entity_path);
			zval_ptr_dtor(&entity);
			return ok;
		} else {
			zval_ptr_dtor(&entity_path);
			zval_ptr_dtor(&entity);
			return 0;
		}

		if (invalidate) {
			zend_string *p;
			if (raidkon_fs_invoke_entity_path_str(&entity, &p)) {
				raidkon_fs_invoke_invalidate_stat_cache(p);
				zend_string_release(p);
			}
		}
		zval_ptr_dtor(&entity_path);
		zval_ptr_dtor(&entity);
		return 1;
	}

	if (raidkon_fs_invoke_dispatch_start_existing(func_lc, &entity, path_obj, args, num_args, ret)) {
		zval_ptr_dtor(&entity);
		return 1;
	}

	zval_ptr_dtor(&entity);
	return 0;
}

static bool raidkon_fs_invoke_get_source_path(const char *func_lc, zval *args, uint32_t num_args, zend_string **out)
{
	const raidkon_fs_invoke_meta_row *meta;

	if (strcmp(func_lc, "symlink") == 0 || strcmp(func_lc, "link") == 0) {
		if (num_args < 2 || Z_TYPE(args[1]) != IS_STRING || Z_STRLEN(args[1]) == 0) {
			return 0;
		}
		*out = zend_string_copy(Z_STR(args[1]));
		return 1;
	}
	if (strcmp(func_lc, "getcwd") == 0 || strcmp(func_lc, "readdir") == 0
		|| strcmp(func_lc, "closedir") == 0 || strcmp(func_lc, "rewinddir") == 0) {
		return 0;
	}

	meta = raidkon_fs_invoke_meta_get(func_lc);
	if (!meta || meta->num_slots == 0) {
		return 0;
	}

	for (uint8_t s = 0; s < meta->num_slots; s++) {
		int8_t slot = meta->path_slots[s];
		if (slot < 0 || (uint32_t) slot >= num_args) {
			continue;
		}
		if (meta->slot_kinds[s] != RAIDKON_INVOKE_KIND_PATH) {
			continue;
		}
		if (Z_TYPE(args[slot]) != IS_STRING || Z_STRLEN(args[slot]) == 0) {
			return 0;
		}
		*out = zend_string_copy(Z_STR(args[slot]));
		return 1;
	}

	return 0;
}

static bool raidkon_fs_invoke_native_cwd(const char *func_lc, zval *args, uint32_t num_args, zval *normalized, zval *ret)
{
	if (strcmp(func_lc, "getcwd") == 0) {
		zend_string *cwd_zs = raidkon_fs_invoke_process_cwd();
		zval cwd;

		if (!cwd_zs) {
			ZVAL_FALSE(ret);
			return 1;
		}
		ZVAL_STR(&cwd, cwd_zs);
		if (raidkon_fs_alias_registry_ce) {
			zval resolve_arg;
			ZVAL_COPY(&resolve_arg, &cwd);
			if (raidkon_spl_fs_call_static_method(raidkon_fs_alias_registry_ce, "resolve", &resolve_arg, 1, ret) == SUCCESS) {
				zval_ptr_dtor(&resolve_arg);
				zval_ptr_dtor(&cwd);
				return 1;
			}
			zval_ptr_dtor(&resolve_arg);
		}
		ZVAL_COPY_VALUE(ret, &cwd);
		return 1;
	}

	{
		zval call_args[1];
		if (num_args > 0 && Z_TYPE(normalized[0]) == IS_STRING) {
			if (raidkon_fs_alias_registry_ce) {
				zval resolved;
				ZVAL_COPY(&call_args[0], &normalized[0]);
				if (raidkon_spl_fs_call_static_method(raidkon_fs_alias_registry_ce, "resolve", call_args, 1, &resolved) == SUCCESS) {
					ZVAL_COPY_VALUE(&call_args[0], &resolved);
				} else {
					zval_ptr_dtor(&call_args[0]);
				}
			} else {
				ZVAL_COPY(&call_args[0], &normalized[0]);
			}
		} else if (num_args > 0) {
			ZVAL_COPY(&call_args[0], &args[0]);
		} else {
			ZVAL_NULL(&call_args[0]);
		}
		raidkon_fs_invoke_php_internal("chdir", call_args, 1, ret);
		zval_ptr_dtor(&call_args[0]);
		return 1;
	}
}

static bool raidkon_fs_invoke_handler_copy(zval *args, uint32_t num_args, zval *ret)
{
	zval content;
	zval read_args[1];
	zval write_args[3];
	zval fgc_fn, fpc_fn;
	uint32_t write_n = num_args > 2 ? 3 : 2;

	if (num_args < 2 || Z_TYPE(args[0]) != IS_STRING || Z_TYPE(args[1]) != IS_STRING) {
		ZVAL_FALSE(ret);
		return 1;
	}

	ZVAL_STRING(&fgc_fn, "file_get_contents");
	ZVAL_COPY(&read_args[0], &args[0]);
	if (call_user_function(CG(function_table), NULL, &fgc_fn, &content, 1, read_args) != SUCCESS
		|| EG(exception)) {
		zval_ptr_dtor(&fgc_fn);
		zval_ptr_dtor(&read_args[0]);
		if (Z_TYPE(content) != IS_UNDEF) {
			zval_ptr_dtor(&content);
		}
		return raidkon_fs_invoke_php_internal("copy", args, num_args, ret);
	}
	zval_ptr_dtor(&fgc_fn);
	zval_ptr_dtor(&read_args[0]);

	if (Z_TYPE(content) == IS_FALSE) {
		zval_ptr_dtor(&content);
		ZVAL_FALSE(ret);
		return 1;
	}

	ZVAL_STRING(&fpc_fn, "file_put_contents");
	ZVAL_COPY(&write_args[0], &args[1]);
	ZVAL_COPY(&write_args[1], &content);
	if (write_n > 2) {
		ZVAL_COPY(&write_args[2], &args[2]);
	}
	if (call_user_function(CG(function_table), NULL, &fpc_fn, ret, write_n, write_args) != SUCCESS
		|| EG(exception)) {
		zval_ptr_dtor(&fpc_fn);
		zval_ptr_dtor(&content);
		zval_ptr_dtor(&write_args[0]);
		zval_ptr_dtor(&write_args[1]);
		if (write_n > 2) {
			zval_ptr_dtor(&write_args[2]);
		}
		ZVAL_FALSE(ret);
		return 1;
	}
	zval_ptr_dtor(&fpc_fn);

	if (Z_TYPE_P(ret) == IS_LONG) {
		ZVAL_BOOL(ret, Z_LVAL_P(ret) >= 0);
	} else if (Z_TYPE_P(ret) != IS_TRUE) {
		ZVAL_BOOL(ret, Z_TYPE_P(ret) != IS_FALSE && Z_TYPE_P(ret) != IS_NULL);
	}

	zval_ptr_dtor(&content);
	zval_ptr_dtor(&write_args[0]);
	zval_ptr_dtor(&write_args[1]);
	if (write_n > 2) {
		zval_ptr_dtor(&write_args[2]);
	}
	return 1;
}

static bool raidkon_fs_invoke_dispatch_internal(const char *func_lc, zval *args, uint32_t num_args, zval *ret)
{
	const raidkon_fs_invoke_meta_row *meta;
	zend_string *source_path = NULL;
	zend_string *cwd_zs = NULL;
	zval normalized[32];
	zval path_obj;
	int path_slot = 0;

	if (strcmp(func_lc, "dirname") == 0 || strcmp(func_lc, "basename") == 0) {
		return raidkon_fs_invoke_php_internal(func_lc, args, num_args, ret);
	}
	if (strcmp(func_lc, "copy") == 0) {
		return raidkon_fs_invoke_handler_copy(args, num_args, ret);
	}
	if (strcmp(func_lc, "glob") == 0) {
		return raidkon_fs_invoke_handler_glob(args, num_args, ret);
	}

	meta = raidkon_fs_invoke_meta_get(func_lc);
	if (!meta) {
		return 0;
	}

	if (raidkon_fs_invoke_name_in_list(func_lc, raidkon_fs_invoke_native_cwd_names)) {
		if (raidkon_fs_invoke_args_need_cwd(args, num_args, meta)) {
			cwd_zs = raidkon_fs_invoke_process_cwd();
		}
		raidkon_fs_invoke_normalize_args(args, num_args, cwd_zs, meta, normalized);
		if (cwd_zs) {
			zend_string_release(cwd_zs);
		}
		return raidkon_fs_invoke_native_cwd(func_lc, args, num_args, normalized, ret);
	}

	if (!raidkon_fs_invoke_get_source_path(func_lc, args, num_args, &source_path)) {
		if ((strcmp(func_lc, "readdir") == 0 || strcmp(func_lc, "closedir") == 0
				|| strcmp(func_lc, "rewinddir") == 0)
			&& num_args > 0 && Z_TYPE(args[0]) == IS_RESOURCE) {
			return raidkon_fs_invoke_php_internal(func_lc, args, num_args, ret);
		}
		if (strcmp(func_lc, "fopen") == 0) {
			return raidkon_fs_invoke_php_internal(func_lc, args, num_args, ret);
		}
		raidkon_fs_invoke_set_fallback(func_lc, ret);
		return 1;
	}

	if (raidkon_fs_invoke_args_use_stream_wrapper(func_lc, args, num_args)) {
		bool ok = raidkon_fs_invoke_php_internal(func_lc, args, num_args, ret);
		zend_string_release(source_path);
		return ok;
	}

	if (raidkon_fs_invoke_args_need_cwd(args, num_args, meta)) {
		cwd_zs = raidkon_fs_invoke_process_cwd();
	}
	raidkon_fs_invoke_normalize_args(args, num_args, cwd_zs, meta, normalized);
	if (cwd_zs) {
		zend_string_release(cwd_zs);
	}

	if (strcmp(func_lc, "symlink") == 0 || strcmp(func_lc, "link") == 0) {
		path_slot = 1;
	}

	if (Z_TYPE(normalized[path_slot]) != IS_STRING || Z_STRLEN(normalized[path_slot]) == 0) {
		zend_string_release(source_path);
		raidkon_fs_invoke_dtor_args(normalized, num_args);
		raidkon_fs_invoke_set_fallback(func_lc, ret);
		return 1;
	}

	if (!raidkon_fs_invoke_path_to_path_obj(Z_STR(normalized[path_slot]), &path_obj)) {
		zend_string_release(source_path);
		raidkon_fs_invoke_dtor_args(normalized, num_args);
		raidkon_fs_invoke_set_fallback(func_lc, ret);
		return 1;
	}
	zend_string_release(source_path);
	raidkon_fs_invoke_dtor_args(normalized, num_args);

	if (raidkon_fs_invoke_dispatch_start(&path_obj, func_lc, args, num_args, ret)) {
		zval_ptr_dtor(&path_obj);
		return 1;
	}
	zval_ptr_dtor(&path_obj);

	if (raidkon_spl_fs_rule_is_muted_fs()) {
		raidkon_fs_invoke_set_fallback(func_lc, ret);
		return 1;
	}

	return 0;
}

bool raidkon_fs_invoke_meta_dispatch_c(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value,
	bool falsy_path_returns_false
)
{
	char func_lc[64];
	zval packed[32];

	if (!internal || !return_value || num_args > 32) {
		return 0;
	}

	if (raidkon_unified_file_spl_is_bootstrapping()) {
		return 0;
	}

	raidkon_fs_invoke_ensure_spl_ce();

	raidkon_fs_invoke_lower_name(func_lc, sizeof(func_lc), internal);

	if (falsy_path_returns_false && num_args > 0
		&& (Z_TYPE(args[0]) == IS_FALSE || Z_TYPE(args[0]) == IS_NULL)) {
		ZVAL_FALSE(return_value);
		return 1;
	}

	raidkon_fs_invoke_materialize_args(args, num_args, packed);

	if (raidkon_fs_invoke_dispatch_internal(func_lc, packed, num_args, return_value)) {
		raidkon_fs_invoke_dtor_args(packed, num_args);
		return 1;
	}

	raidkon_fs_invoke_dtor_args(packed, num_args);
	return 0;
}

bool raidkon_fs_invoke_native_pipeline(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	char func_lc[64];

	if (!internal || !return_value || num_args > 32) {
		return 0;
	}

	raidkon_fs_invoke_lower_name(func_lc, sizeof(func_lc), internal);

	ZVAL_UNDEF(return_value);
	if (!raidkon_unified_orig_call(func_lc, args, num_args, return_value)) {
		if (Z_TYPE_P(return_value) != IS_UNDEF) {
			zval_ptr_dtor(return_value);
		}
		return 0;
	}

	if (EG(exception)) {
		zval_ptr_dtor(return_value);
		return 0;
	}

	return 1;
}

