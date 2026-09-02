/*
 * Primary virtual pack mount path (EMBED_MOUNT / MountRegistry::setPrimary).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "mount_registry.h"
#include <stdlib.h>
#include <string.h>

static char *raidkon_mount_registry_explicit = NULL;
static char *raidkon_mount_registry_cached = NULL;
static bool raidkon_mount_registry_resolved = 0;

static char *raidkon_mount_registry_strdup_norm(const char *path)
{
	size_t len;
	char *out;

	if (path == NULL || path[0] == '\0') {
		return NULL;
	}

	len = strlen(path);
	while (len > 1 && path[len - 1] == '/') {
		len--;
	}
	out = emalloc(len + 1);
	memcpy(out, path, len);
	out[len] = '\0';
	return out;
}

static void raidkon_mount_registry_drop_cache(void)
{
	if (raidkon_mount_registry_cached) {
		efree(raidkon_mount_registry_cached);
		raidkon_mount_registry_cached = NULL;
	}
	raidkon_mount_registry_resolved = 0;
}

void raidkon_mount_registry_minit(void)
{
}

void raidkon_mount_registry_mshutdown(void)
{
	/* explicit is request-scoped (emalloc); freed in post_deactivate rshutdown. */
	raidkon_mount_registry_explicit = NULL;
	raidkon_mount_registry_drop_cache();
}

void raidkon_mount_registry_rshutdown(void)
{
	if (raidkon_mount_registry_explicit) {
		efree(raidkon_mount_registry_explicit);
		raidkon_mount_registry_explicit = NULL;
	}
	raidkon_mount_registry_drop_cache();
}

void raidkon_mount_registry_set_primary(const char *path)
{
	if (raidkon_mount_registry_explicit) {
		efree(raidkon_mount_registry_explicit);
		raidkon_mount_registry_explicit = NULL;
	}
	raidkon_mount_registry_drop_cache();
	if (path != NULL && path[0] != '\0') {
		raidkon_mount_registry_explicit = raidkon_mount_registry_strdup_norm(path);
	}
}

void raidkon_mount_registry_clear_primary(void)
{
	raidkon_mount_registry_set_primary(NULL);
}

static const char *raidkon_mount_registry_resolve(void)
{
	const char *env;

	if (raidkon_mount_registry_resolved) {
		return raidkon_mount_registry_cached;
	}

	raidkon_mount_registry_resolved = 1;
	if (raidkon_mount_registry_explicit != NULL && raidkon_mount_registry_explicit[0] != '\0') {
		raidkon_mount_registry_cached = estrdup(raidkon_mount_registry_explicit);
		return raidkon_mount_registry_cached;
	}

	env = getenv("EMBED_MOUNT");
	if (env != NULL && env[0] != '\0') {
		raidkon_mount_registry_cached = raidkon_mount_registry_strdup_norm(env);
		return raidkon_mount_registry_cached;
	}

	raidkon_mount_registry_cached = NULL;
	return NULL;
}

const char *raidkon_mount_registry_primary(void)
{
	return raidkon_mount_registry_resolve();
}

size_t raidkon_mount_registry_primary_len(void)
{
	const char *mount = raidkon_mount_registry_primary();

	return mount ? strlen(mount) : 0;
}

bool raidkon_mount_path_under_primary(zend_string *path)
{
	const char *mount;
	size_t mount_len;

	if (!path) {
		return 0;
	}

	mount = raidkon_mount_registry_primary();
	if (!mount) {
		return 0;
	}

	mount_len = strlen(mount);
	return ZSTR_LEN(path) >= mount_len
		&& memcmp(ZSTR_VAL(path), mount, mount_len) == 0
		&& (ZSTR_LEN(path) == mount_len || ZSTR_VAL(path)[mount_len] == '/');
}

bool raidkon_mount_cwd_under_primary(zval *cwd)
{
	if (!cwd || Z_TYPE_P(cwd) != IS_STRING || Z_STRLEN_P(cwd) == 0) {
		return 0;
	}

	return raidkon_mount_path_under_primary(Z_STR_P(cwd));
}
