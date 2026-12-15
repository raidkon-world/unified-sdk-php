/*
 * InvokeMeta::handlerGlob — C port of polyfill/fs/invoke.inc glob branch.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_operators.h"
#include "ext/standard/file.h"
#include "ext/standard/php_string.h"
#include <fnmatch.h>
#include <string.h>

#define RAIDKON_GLOB_MARK 2
#define RAIDKON_GLOB_NOSORT 4
#define RAIDKON_GLOB_NOCHECK 16
#define RAIDKON_GLOB_NOESCAPE 64
#define RAIDKON_GLOB_BRACE 1024
#define RAIDKON_GLOB_ONLYDIR 8192
#include "../raidkon_php_compat.h"
#include "orig_handlers.h"
#include "api.h"
#include "../spl/fs/fs.h"
#include "../spl/fs/common.h"

static bool raidkon_fs_invoke_handler_glob_dispatch(const char *pattern, zend_long flags, zval *ret);

static int raidkon_fs_invoke_glob_zval_compare(Bucket *a, Bucket *b)
{
	if (Z_TYPE(a->val) != IS_STRING || Z_TYPE(b->val) != IS_STRING) {
		return 0;
	}

	return strcmp(Z_STRVAL(a->val), Z_STRVAL(b->val));
}

static void raidkon_fs_invoke_glob_assign_ret(zval *ret, zval *src)
{
	zval_ptr_dtor(ret);
	ZVAL_COPY(ret, src);
	zval_ptr_dtor(src);
}

static void raidkon_fs_invoke_glob_init_ret_array(zval *ret)
{
	zval_ptr_dtor(ret);
	array_init(ret);
}

static void raidkon_fs_invoke_glob_merge_arrays(zval *dst, zval *src)
{
	zval *path_zv;

	if (Z_TYPE_P(dst) != IS_ARRAY || Z_TYPE_P(src) != IS_ARRAY) {
		return;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(src), path_zv) {
		if (Z_TYPE_P(path_zv) != IS_STRING) {
			continue;
		}
		add_next_index_str(dst, zend_string_copy(Z_STR_P(path_zv)));
	} ZEND_HASH_FOREACH_END();
}

static void raidkon_fs_invoke_glob_brace_expand_one_level(const char *pattern, zval *out_patterns)
{
	const char *open;
	const char *close;
	const char *alt_end;
	const char *comma;

	array_init(out_patterns);
	open = strchr(pattern, '{');
	if (!open) {
		add_next_index_str(out_patterns, zend_string_init(pattern, strlen(pattern), 0));
		return;
	}

	close = strchr(open + 1, '}');
	if (!close) {
		add_next_index_str(out_patterns, zend_string_init(pattern, strlen(pattern), 0));
		return;
	}

	alt_end = open + 1;
	while (alt_end < close) {
		size_t prefix_len = (size_t) (open - pattern);
		size_t alt_part_len;
		size_t suffix_len = strlen(close + 1);
		zend_string *expanded;

		comma = memchr(alt_end, ',', (size_t) (close - alt_end));
		if (!comma) {
			comma = close;
		}
		alt_part_len = (size_t) (comma - alt_end);

		expanded = zend_string_alloc(prefix_len + alt_part_len + suffix_len, 0);
		if (prefix_len > 0) {
			memcpy(ZSTR_VAL(expanded), pattern, prefix_len);
		}
		if (alt_part_len > 0) {
			memcpy(ZSTR_VAL(expanded) + prefix_len, alt_end, alt_part_len);
		}
		if (suffix_len > 0) {
			memcpy(ZSTR_VAL(expanded) + prefix_len + alt_part_len, close + 1, suffix_len);
		}
		ZSTR_VAL(expanded)[prefix_len + alt_part_len + suffix_len] = '\0';
		add_next_index_str(out_patterns, expanded);

		if (comma < close) {
			alt_end = comma + 1;
		} else {
			break;
		}
	}
}

static void raidkon_fs_invoke_glob_finalize(zval *ret, zend_long flags)
{
	HashTable *seen;
	zend_array *out;

	if (Z_TYPE_P(ret) != IS_ARRAY) {
		return;
	}

#ifdef GLOB_MARK
	if ((flags & RAIDKON_GLOB_MARK) != 0) {
		raidkon_fs_invoke_glob_mark_dirs_native(ret);
	}
#endif

#ifndef GLOB_NOSORT
	zend_hash_sort(Z_ARRVAL_P(ret), raidkon_fs_invoke_glob_zval_compare, false);
#else
	if ((flags & RAIDKON_GLOB_NOSORT) == 0) {
		zend_hash_sort(Z_ARRVAL_P(ret), raidkon_fs_invoke_glob_zval_compare, false);
	}
#endif

	seen = zend_new_array(zend_hash_num_elements(Z_ARRVAL_P(ret)));
	out = zend_new_array(zend_hash_num_elements(Z_ARRVAL_P(ret)));

	{
		zval *path_zv;
		zval path_copy;

		ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(ret), path_zv) {
			if (Z_TYPE_P(path_zv) != IS_STRING) {
				continue;
			}
			if (zend_hash_exists(seen, Z_STR_P(path_zv))) {
				continue;
			}
			zend_hash_add_empty_element(seen, zend_string_copy(Z_STR_P(path_zv)));
			ZVAL_STR_COPY(&path_copy, Z_STR_P(path_zv));
			zend_hash_next_index_insert(out, &path_copy);
		} ZEND_HASH_FOREACH_END();
	}

	zend_array_destroy(seen);
	zval_ptr_dtor(ret);
	ZVAL_ARR(ret, out);
}

static bool raidkon_fs_invoke_glob_path_under_mount(zend_string *absolute_path)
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

static size_t raidkon_fs_invoke_glob_first_meta_pos(const char *pattern, zend_long flags)
{
	bool expand_braces = 0;

#ifdef GLOB_BRACE
	expand_braces = (flags & RAIDKON_GLOB_BRACE) != 0;
#endif

	for (const char *p = pattern; *p != '\0'; p++) {
		if (*p == '*' || *p == '?' || *p == '[') {
			return (size_t) (p - pattern);
		}
		if (expand_braces && *p == '{') {
			return (size_t) (p - pattern);
		}
	}

	return (size_t) -1;
}

static bool raidkon_fs_invoke_glob_pattern_has_meta(const char *pattern, zend_long flags)
{
	return raidkon_fs_invoke_glob_first_meta_pos(pattern, flags) != (size_t) -1;
}

static bool raidkon_fs_invoke_glob_uses_bracket_walk(const char *pattern)
{
	return strchr(pattern, '[') != NULL && strchr(pattern, '/') != NULL;
}

static zend_string *raidkon_fs_invoke_glob_process_cwd(void)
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

static zend_string *raidkon_fs_invoke_glob_relative_to_cwd(zend_string *absolute, zend_string *cwd)
{
	size_t cwd_len = ZSTR_LEN(cwd);

	while (cwd_len > 0 && ZSTR_VAL(cwd)[cwd_len - 1] == '/') {
		cwd_len--;
	}
	if (cwd_len == 0) {
		return zend_string_copy(absolute);
	}
	if (ZSTR_LEN(absolute) >= cwd_len
		&& strncmp(ZSTR_VAL(absolute), ZSTR_VAL(cwd), cwd_len) == 0
		&& (ZSTR_LEN(absolute) == cwd_len || ZSTR_VAL(absolute)[cwd_len] == '/')) {
		size_t off = cwd_len;
		if (off < ZSTR_LEN(absolute) && ZSTR_VAL(absolute)[off] == '/') {
			off++;
		}
		return zend_string_init(ZSTR_VAL(absolute) + off, ZSTR_LEN(absolute) - off, 0);
	}

	return zend_string_copy(absolute);
}

static zend_string *raidkon_fs_invoke_glob_pattern_dir_part(const char *pattern, zend_long flags)
{
	size_t meta_pos = raidkon_fs_invoke_glob_first_meta_pos(pattern, flags);

	if (meta_pos != (size_t) -1) {
		size_t prefix_len = meta_pos;
		while (prefix_len > 0 && pattern[prefix_len - 1] != '/') {
			prefix_len--;
		}
		if (prefix_len == 0) {
			return zend_string_init("", 0, 0);
		}
		{
			zend_string *dir = zend_string_init(pattern, prefix_len - 1, 0);
			while (ZSTR_LEN(dir) > 0 && ZSTR_VAL(dir)[ZSTR_LEN(dir) - 1] == '/') {
				ZSTR_LEN(dir)--;
				ZSTR_VAL(dir)[ZSTR_LEN(dir)] = '\0';
			}
			return dir;
		}
	}

	{
		size_t len = strlen(pattern);
		if (len > 0 && pattern[len - 1] == '/') {
			zend_string *dir = zend_string_init(pattern, len, 0);
			while (ZSTR_LEN(dir) > 0 && ZSTR_VAL(dir)[ZSTR_LEN(dir) - 1] == '/') {
				ZSTR_LEN(dir)--;
				ZSTR_VAL(dir)[ZSTR_LEN(dir)] = '\0';
			}
			return dir;
		}
	}

	{
		zend_string *dir = zend_string_init(pattern, strlen(pattern), 0);
		ZSTR_LEN(dir) = php_dirname(ZSTR_VAL(dir), ZSTR_LEN(dir));
		if (ZSTR_LEN(dir) == 0 || strcmp(ZSTR_VAL(dir), ".") == 0 || strcmp(ZSTR_VAL(dir), "\\") == 0) {
			zend_string_release(dir);
			return zend_string_init("", 0, 0);
		}
		return dir;
	}
}

static bool raidkon_fs_invoke_glob_pattern_uses_native(const char *pattern, zend_long flags)
{
	zend_string *dir_part;
	zval abs_args[1];
	zval abs_ret;
	bool native;

	dir_part = raidkon_fs_invoke_glob_pattern_dir_part(pattern, flags);
	if (ZSTR_LEN(dir_part) == 0 || ZSTR_VAL(dir_part)[0] != '/') {
		zend_string_release(dir_part);
		return 0;
	}

	ZVAL_STR(&abs_args[0], dir_part);
	if (raidkon_fs_path_ce
		&& raidkon_spl_fs_call_static_method(raidkon_fs_path_ce, "absolute", abs_args, 1, &abs_ret) == SUCCESS
		&& Z_TYPE(abs_ret) == IS_STRING) {
		zval norm_args[1];
		zval norm_ret;

		ZVAL_COPY(&norm_args[0], &abs_ret);
		if (raidkon_fs_path_ce
			&& raidkon_spl_fs_call_static_method(raidkon_fs_path_ce, "normalize", norm_args, 1, &norm_ret) == SUCCESS
			&& Z_TYPE(norm_ret) == IS_STRING) {
			native = !raidkon_fs_invoke_glob_path_under_mount(Z_STR(norm_ret));
			zval_ptr_dtor(&norm_ret);
		} else {
			native = !raidkon_fs_invoke_glob_path_under_mount(Z_STR(abs_ret));
		}
		zval_ptr_dtor(&norm_args[0]);
		zval_ptr_dtor(&abs_ret);
		zval_ptr_dtor(&abs_args[0]);
		return native;
	}
	zval_ptr_dtor(&abs_args[0]);

	return 0;
}

static bool raidkon_fs_invoke_glob_pattern_dir_missing(const char *pattern, zend_long flags)
{
	zend_string *dir_part;
	zval abs_args[1];
	zval abs_ret;
	bool missing = 0;

	if (raidkon_fs_invoke_glob_pattern_uses_native(pattern, flags)) {
		return 0;
	}

	dir_part = raidkon_fs_invoke_glob_pattern_dir_part(pattern, flags);
	if (ZSTR_LEN(dir_part) == 0) {
		zend_string_release(dir_part);
		return 0;
	}

	ZVAL_STR(&abs_args[0], dir_part);
	if (raidkon_fs_path_ce
		&& raidkon_spl_fs_call_static_method(raidkon_fs_path_ce, "absolute", abs_args, 1, &abs_ret) == SUCCESS
		&& !EG(exception)
		&& Z_TYPE(abs_ret) == IS_STRING) {
		if (!raidkon_fs_path_is_dir(Z_STRVAL(abs_ret))) {
			missing = 1;
		}
		if (EG(exception)) {
			zend_clear_exception();
			missing = 1;
		}
		zval_ptr_dtor(&abs_ret);
	} else {
		if (EG(exception)) {
			zend_clear_exception();
		}
		missing = 1;
	}
	zval_ptr_dtor(&abs_args[0]);

	return missing;
}

static int raidkon_fs_invoke_glob_fnm_flags(zend_long flags)
{
	int fnm_flags = 0;

#ifdef FNM_PATHNAME
	fnm_flags |= FNM_PATHNAME;
#endif
#ifdef GLOB_NOESCAPE
	if ((flags & GLOB_NOESCAPE) != 0) {
#ifdef FNM_NOESCAPE
		fnm_flags |= FNM_NOESCAPE;
#endif
	}
#endif

	return fnm_flags;
}

static void raidkon_fs_invoke_glob_add_path(zval *paths, zend_string *path, bool mark_dirs, bool is_dir)
{
	if (mark_dirs && is_dir) {
		zend_string *marked = zend_string_alloc(ZSTR_LEN(path) + 1, 0);
		memcpy(ZSTR_VAL(marked), ZSTR_VAL(path), ZSTR_LEN(path));
		if (ZSTR_LEN(marked) == 0 || ZSTR_VAL(marked)[ZSTR_LEN(marked) - 1] != '/') {
			ZSTR_VAL(marked)[ZSTR_LEN(marked)] = '/';
			ZSTR_LEN(marked)++;
			ZSTR_VAL(marked)[ZSTR_LEN(marked)] = '\0';
		}
		add_next_index_str(paths, marked);
	} else {
		add_next_index_str(paths, zend_string_copy(path));
	}
}

static bool raidkon_fs_invoke_glob_bracket_walk(const char *pattern, zend_long flags, zval *ret)
{
	zend_string *dir_part;
	zval abs_args[1];
	zval abs_ret;
	zend_string *root;
	raidkon_fs_path_t *path_handle;
	raidkon_fs_tree_iter_t *iter;
	int fnm_flags;
	bool only_dir;
	bool mark_dirs;

	dir_part = raidkon_fs_invoke_glob_pattern_dir_part(pattern, flags);
	if (ZSTR_LEN(dir_part) == 0) {
		zend_string *cwd_for_root = raidkon_fs_invoke_glob_process_cwd();

		if (!cwd_for_root) {
			zend_string_release(dir_part);
			raidkon_fs_invoke_glob_init_ret_array(ret);
			return 1;
		}
		zend_string_release(dir_part);
		dir_part = cwd_for_root;
	}

	ZVAL_STR(&abs_args[0], dir_part);
	if (!raidkon_fs_path_ce
		|| raidkon_spl_fs_call_static_method(raidkon_fs_path_ce, "absolute", abs_args, 1, &abs_ret) != SUCCESS
		|| EG(exception)
		|| Z_TYPE(abs_ret) != IS_STRING) {
		if (EG(exception)) {
			zend_clear_exception();
		}
		zval_ptr_dtor(&abs_args[0]);
		if (!Z_ISUNDEF(abs_ret)) {
			zval_ptr_dtor(&abs_ret);
		}
		raidkon_fs_invoke_glob_init_ret_array(ret);
		return 1;
	}
	zval_ptr_dtor(&abs_args[0]);

	{
		zval norm_args[1];
		zval norm_ret;

		ZVAL_COPY(&norm_args[0], &abs_ret);
		if (raidkon_fs_path_ce
			&& raidkon_spl_fs_call_static_method(raidkon_fs_path_ce, "normalize", norm_args, 1, &norm_ret) == SUCCESS
			&& !EG(exception)
			&& Z_TYPE(norm_ret) == IS_STRING) {
			root = zend_string_copy(Z_STR(norm_ret));
			zval_ptr_dtor(&norm_ret);
		} else {
			if (EG(exception)) {
				zend_clear_exception();
			}
			if (!Z_ISUNDEF(norm_ret)) {
				zval_ptr_dtor(&norm_ret);
			}
			root = zend_string_copy(Z_STR(abs_ret));
		}
		zval_ptr_dtor(&norm_args[0]);
		zval_ptr_dtor(&abs_ret);
	}

	if (!raidkon_fs_invoke_glob_path_under_mount(root)) {
		zend_string_release(root);
		raidkon_fs_invoke_glob_init_ret_array(ret);
		return 1;
	}

	if (!raidkon_fs_path_is_dir(ZSTR_VAL(root))) {
		zend_string_release(root);
		raidkon_fs_invoke_glob_init_ret_array(ret);
		return 1;
	}

	path_handle = raidkon_fs_path_new(root);
	zend_string_release(root);
	if (!path_handle) {
		return 0;
	}

	/* Рекурсивный обход нужен только тогда, когда мета-символы могут
	 * пересекать границу каталогов: то есть когда в остатке паттерна после
	 * каталога-основы есть ещё один «/». При FNM_PATHNAME (он включён в
	 * raidkon_fs_invoke_glob_fnm_flags) звёздочка границу каталога не
	 * переходит, поэтому «/dir/*» — это ровно один уровень.
	 *
	 * Раньше рекурсия включалась всегда, и glob от корня монтирования обходил
	 * всё дерево образа (153 МБ в ramsey-uuid), хотя должен был отдать два
	 * элемента корня: замер давал 1.9 с против 0.000 с у scandir того же
	 * каталога. На этом тормозил весь STUB-BIN-SO-TEST у ramsey-uuid:
	 * системы тестов дёргает glob от каталога сетевых адресов десятки раз,
	 * а каждый вызов уходил в полный обход.
	 *
	 * Определение по остатку паттерна, а не по числу сегментов: важно не
	 * сколько уровней в пути, а есть ли «/» ПОСЛЕ первого мета-символа. */
	{
		size_t dir_len = strlen(pattern);
		const char *rest;
		bool needs_recursive = 1;

		/* dir_part уже вычислен выше в этой функции — берём его длину из
		 * нормализованного root-префикса: он совпадает с каталогом-основой
		 * после absolute/normalize. Проще и надёжнее — пересчитать из
		 * паттерна тем же хелпером, что и dir_part. */
		{
			zend_string *dir_part2 = raidkon_fs_invoke_glob_pattern_dir_part(pattern, flags);

			dir_len = ZSTR_LEN(dir_part2);
			zend_string_release(dir_part2);
		}

		rest = pattern + dir_len;
		while (*rest == '/') {
			rest++;
		}
		if (strchr(rest, '/') == NULL) {
			needs_recursive = 0;
		}

		raidkon_fs_path_set_recursive(path_handle, needs_recursive);
	}
	raidkon_fs_path_set_skip_dot_dirs(path_handle, 1);

	iter = raidkon_fs_tree_iter_new(path_handle);
	raidkon_fs_path_release(path_handle);

	if (!iter) {
		return 0;
	}

	fnm_flags = raidkon_fs_invoke_glob_fnm_flags(flags);
	only_dir = (flags & RAIDKON_GLOB_ONLYDIR) != 0;
#ifdef GLOB_MARK
	mark_dirs = (flags & RAIDKON_GLOB_MARK) != 0;
#else
	mark_dirs = 0;
#endif

	{
		zend_string *cwd_zs = raidkon_fs_invoke_glob_process_cwd();
		bool pattern_relative = pattern[0] != '/';

		raidkon_fs_invoke_glob_init_ret_array(ret);
		while (raidkon_fs_tree_iter_valid(iter)) {
			zend_string *current = raidkon_fs_tree_iter_current(iter);
			zend_string *match_path = current;
			zend_string *out_path = current;
			bool is_dir;

			if (!current) {
				raidkon_fs_tree_iter_next(iter);
				continue;
			}

			if (pattern_relative && cwd_zs) {
				match_path = raidkon_fs_invoke_glob_relative_to_cwd(current, cwd_zs);
				out_path = match_path;
			}

			is_dir = raidkon_fs_path_is_dir(ZSTR_VAL(current));
			if (only_dir && !is_dir) {
				if (match_path != current) {
					zend_string_release(match_path);
				}
				zend_string_release(current);
				raidkon_fs_tree_iter_next(iter);
				continue;
			}
			if (fnmatch(pattern, ZSTR_VAL(match_path), fnm_flags) != 0) {
				if (match_path != current) {
					zend_string_release(match_path);
				}
				zend_string_release(current);
				raidkon_fs_tree_iter_next(iter);
				continue;
			}

			raidkon_fs_invoke_glob_add_path(ret, out_path, mark_dirs, is_dir);
			if (match_path != current) {
				zend_string_release(match_path);
			}
			zend_string_release(current);
			raidkon_fs_tree_iter_next(iter);
		}

		if (cwd_zs) {
			zend_string_release(cwd_zs);
		}
	}

	raidkon_fs_tree_iter_free(iter);
	return 1;
}

static bool raidkon_fs_invoke_finder_has_full_api(void)
{
	if (!raidkon_fs_finder_ce || !raidkon_fs_finder_option_ce) {
		return 0;
	}

	return zend_hash_str_exists(&raidkon_fs_finder_ce->function_table, "setpattern", sizeof("setpattern") - 1)
		&& zend_hash_str_exists(&raidkon_fs_finder_ce->function_table, "setoptions", sizeof("setoptions") - 1)
		&& zend_hash_str_exists(&raidkon_fs_finder_ce->function_table, "entities", sizeof("entities") - 1);
}

static void raidkon_fs_invoke_glob_configure_finder_option(zend_long flags, zval *opt)
{
	object_init_ex(opt, raidkon_fs_finder_option_ce);

#ifdef GLOB_MARK
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(opt), "markDirectories", sizeof("markDirectories") - 1,
		(flags & GLOB_MARK) != 0);
#endif
#ifndef GLOB_NOSORT
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(opt), "sortResults", sizeof("sortResults") - 1, 1);
#else
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(opt), "sortResults", sizeof("sortResults") - 1,
		(flags & GLOB_NOSORT) == 0);
#endif
#ifndef GLOB_NOCHECK
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(opt), "matchLiteralWhenNoWildcards", sizeof("matchLiteralWhenNoWildcards") - 1, 1);
#else
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(opt), "matchLiteralWhenNoWildcards", sizeof("matchLiteralWhenNoWildcards") - 1,
		(flags & GLOB_NOCHECK) == 0);
#endif
#ifdef GLOB_NOESCAPE
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(opt), "noBackslashEscape", sizeof("noBackslashEscape") - 1,
		(flags & GLOB_NOESCAPE) != 0);
#endif
#ifdef GLOB_ONLYDIR
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(opt), "onlyDirectories", sizeof("onlyDirectories") - 1,
		(flags & GLOB_ONLYDIR) != 0);
#endif
#ifdef GLOB_ERR
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(opt), "stopOnReadError", sizeof("stopOnReadError") - 1,
		(flags & GLOB_ERR) != 0);
#endif
#ifdef GLOB_BRACE
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(opt), "expandBraces", sizeof("expandBraces") - 1,
		(flags & GLOB_BRACE) != 0);
#endif
}

static bool raidkon_fs_invoke_glob_via_finder(const char *pattern, zend_long flags, zval *ret)
{
	zval finder;
	zval pattern_zv;
	zval finder_opt;
	zval entities;
	HashPosition pos;
	zend_ulong idx;
	zend_string *key;
	zval *entity_zv;

	if (!raidkon_fs_invoke_finder_has_full_api()) {
		return 0;
	}

	raidkon_fs_invoke_glob_configure_finder_option(flags, &finder_opt);
	object_init_ex(&finder, raidkon_fs_finder_ce);
	ZVAL_STRING(&pattern_zv, pattern);
	zend_call_method_with_1_params(
		Z_OBJ(finder), Z_OBJCE(finder), NULL, "setPattern", NULL, &pattern_zv);
	zend_call_method_with_1_params(
		Z_OBJ(finder), Z_OBJCE(finder), NULL, "setOptions", NULL, &finder_opt);
	if (EG(exception)) {
		zend_clear_exception();
		zval_ptr_dtor(&pattern_zv);
		zval_ptr_dtor(&finder_opt);
		zval_ptr_dtor(&finder);
		return 0;
	}
	zend_call_method_with_0_params(
		Z_OBJ(finder), Z_OBJCE(finder), NULL, "entities", &entities);
	zval_ptr_dtor(&pattern_zv);
	zval_ptr_dtor(&finder_opt);
	zval_ptr_dtor(&finder);
	if (EG(exception) || Z_TYPE(entities) != IS_ARRAY) {
		if (EG(exception)) {
			zend_clear_exception();
		}
		zval_ptr_dtor(&entities);
		return 0;
	}

	raidkon_fs_invoke_glob_init_ret_array(ret);
	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL(entities), idx, key, entity_zv) {
		zval path_iface;
		zval path_str;
		zval is_dir_zv;
		bool is_dir = 0;

		if (Z_TYPE_P(entity_zv) != IS_OBJECT) {
			continue;
		}
		zend_call_method_with_0_params(
			Z_OBJ_P(entity_zv), Z_OBJCE_P(entity_zv), NULL, "getPath", &path_iface);
		if (EG(exception) || Z_TYPE(path_iface) != IS_OBJECT) {
			zval_ptr_dtor(&path_iface);
			continue;
		}
		zend_call_method_with_0_params(
			Z_OBJ(path_iface), Z_OBJCE(path_iface), NULL, "getPath", &path_str);
		zval_ptr_dtor(&path_iface);
		if (EG(exception) || Z_TYPE(path_str) != IS_STRING) {
			zval_ptr_dtor(&path_str);
			continue;
		}

#ifdef GLOB_MARK
		if ((flags & GLOB_MARK) != 0) {
			zend_call_method_with_0_params(
				Z_OBJ_P(entity_zv), Z_OBJCE_P(entity_zv), NULL, "isDir", &is_dir_zv);
			is_dir = !EG(exception) && Z_TYPE(is_dir_zv) == IS_TRUE;
			raidkon_fs_invoke_glob_add_path(ret, Z_STR(path_str), 1, is_dir);
			zval_ptr_dtor(&is_dir_zv);
			zval_ptr_dtor(&path_str);
		} else {
			add_next_index_zval(ret, &path_str);
		}
#else
		add_next_index_zval(ret, &path_str);
#endif
	} ZEND_HASH_FOREACH_END();

	zval_ptr_dtor(&entities);
	return 1;
}

static void raidkon_fs_invoke_glob_mark_dirs_native(zval *paths)
{
	HashPosition pos;
	zend_ulong idx;
	zend_string *key;
	zval *path_zv;
	zval is_dir_args[1];
	zval is_dir_ret;

	if (Z_TYPE_P(paths) != IS_ARRAY) {
		return;
	}

	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL_P(paths), idx, key, path_zv) {
		if (Z_TYPE_P(path_zv) != IS_STRING) {
			continue;
		}
		ZVAL_UNDEF(&is_dir_ret);
		ZVAL_STR_COPY(&is_dir_args[0], Z_STR_P(path_zv));
		if (raidkon_unified_orig_call("is_dir", is_dir_args, 1, &is_dir_ret)
			&& Z_TYPE(is_dir_ret) == IS_TRUE) {
			zend_string *marked = zend_string_alloc(Z_STRLEN_P(path_zv) + 1, 0);
			memcpy(ZSTR_VAL(marked), Z_STRVAL_P(path_zv), Z_STRLEN_P(path_zv));
			if (ZSTR_LEN(marked) == 0 || ZSTR_VAL(marked)[ZSTR_LEN(marked) - 1] != '/') {
				ZSTR_VAL(marked)[ZSTR_LEN(marked)] = '/';
				ZSTR_LEN(marked)++;
				ZSTR_VAL(marked)[ZSTR_LEN(marked)] = '\0';
			}
			zval_ptr_dtor(path_zv);
			ZVAL_STR(path_zv, marked);
		}
		zval_ptr_dtor(&is_dir_args[0]);
		if (!Z_ISUNDEF(is_dir_ret)) {
			zval_ptr_dtor(&is_dir_ret);
		}
	} ZEND_HASH_FOREACH_END();
}

bool raidkon_fs_invoke_handler_glob(zval *args, uint32_t num_args, zval *ret)
{
	zend_string *pattern;
	zend_long flags = 0;
	zval *pat_zv;
	zval part_ret;

	if (num_args < 1 || Z_TYPE(args[0]) != IS_STRING || Z_STRLEN(args[0]) == 0) {
		zval_ptr_dtor(ret);
		ZVAL_FALSE(ret);
		return 1;
	}

	pattern = Z_STR(args[0]);
	if (num_args > 1) {
		flags = zval_get_long(&args[1]);
	}

	if ((flags & RAIDKON_GLOB_BRACE) != 0 && strchr(pattern->val, '{') != NULL) {
		zval expanded;

		raidkon_fs_invoke_glob_brace_expand_one_level(pattern->val, &expanded);
		raidkon_fs_invoke_glob_init_ret_array(ret);
		ZEND_HASH_FOREACH_VAL(Z_ARRVAL(expanded), pat_zv) {
			if (Z_TYPE_P(pat_zv) != IS_STRING) {
				continue;
			}
			ZVAL_UNDEF(&part_ret);
			if (!raidkon_fs_invoke_glob_bracket_walk(
					Z_STRVAL_P(pat_zv), flags, &part_ret)) {
				zval_ptr_dtor(&expanded);
				zval_ptr_dtor(ret);
				ZVAL_FALSE(ret);
				return 1;
			}
			if (EG(exception)) {
				zend_clear_exception();
			}
			raidkon_fs_invoke_glob_merge_arrays(ret, &part_ret);
			zval_ptr_dtor(&part_ret);
		} ZEND_HASH_FOREACH_END();
		zval_ptr_dtor(&expanded);
		raidkon_fs_invoke_glob_finalize(ret, flags);
		return 1;
	}

	if (!raidkon_fs_invoke_handler_glob_dispatch(pattern->val, flags, ret)) {
		zval_ptr_dtor(ret);
		ZVAL_FALSE(ret);
		return 1;
	}

	raidkon_fs_invoke_glob_finalize(ret, flags);

	return 1;
}

static bool raidkon_fs_invoke_glob_native_call(const char *pattern, zend_long flags, zval *ret)
{
	zval glob_args[2];
	zval native_ret;

	ZVAL_STR(&glob_args[0], zend_string_init(pattern, strlen(pattern), 0));
	ZVAL_LONG(&glob_args[1], flags);
	if (!raidkon_unified_orig_call("glob", glob_args, 2, &native_ret)) {
		zval_ptr_dtor(&glob_args[0]);
		zval_ptr_dtor(&glob_args[1]);
		return 0;
	}
	zval_ptr_dtor(&glob_args[0]);
	zval_ptr_dtor(&glob_args[1]);
	raidkon_fs_invoke_glob_assign_ret(ret, &native_ret);

	return 1;
}

static bool raidkon_fs_invoke_handler_glob_dispatch(const char *pattern, zend_long flags, zval *ret)
{
	if (raidkon_fs_invoke_glob_pattern_dir_missing(pattern, flags)) {
		if (EG(exception)) {
			zend_clear_exception();
		}
		raidkon_fs_invoke_glob_init_ret_array(ret);
		return 1;
	}

	if (raidkon_fs_invoke_glob_pattern_uses_native(pattern, flags)) {
		return raidkon_fs_invoke_glob_native_call(pattern, flags, ret);
	}

	if (raidkon_fs_invoke_glob_uses_bracket_walk(pattern)) {
		if (!raidkon_fs_invoke_glob_bracket_walk(pattern, flags, ret)) {
			return 0;
		}
	} else if (!raidkon_fs_invoke_glob_via_finder(pattern, flags, ret)) {
		if (raidkon_fs_invoke_glob_pattern_has_meta(pattern, flags)) {
			if (!raidkon_fs_invoke_glob_bracket_walk(pattern, flags, ret)) {
				return 0;
			}
		} else {
			if (!raidkon_fs_invoke_glob_bracket_walk(pattern, flags, ret)) {
				return 0;
			}
		}
	}

	return 1;
}
