/*
 * RINIT bootstrap: register fs.alias.* from php.ini (inc-free path).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_ini.h"

#include "../extension.h"
#include "../extension_globals.h"
#include "api.h"
#include "fs_ini.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

ZEND_EXTERN_MODULE_GLOBALS(raidkon_unified)

typedef struct {
	char **items;
	size_t count;
} raidkon_ini_string_list_t;

static void raidkon_ini_string_list_free(raidkon_ini_string_list_t *list)
{
	size_t i;

	if (list == NULL) {
		return;
	}
	for (i = 0; i < list->count; i++) {
		efree(list->items[i]);
	}
	if (list->items) {
		efree(list->items);
	}
	list->items = NULL;
	list->count = 0;
}

static char *raidkon_ini_trim_dup(const char *start, const char *end)
{
	while (start < end && isspace((unsigned char) start[0])) {
		start++;
	}
	while (end > start && isspace((unsigned char) end[-1])) {
		end--;
	}
	if (end <= start) {
		return estrdup("");
	}
	return estrndup(start, (size_t) (end - start));
}

static raidkon_ini_string_list_t raidkon_ini_split_semicolon_list(const char *raw)
{
	raidkon_ini_string_list_t list = {NULL, 0};
	const char *cursor;
	const char *segment_start;

	if (raw == NULL || raw[0] == '\0') {
		return list;
	}

	cursor = raw;
	segment_start = raw;
	while (1) {
		if (*cursor == ';' || *cursor == '\0') {
			char *item = raidkon_ini_trim_dup(segment_start, cursor);
			if (item[0] != '\0') {
				list.items = erealloc(list.items, (list.count + 1) * sizeof(char *));
				list.items[list.count++] = item;
			} else {
				efree(item);
			}
			if (*cursor == '\0') {
				break;
			}
			segment_start = cursor + 1;
		}
		cursor++;
	}

	return list;
}

static const char *raidkon_fs_ini_str_or_null(zend_string *zs)
{
	if (zs == NULL || ZSTR_LEN(zs) == 0) {
		return NULL;
	}

	return ZSTR_VAL(zs);
}

static const char *raidkon_fs_ini_get_directive_string(const char *name)
{
	zend_string *name_zs;
	zval *zv;

	name_zs = zend_string_init(name, strlen(name), 0);
	zv = zend_get_configuration_directive(name_zs);
	zend_string_release(name_zs);

	if (zv == NULL || Z_TYPE_P(zv) != IS_STRING || Z_STRLEN_P(zv) == 0) {
		return NULL;
	}

	return Z_STRVAL_P(zv);
}

static const char *raidkon_fs_ini_lookup_string(const char *fs_key, const char *legacy_key)
{
	const char *value;

	value = raidkon_fs_ini_get_directive_string(fs_key);
	if (value != NULL) {
		return value;
	}

	if (legacy_key != NULL) {
		value = raidkon_fs_ini_get_directive_string(legacy_key);
		if (value != NULL) {
			return value;
		}
	}

	{
		zend_string *zs = zend_ini_str(fs_key, strlen(fs_key), 0);
		value = raidkon_fs_ini_str_or_null(zs);
		if (value != NULL) {
			return value;
		}
	}

	if (legacy_key != NULL) {
		zend_string *zs = zend_ini_str(legacy_key, strlen(legacy_key), 0);
		return raidkon_fs_ini_str_or_null(zs);
	}

	return NULL;
}

static const char *raidkon_fs_ini_get_alias_name(void)
{
	if (RAIDKON_UNIFIED_G(alias_name) != NULL && RAIDKON_UNIFIED_G(alias_name)[0] != '\0') {
		return RAIDKON_UNIFIED_G(alias_name);
	}

	return raidkon_fs_ini_lookup_string(
		"raidkon_unified.fs.alias.name",
		"raidkon_unified.alias.name"
	);
}

static const char *raidkon_fs_ini_get_alias_dest(void)
{
	if (RAIDKON_UNIFIED_G(alias_dest) != NULL && RAIDKON_UNIFIED_G(alias_dest)[0] != '\0') {
		return RAIDKON_UNIFIED_G(alias_dest);
	}

	return raidkon_fs_ini_lookup_string(
		"raidkon_unified.fs.alias.dest",
		"raidkon_unified.alias.dest"
	);
}

static bool raidkon_fs_ini_flag_from_string(const char *value)
{
	if (value == NULL || value[0] == '\0') {
		return 0;
	}

	return strcmp(value, "1") == 0
		|| strcasecmp(value, "on") == 0
		|| strcasecmp(value, "true") == 0;
}

static bool raidkon_fs_ini_auto_bootstrap_active(void)
{
	const char *value;

	if (raidkon_unified_ini_auto_bootstrap_enabled()) {
		return 1;
	}

	value = raidkon_fs_ini_lookup_string(
		"raidkon_unified.fs.auto_bootstrap",
		"raidkon_unified.auto_bootstrap"
	);

	return raidkon_fs_ini_flag_from_string(value);
}

static const char *raidkon_fs_ini_get_chdir_mount(void)
{
	if (RAIDKON_UNIFIED_G(fs_chdir) != NULL && RAIDKON_UNIFIED_G(fs_chdir)[0] != '\0') {
		return RAIDKON_UNIFIED_G(fs_chdir);
	}

	return raidkon_fs_ini_lookup_string(
		"raidkon_unified.fs.chdir",
		"raidkon_unified.chdir"
	);
}

static void raidkon_fs_alias_ini_register_pair(const char *name_raw, const char *dest_raw)
{
	raidkon_ini_string_list_t names;
	raidkon_ini_string_list_t dests;
	size_t i;

	names = raidkon_ini_split_semicolon_list(name_raw);
	dests = raidkon_ini_split_semicolon_list(dest_raw);

	if (names.count == 0 || dests.count == 0) {
		raidkon_ini_string_list_free(&names);
		raidkon_ini_string_list_free(&dests);
		return;
	}

	if (names.count == 1) {
		const char **streams = ecalloc(dests.count, sizeof(char *));

		for (i = 0; i < dests.count; i++) {
			streams[i] = dests.items[i];
		}
		raidkon_fs_alias_register(names.items[0], streams, dests.count, 1, NULL);
		efree(streams);
	} else if (names.count == dests.count) {
		for (i = 0; i < names.count; i++) {
			const char *stream = dests.items[i];

			raidkon_fs_alias_register(names.items[i], &stream, 1, 1, NULL);
		}
	} else {
		zend_error(
			E_WARNING,
			"raidkon_unified: fs.alias.name and fs.alias.dest list length mismatch (%zu vs %zu)",
			names.count,
			dests.count
		);
	}

	raidkon_ini_string_list_free(&names);
	raidkon_ini_string_list_free(&dests);
}

static void raidkon_fs_alias_ini_register_numbered(void)
{
	char key[96];
	size_t i;

	for (i = 0; i < 64; i++) {
		zend_string *name_zs;
		zend_string *dest_zs;

		snprintf(key, sizeof(key), "raidkon_unified.fs.alias.%zu.name", i);
		name_zs = zend_ini_str(key, strlen(key), 0);
		if (name_zs == NULL || ZSTR_LEN(name_zs) == 0) {
			break;
		}

		snprintf(key, sizeof(key), "raidkon_unified.fs.alias.%zu.dest", i);
		dest_zs = zend_ini_str(key, strlen(key), 0);
		if (dest_zs == NULL || ZSTR_LEN(dest_zs) == 0) {
			zend_error(
				E_WARNING,
				"raidkon_unified: fs.alias.%zu.name is set but fs.alias.%zu.dest is missing",
				i,
				i
			);
			continue;
		}

		raidkon_fs_alias_ini_register_pair(ZSTR_VAL(name_zs), ZSTR_VAL(dest_zs));
	}
}

static void raidkon_fs_alias_ini_try_chdir(void)
{
	const char *mount = raidkon_fs_ini_get_chdir_mount();

	if (mount == NULL || mount[0] == '\0') {
		return;
	}

	if (VCWD_CHDIR(mount) != 0) {
		zend_error(E_WARNING, "raidkon_unified: fs.chdir failed for \"%s\"", mount);
	}
}

void raidkon_unified_aliases_try_ini_bootstrap(void)
{
	const char *name_raw;
	const char *dest_raw;

	if (!raidkon_fs_ini_auto_bootstrap_active()) {
		return;
	}

	name_raw = raidkon_fs_ini_get_alias_name();
	dest_raw = raidkon_fs_ini_get_alias_dest();
	if (name_raw != NULL && dest_raw != NULL) {
		raidkon_fs_alias_ini_register_pair(name_raw, dest_raw);
	}

	raidkon_fs_alias_ini_register_numbered();
	raidkon_fs_alias_ini_try_chdir();
}
