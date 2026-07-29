#ifndef FS_API_H
#define FS_API_H

#include "php.h"
#include "main/php_streams.h"

void raidkon_fs_alias_minit(void);
void raidkon_fs_alias_mshutdown(void);
void raidkon_fs_alias_rshutdown(void);

void raidkon_fs_alias_register(
	const char *mount,
	const char **streams,
	size_t stream_count,
	bool replace,
	const char *default_stream
);
void raidkon_fs_alias_unregister(const char *mount);
void raidkon_fs_alias_clear(void);

bool raidkon_fs_alias_has(const char *mount);

/** @return zend_array *list<string> mounts or NULL */
zend_array *raidkon_fs_alias_list(void);

/** @return zend_array *list<string> streams or NULL if mount unknown */
zend_array *raidkon_fs_alias_get(const char *mount);

zend_string *raidkon_fs_resolve(zend_string *stream);
zend_string *raidkon_fs_resolve_mount_path(zend_string *path);
zend_string *raidkon_fs_normalize_mount_path(zend_string *path);

bool raidkon_fs_matches_mount_or_stream(const char *path, size_t path_len);

void raidkon_fs_binding_register_functions(void);

/* Fs handler registry */
void raidkon_fs_registry_minit(void);
void raidkon_fs_registry_mshutdown(void);
void raidkon_fs_registry_rshutdown(void);

void raidkon_fs_native_minit(void);
void raidkon_fs_native_mshutdown(void);
void raidkon_fs_native_rshutdown(void);
void raidkon_fs_native_handler_zval(zval *out);
bool raidkon_fs_handler_is_native_zval(const zval *handler);

void raidkon_fs_registry_clear(void);
void raidkon_fs_handler_register(const char *prefix, zval *handler, int priority);
void raidkon_fs_handler_unregister(zval *handler);
void raidkon_fs_handler_unregister_by_prefix(const char *prefix);
bool raidkon_fs_handler_has(const char *prefix);
zend_array *raidkon_fs_handler_list(void);
bool raidkon_fs_handler_get_zval(const char *prefix, zval *out);
bool raidkon_fs_handler_resolve_stream(zend_string *stream_path, zval *handler_out);
bool raidkon_fs_handler_resolve_present(zend_string *present_path, zval *handler_out);
bool raidkon_fs_handler_path_has_registered(const char *path, size_t path_len);

/* Path handles */
typedef enum {
	RAIDKON_FS_MODE_LAZY,
	RAIDKON_FS_MODE_LOAD_FIRST_CALL,
	RAIDKON_FS_MODE_LOAD_NOW,
} raidkon_fs_path_mode_t;

typedef struct _raidkon_fs_path {
	zend_string *canonical;
	raidkon_fs_path_mode_t read_mode;
	bool recursive;
	bool skip_dot_dirs;
	uint32_t refcount;
} raidkon_fs_path_t;

raidkon_fs_path_t *raidkon_fs_path_new(zend_string *canonical);
void raidkon_fs_path_addref(raidkon_fs_path_t *path);
void raidkon_fs_path_release(raidkon_fs_path_t *path);
void raidkon_fs_path_set_recursive(raidkon_fs_path_t *path, bool enable);
void raidkon_fs_path_set_skip_dot_dirs(raidkon_fs_path_t *path, bool skip);
void raidkon_fs_path_set_read_mode(raidkon_fs_path_t *path, raidkon_fs_path_mode_t mode);
zend_string *raidkon_fs_path_get_canonical(const raidkon_fs_path_t *path);

/* Unified invoke + entity helpers */
bool raidkon_fs_invoke(const char *internal, zval *args, uint32_t num_args, zval *return_value);
bool raidkon_fs_invoke_present(const char *internal, zend_string *canonical, zval *return_value);
bool raidkon_fs_path_is_dir(const char *canonical);

/* Composite tree iterator */
typedef struct _raidkon_fs_tree_iter raidkon_fs_tree_iter_t;

zend_array *raidkon_fs_tree_list_children_canonical(
	const char *parent_canonical,
	bool skip_dot_dirs
);
zend_array *raidkon_fs_path_list_children(raidkon_fs_path_t *path);
raidkon_fs_tree_iter_t *raidkon_fs_tree_iter_new(raidkon_fs_path_t *path);
void raidkon_fs_tree_iter_free(raidkon_fs_tree_iter_t *iter);
bool raidkon_fs_tree_iter_valid(const raidkon_fs_tree_iter_t *iter);
zend_string *raidkon_fs_tree_iter_current(const raidkon_fs_tree_iter_t *iter);
void raidkon_fs_tree_iter_next(raidkon_fs_tree_iter_t *iter);

/* Unified dispatch + crypt facade */
bool raidkon_fs_dispatch_intercept(const char *internal, zval *args, uint32_t num_args, zval *return_value);
php_stream *raidkon_fs_fopen(zend_string *present_path, const char *mode);

#endif
