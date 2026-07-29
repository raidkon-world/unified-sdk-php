/*
 * Composite tree iterator over canonical filesystem paths.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "ext/standard/php_string.h"
#include "internal.h"
#include "api.h"

#include <string.h>

static bool raidkon_fs_tree_is_dot_name(const char *name)
{
	return strcmp(name, ".") == 0 || strcmp(name, "..") == 0;
}

static zend_string *raidkon_fs_tree_join_canonical(const char *parent, const char *name)
{
	char buf[4096];
	size_t parent_len = strlen(parent);

	if (parent_len == 0 || strcmp(parent, "/") == 0) {
		snprintf(buf, sizeof(buf), "/%s", name);
	} else if (parent[parent_len - 1] == '/') {
		snprintf(buf, sizeof(buf), "%s%s", parent, name);
	} else {
		snprintf(buf, sizeof(buf), "%s/%s", parent, name);
	}

	return zend_string_init(buf, strlen(buf), 0);
}

static zend_array *raidkon_fs_tree_scandir_names(zend_string *canonical)
{
	zval args[1];
	zval result;
	zend_string *mount;
	zend_string *stream;
	zend_array *out = NULL;

	mount = raidkon_fs_resolve_mount_path(canonical);
	stream = raidkon_fs_resolve(mount);
	zend_string_release(mount);

	ZVAL_STR(&args[0], stream);
	if (!raidkon_unified_orig_call("scandir", args, 1, &result)) {
		zval_ptr_dtor(&args[0]);
		return NULL;
	}
	zval_ptr_dtor(&args[0]);

	if (Z_TYPE(result) != IS_ARRAY) {
		zval_ptr_dtor(&result);
		return NULL;
	}

	out = zend_array_dup(Z_ARR(result));
	zval_ptr_dtor(&result);

	return out;
}

zend_array *raidkon_fs_tree_list_children_canonical(
	const char *parent_canonical,
	bool skip_dot_dirs
);

static void raidkon_fs_tree_append_child(
	zend_array *out,
	const char *parent_canonical,
	const char *name,
	bool skip_dot_dirs
)
{
	zend_string *child;
	zval zv;

	if (skip_dot_dirs && raidkon_fs_tree_is_dot_name(name)) {
		return;
	}

	child = raidkon_fs_tree_join_canonical(parent_canonical, name);

	ZVAL_STR(&zv, child);
	zend_hash_next_index_insert(out, &zv);
}

zend_array *raidkon_fs_tree_list_children_canonical(
	const char *parent_canonical,
	bool skip_dot_dirs
)
{
	zend_string *canonical_zs;
	zend_array *names;
	zend_array *out;
	zval *entry;

	if (!parent_canonical) {
		return NULL;
	}

	canonical_zs = zend_string_init(parent_canonical, strlen(parent_canonical), 0);
	names = raidkon_fs_tree_scandir_names(canonical_zs);
	zend_string_release(canonical_zs);

	if (!names) {
		return NULL;
	}

	out = zend_new_array(zend_hash_num_elements(names));
	ZEND_HASH_FOREACH_VAL(names, entry) {
		if (Z_TYPE_P(entry) != IS_STRING) {
			continue;
		}
		raidkon_fs_tree_append_child(out, parent_canonical, Z_STRVAL_P(entry), skip_dot_dirs);
	} ZEND_HASH_FOREACH_END();

	zend_array_release(names);
	return out;
}

typedef struct {
	char *canonical;
} raidkon_fs_tree_frame_t;

struct _raidkon_fs_tree_iter {
	raidkon_fs_tree_frame_t *stack;
	size_t stack_size;
	size_t stack_cap;
	size_t index;
	bool recursive;
	bool skip_dot_dirs;
};

static void raidkon_fs_tree_iter_push(raidkon_fs_tree_iter_t *iter, const char *canonical)
{
	if (iter->stack_size >= iter->stack_cap) {
		size_t new_cap = iter->stack_cap ? iter->stack_cap * 2 : 32;
		iter->stack = erealloc(iter->stack, new_cap * sizeof(raidkon_fs_tree_frame_t));
		iter->stack_cap = new_cap;
	}
	iter->stack[iter->stack_size].canonical = estrdup(canonical);
	iter->stack_size++;
}

raidkon_fs_tree_iter_t *raidkon_fs_tree_iter_new(raidkon_fs_path_t *path)
{
	raidkon_fs_tree_iter_t *iter;

	if (!path || !path->canonical) {
		return NULL;
	}

	iter = ecalloc(1, sizeof(raidkon_fs_tree_iter_t));
	iter->recursive = path->recursive;
	iter->skip_dot_dirs = path->skip_dot_dirs;
	iter->index = 0;

	if (raidkon_fs_path_is_dir(ZSTR_VAL(path->canonical))) {
		zend_array *children = raidkon_fs_tree_list_children_canonical(
			ZSTR_VAL(path->canonical),
			path->skip_dot_dirs
		);

		if (children) {
			zval *entry;

			ZEND_HASH_FOREACH_VAL(children, entry) {
				if (Z_TYPE_P(entry) == IS_STRING) {
					raidkon_fs_tree_iter_push(iter, Z_STRVAL_P(entry));
				}
			} ZEND_HASH_FOREACH_END();

			zend_array_release(children);
		}
	}

	return iter;
}

void raidkon_fs_tree_iter_free(raidkon_fs_tree_iter_t *iter)
{
	if (!iter) {
		return;
	}
	for (size_t i = 0; i < iter->stack_size; i++) {
		efree(iter->stack[i].canonical);
	}
	if (iter->stack) {
		efree(iter->stack);
	}
	efree(iter);
}

bool raidkon_fs_tree_iter_valid(const raidkon_fs_tree_iter_t *iter)
{
	return iter && iter->index < iter->stack_size;
}

zend_string *raidkon_fs_tree_iter_current(const raidkon_fs_tree_iter_t *iter)
{
	if (!raidkon_fs_tree_iter_valid(iter)) {
		return NULL;
	}

	return zend_string_init(iter->stack[iter->index].canonical, strlen(iter->stack[iter->index].canonical), 0);
}

static void raidkon_fs_tree_iter_splice_children(
	raidkon_fs_tree_iter_t *iter,
	zend_array *children
)
{
	size_t insert_at = iter->index;
	size_t tail = iter->stack_size - insert_at;
	size_t inserted = 0;
	size_t new_size;
	size_t pos;
	zval *entry;

	ZEND_HASH_FOREACH_VAL(children, entry) {
		if (Z_TYPE_P(entry) == IS_STRING) {
			inserted++;
		}
	} ZEND_HASH_FOREACH_END();

	if (inserted == 0) {
		return;
	}

	new_size = insert_at + inserted + tail;
	if (new_size > iter->stack_cap) {
		size_t new_cap = iter->stack_cap;
		while (new_cap < new_size) {
			new_cap = new_cap ? new_cap * 2 : 32;
		}
		iter->stack = erealloc(iter->stack, new_cap * sizeof(raidkon_fs_tree_frame_t));
		iter->stack_cap = new_cap;
	}

	if (tail > 0) {
		memmove(
			&iter->stack[insert_at + inserted],
			&iter->stack[insert_at],
			tail * sizeof(raidkon_fs_tree_frame_t)
		);
	}

	pos = insert_at;
	ZEND_HASH_FOREACH_VAL(children, entry) {
		if (Z_TYPE_P(entry) != IS_STRING) {
			continue;
		}
		iter->stack[pos].canonical = estrdup(Z_STRVAL_P(entry));
		pos++;
	} ZEND_HASH_FOREACH_END();

	iter->stack_size = new_size;
}

void raidkon_fs_tree_iter_next(raidkon_fs_tree_iter_t *iter)
{
	const char *current;
	zend_array *children;

	if (!raidkon_fs_tree_iter_valid(iter)) {
		return;
	}

	current = iter->stack[iter->index].canonical;
	iter->index++;

	if (!iter->recursive || !raidkon_fs_path_is_dir(current)) {
		return;
	}

	children = raidkon_fs_tree_list_children_canonical(current, iter->skip_dot_dirs);
	if (!children) {
		return;
	}

	raidkon_fs_tree_iter_splice_children(iter, children);
	zend_array_release(children);
}

zend_array *raidkon_fs_path_list_children(raidkon_fs_path_t *path)
{
	if (!path || !path->canonical) {
		return NULL;
	}

	return raidkon_fs_tree_list_children_canonical(
		ZSTR_VAL(path->canonical),
		path->skip_dot_dirs
	);
}
