/*
 * C Path handles (canonical present-path + tree query options).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "api.h"

raidkon_fs_path_t *raidkon_fs_path_new(zend_string *canonical)
{
	raidkon_fs_path_t *path;

	if (!canonical) {
		return NULL;
	}

	path = ecalloc(1, sizeof(raidkon_fs_path_t));
	path->canonical = zend_string_copy(canonical);
	path->read_mode = RAIDKON_FS_MODE_LAZY;
	path->recursive = 0;
	path->skip_dot_dirs = 1;
	path->refcount = 1;
	return path;
}

void raidkon_fs_path_addref(raidkon_fs_path_t *path)
{
	if (path) {
		path->refcount++;
	}
}

void raidkon_fs_path_release(raidkon_fs_path_t *path)
{
	if (!path) {
		return;
	}
	if (--path->refcount > 0) {
		return;
	}
	if (path->canonical) {
		zend_string_release(path->canonical);
	}
	efree(path);
}

void raidkon_fs_path_set_recursive(raidkon_fs_path_t *path, bool enable)
{
	if (path) {
		path->recursive = enable;
	}
}

void raidkon_fs_path_set_skip_dot_dirs(raidkon_fs_path_t *path, bool skip)
{
	if (path) {
		path->skip_dot_dirs = skip;
	}
}

void raidkon_fs_path_set_read_mode(raidkon_fs_path_t *path, raidkon_fs_path_mode_t mode)
{
	if (path) {
		path->read_mode = mode;
	}
}

zend_string *raidkon_fs_path_get_canonical(const raidkon_fs_path_t *path)
{
	if (!path || !path->canonical) {
		return zend_string_init("", 0, 0);
	}
	return zend_string_copy(path->canonical);
}
