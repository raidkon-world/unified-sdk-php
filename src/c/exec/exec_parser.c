#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_smart_str.h"
#include "ext/standard/php_string.h"
#include "exec_parser.h"
#include "exec_helpers.h"
#include "exec_ini.h"
#include "exec_minit_bootstrap.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define RAIDKON_EXEC_PARSE_EXCEPTION "raidkon\\unified\\exceptions\\exec\\ParseException"

zend_class_entry *raidkon_unified_exec_parser_part_ce;
zend_class_entry *raidkon_unified_exec_parser_combinate_ce;
zend_class_entry *raidkon_unified_exec_parser_command_ce;
zend_class_entry *raidkon_unified_exec_parser_operator_ce;
zend_class_entry *raidkon_unified_exec_parser_command_parser_ce;
zend_class_entry *raidkon_unified_exec_parser_execute_parser_ce;
zend_class_entry *raidkon_unified_exec_command_tree_ce;
zend_class_entry *raidkon_unified_exec_parse_command_registry_ce;
zend_class_entry *raidkon_unified_exec_php_command_ce;

static zval raidkon_exec_registry_parsers;
static zend_bool raidkon_exec_registry_defaults_registered = 0;

static void raidkon_exec_registry_parsers_ensure(void)
{
	if (Z_TYPE(raidkon_exec_registry_parsers) == IS_UNDEF) {
		array_init(&raidkon_exec_registry_parsers);
	}
}

static const char *const raidkon_exec_logic_operators[] = {"&&", "||", NULL};
static const char raidkon_exec_pipe_operator[] = "|";

static zend_object *raidkon_exec_part_type_case(const char *case_name)
{
	return raidkon_exec_enum_case(raidkon_unified_exec_parser_part_type_ce, case_name);
}

static zend_object *raidkon_exec_run_type_case(const char *case_name)
{
	return raidkon_exec_enum_case(raidkon_unified_exec_parser_run_type_ce, case_name);
}

static zend_bool raidkon_exec_part_type_is(zval *type_zv, const char *case_name)
{
	zend_object *case_obj;

	if (Z_TYPE_P(type_zv) != IS_OBJECT) {
		return 0;
	}

	case_obj = raidkon_exec_part_type_case(case_name);
	if (!case_obj) {
		return 0;
	}

	return Z_OBJ_P(type_zv) == case_obj;
}

static void raidkon_exec_call_instance_method(zend_object *obj, const char *method, zval *retval, uint32_t argc, zval *argv)
{
	zend_call_known_function(
		zend_hash_str_find_ptr(&obj->ce->function_table, method, strlen(method)),
		obj,
		obj->ce,
		retval,
		argc,
		argv,
		NULL
	);
}

static zend_class_entry *raidkon_exec_lookup_parser_command_ce(void)
{
	zend_string *lc_name;
	zend_class_entry *ce;

	lc_name = zend_string_init("raidkon\\unified\\exec\\parser\\php\\parsercommand", sizeof("raidkon\\unified\\exec\\parser\\php\\parsercommand") - 1, 0);
	ce = (zend_class_entry *) zend_hash_find_ptr(EG(class_table), lc_name);
	zend_string_release(lc_name);

	return ce;
}

static void raidkon_exec_registry_register_default_parsers(void)
{
	zend_class_entry *parser_ce;
	zval parser;
	const char *prev;

	raidkon_exec_registry_parsers_ensure();
	if (zend_hash_num_elements(Z_ARRVAL(raidkon_exec_registry_parsers)) > 0) {
		return;
	}

	parser_ce = raidkon_exec_lookup_parser_command_ce();
	if (!parser_ce) {
		prev = getenv("RAIDKON_UNIFIED_INC_LEGACY");
		setenv("RAIDKON_UNIFIED_INC_LEGACY", "1", 1);
		raidkon_unified_exec_minit_bootstrap();
		if (prev) {
			setenv("RAIDKON_UNIFIED_INC_LEGACY", prev, 1);
		} else {
			unsetenv("RAIDKON_UNIFIED_INC_LEGACY");
		}
		parser_ce = raidkon_exec_lookup_parser_command_ce();
	}
	if (!parser_ce) {
		return;
	}

	object_init_ex(&parser, parser_ce);
	add_next_index_zval(&raidkon_exec_registry_parsers, &parser);
}

static zend_object *raidkon_exec_create_object(zend_class_entry *ce, uint32_t argc, zval *argv);

static zend_class_entry *raidkon_exec_lookup_php_command_ce(void)
{
	if (raidkon_unified_exec_php_command_ce) {
		return raidkon_unified_exec_php_command_ce;
	}

	{
		zend_string *lc_name;
		zend_class_entry *ce;

		lc_name = zend_string_init("raidkon\\unified\\exec\\parser\\php\\command", sizeof("raidkon\\unified\\exec\\parser\\php\\command") - 1, 0);
		ce = (zend_class_entry *) zend_hash_find_ptr(EG(class_table), lc_name);
		zend_string_release(lc_name);

		return ce;
	}
}

static zend_bool raidkon_exec_run_type_is(zval *run_type_zv, const char *case_name);

static void raidkon_exec_php_command_set_layout_property(
	zend_object *cmd,
	const char *name,
	zval *value
)
{
	zend_update_property(raidkon_unified_exec_php_command_ce, cmd, name, strlen(name), value);
}

static void raidkon_exec_php_command_apply_ini_directive(zval *ini_sets, const char *directive)
{
	char *eq;
	zend_string *key;
	zval value_zv;

	if (!directive || directive[0] == '\0') {
		return;
	}

	eq = strchr(directive, '=');
	if (eq) {
		key = zend_string_init(directive, eq - directive, 0);
		ZVAL_STRING(&value_zv, eq + 1);
	} else {
		key = zend_string_init(directive, strlen(directive), 0);
		ZVAL_EMPTY_STRING(&value_zv);
	}
	zend_hash_update(Z_ARRVAL_P(ini_sets), key, &value_zv);
	zend_string_release(key);
}

static void raidkon_exec_php_command_append_flag(zval *flags, const char *flag)
{
	zval flag_zv;

	ZVAL_STRING(&flag_zv, flag);
	add_next_index_zval(flags, &flag_zv);
}

static void raidkon_exec_php_command_append_any_argv(zval *any_argv, const char *arg)
{
	zval arg_zv;

	ZVAL_STRING(&arg_zv, arg);
	add_next_index_zval(any_argv, &arg_zv);
}

static void raidkon_exec_php_command_merge_any_argv(zval *any_argv, zval *tokens, zend_ulong start_idx)
{
	zend_ulong idx;
	zval *token;

	ZEND_HASH_FOREACH_NUM_KEY_VAL(Z_ARRVAL_P(tokens), idx, token) {
		if (idx < start_idx || !token || Z_TYPE_P(token) != IS_STRING) {
			continue;
		}
		raidkon_exec_php_command_append_any_argv(any_argv, Z_STRVAL_P(token));
	} ZEND_HASH_FOREACH_END();
}

static void raidkon_exec_php_command_parse_tail(zval *tokens, zval *layout)
{
	zend_ulong idx = 0;
	zend_ulong num;
	zval *token_zv;
	zval *run_script;
	zval *any_argv;

	num = zend_hash_num_elements(Z_ARRVAL_P(tokens));
	run_script = zend_hash_str_find(Z_ARRVAL_P(layout), "run_script", sizeof("run_script") - 1);
	any_argv = zend_hash_str_find(Z_ARRVAL_P(layout), "any_argv", sizeof("any_argv") - 1);

	while (idx < num) {
		zend_string *token;
		zval *ini_sets;
		zval *flags;

		token_zv = zend_hash_index_find(Z_ARRVAL_P(tokens), idx);
		if (!token_zv || Z_TYPE_P(token_zv) != IS_STRING) {
			idx++;
			continue;
		}
		token = Z_STR_P(token_zv);

		if (run_script && Z_TYPE_P(run_script) == IS_STRING && Z_STRLEN_P(run_script) > 0) {
			raidkon_exec_php_command_merge_any_argv(any_argv, tokens, idx);
			return;
		}

		if (zend_string_equals_literal(token, "--")) {
			idx++;
			raidkon_exec_php_command_merge_any_argv(any_argv, tokens, idx);
			return;
		}

		if (ZSTR_LEN(token) >= 2 && ZSTR_VAL(token)[0] == '-' && ZSTR_VAL(token)[1] == '-') {
			flags = zend_hash_str_find(Z_ARRVAL_P(layout), "flags", sizeof("flags") - 1);
			idx++;
			raidkon_exec_php_command_append_flag(flags, ZSTR_VAL(token));
			continue;
		}

		if (ZSTR_LEN(token) >= 1 && ZSTR_VAL(token)[0] == '-' && !zend_string_equals_literal(token, "-")) {
			ini_sets = zend_hash_str_find(Z_ARRVAL_P(layout), "ini_sets", sizeof("ini_sets") - 1);
			flags = zend_hash_str_find(Z_ARRVAL_P(layout), "flags", sizeof("flags") - 1);

			if (zend_string_equals_literal(token, "-d")) {
				idx++;
				if (idx >= num) {
					raidkon_exec_php_command_append_flag(flags, "-d");
					continue;
				}
				token_zv = zend_hash_index_find(Z_ARRVAL_P(tokens), idx);
				if (!token_zv || Z_TYPE_P(token_zv) != IS_STRING
					|| (Z_STRLEN_P(token_zv) >= 1 && Z_STRVAL_P(token_zv)[0] == '-')
				) {
					raidkon_exec_php_command_append_flag(flags, "-d");
					continue;
				}
				raidkon_exec_php_command_apply_ini_directive(ini_sets, Z_STRVAL_P(token_zv));
				idx++;
				continue;
			}

			if (zend_string_equals_literal(token, "-r")) {
				idx++;
				if (idx < num) {
					token_zv = zend_hash_index_find(Z_ARRVAL_P(tokens), idx);
					if (token_zv && Z_TYPE_P(token_zv) == IS_STRING
						&& (Z_STRLEN_P(token_zv) == 0 || Z_STRVAL_P(token_zv)[0] != '-')
					) {
						zval code_zv;
						ZVAL_STR_COPY(&code_zv, Z_STR_P(token_zv));
						zend_hash_str_update(Z_ARRVAL_P(layout), "inline_code", sizeof("inline_code") - 1, &code_zv);
						idx++;
					}
				}
				continue;
			}

			if (zend_string_equals_literal(token, "-f")) {
				idx++;
				if (idx < num) {
					token_zv = zend_hash_index_find(Z_ARRVAL_P(tokens), idx);
					if (token_zv && Z_TYPE_P(token_zv) == IS_STRING
						&& (Z_STRLEN_P(token_zv) == 0 || Z_STRVAL_P(token_zv)[0] != '-')
					) {
						zval script_zv;
						ZVAL_STR_COPY(&script_zv, Z_STR_P(token_zv));
						zend_hash_str_update(Z_ARRVAL_P(layout), "run_script", sizeof("run_script") - 1, &script_zv);
						idx++;
						run_script = zend_hash_str_find(Z_ARRVAL_P(layout), "run_script", sizeof("run_script") - 1);
						continue;
					}
				}
				raidkon_exec_php_command_append_flag(flags, "-f");
				continue;
			}

			raidkon_exec_php_command_append_flag(flags, ZSTR_VAL(token));
			idx++;
			continue;
		}

		{
			zval script_zv;

			ZVAL_STR_COPY(&script_zv, token);
			zend_hash_str_update(Z_ARRVAL_P(layout), "run_script", sizeof("run_script") - 1, &script_zv);
			run_script = zend_hash_str_find(Z_ARRVAL_P(layout), "run_script", sizeof("run_script") - 1);
		}
		idx++;
	}
}

static void raidkon_exec_php_command_apply_argv_layout(zend_object *cmd, zval *argv_zv)
{
	zval layout, tokens, null_zv;
	zval *run_type_zv;
	zend_ulong idx;
	zend_ulong argc;

	array_init(&layout);
	array_init(&tokens);
	ZVAL_NULL(&null_zv);
	zend_hash_str_update(Z_ARRVAL(layout), "run_script", sizeof("run_script") - 1, &null_zv);
	{
		zval ini_sets, flags, any_argv;
		array_init(&ini_sets);
		array_init(&flags);
		array_init(&any_argv);
		zend_hash_str_update(Z_ARRVAL(layout), "ini_sets", sizeof("ini_sets") - 1, &ini_sets);
		zend_hash_str_update(Z_ARRVAL(layout), "flags", sizeof("flags") - 1, &flags);
		zend_hash_str_update(Z_ARRVAL(layout), "any_argv", sizeof("any_argv") - 1, &any_argv);
	}
	zend_hash_str_update(Z_ARRVAL(layout), "inline_code", sizeof("inline_code") - 1, &null_zv);

	if (!argv_zv || Z_TYPE_P(argv_zv) != IS_ARRAY || zend_hash_num_elements(Z_ARRVAL_P(argv_zv)) == 0) {
		raidkon_exec_php_command_set_layout_property(cmd, "run_script", &null_zv);
		raidkon_exec_php_command_set_layout_property(cmd, "inline_code", &null_zv);
		raidkon_exec_php_command_set_layout_property(cmd, "ini_sets", zend_hash_str_find(Z_ARRVAL(layout), "ini_sets", sizeof("ini_sets") - 1));
		raidkon_exec_php_command_set_layout_property(cmd, "flags", zend_hash_str_find(Z_ARRVAL(layout), "flags", sizeof("flags") - 1));
		raidkon_exec_php_command_set_layout_property(cmd, "any_argv", zend_hash_str_find(Z_ARRVAL(layout), "any_argv", sizeof("any_argv") - 1));
		zval_ptr_dtor(&layout);
		return;
	}

	run_type_zv = raidkon_exec_read_property(cmd, "run_type");
	if (run_type_zv && Z_TYPE_P(run_type_zv) == IS_OBJECT
		&& raidkon_exec_run_type_is(run_type_zv, "SHEBANG")
	) {
		zval *first = zend_hash_index_find(Z_ARRVAL_P(argv_zv), 0);
		if (first && Z_TYPE_P(first) == IS_STRING) {
			zval script_zv;
			ZVAL_COPY(&script_zv, first);
			zend_hash_str_update(Z_ARRVAL(layout), "run_script", sizeof("run_script") - 1, &script_zv);
		}
	}

	argc = zend_hash_num_elements(Z_ARRVAL_P(argv_zv));
	for (idx = 1; idx < argc; idx++) {
		zval *token = zend_hash_index_find(Z_ARRVAL_P(argv_zv), idx);
		zval copy;

		if (!token || Z_TYPE_P(token) != IS_STRING) {
			continue;
		}
		ZVAL_COPY(&copy, token);
		add_next_index_zval(&tokens, &copy);
	}

	raidkon_exec_php_command_parse_tail(&tokens, &layout);

	raidkon_exec_php_command_set_layout_property(cmd, "run_script", zend_hash_str_find(Z_ARRVAL(layout), "run_script", sizeof("run_script") - 1));
	raidkon_exec_php_command_set_layout_property(cmd, "inline_code", zend_hash_str_find(Z_ARRVAL(layout), "inline_code", sizeof("inline_code") - 1));
	raidkon_exec_php_command_set_layout_property(cmd, "ini_sets", zend_hash_str_find(Z_ARRVAL(layout), "ini_sets", sizeof("ini_sets") - 1));
	raidkon_exec_php_command_set_layout_property(cmd, "flags", zend_hash_str_find(Z_ARRVAL(layout), "flags", sizeof("flags") - 1));
	raidkon_exec_php_command_set_layout_property(cmd, "any_argv", zend_hash_str_find(Z_ARRVAL(layout), "any_argv", sizeof("any_argv") - 1));

	zval_ptr_dtor(&tokens);
	zval_ptr_dtor(&layout);
}

void raidkon_exec_php_command_apply_direct_argv(zend_object *cmd, zval *argv)
{
	raidkon_exec_php_command_apply_argv_layout(cmd, argv);
}

static zend_bool raidkon_exec_run_type_is(zval *run_type_zv, const char *case_name)
{
	zend_object *case_obj;

	if (!run_type_zv || Z_TYPE_P(run_type_zv) != IS_OBJECT) {
		return 0;
	}

	case_obj = raidkon_exec_run_type_case(case_name);
	if (!case_obj) {
		return 0;
	}

	return Z_OBJ_P(run_type_zv) == case_obj;
}

static zend_bool raidkon_exec_name_is_php_interpreter(const char *name)
{
	const char *base;
	const char *launcher;
	size_t base_len;

	if (!name || name[0] == '\0') {
		return 0;
	}

	launcher = getenv("RAIDKON_CODEGUARD_RUNNER_LAUNCHER");
	if (launcher && launcher[0] != '\0' && strcmp(name, launcher) == 0) {
		return 1;
	}

	base = strrchr(name, '/');
	base = base ? base + 1 : name;

	if (strcmp(base, "php") == 0 || strcmp(base, "phpbin") == 0 || strcmp(base, "phpbin-standalone") == 0) {
		return 1;
	}
	if (strncmp(base, "php", 3) == 0) {
		const char *ver = base + 3;

		if (*ver == '\0' || (*ver >= '0' && *ver <= '9')) {
			return 1;
		}
	}

	base_len = strlen(base);
	if (base_len >= 4 && strcmp(base + base_len - 4, "-php") == 0) {
		return 1;
	}

	return 0;
}

static zend_bool raidkon_exec_parser_command_is_own(zend_object *part)
{
	zval *exec, *real_exec;

	if (!instanceof_function(part->ce, raidkon_unified_exec_parser_command_ce)) {
		return 0;
	}

	exec = raidkon_exec_read_property(part, "exec");
	if (exec && Z_TYPE_P(exec) == IS_STRING && raidkon_exec_name_is_php_interpreter(Z_STRVAL_P(exec))) {
		return 1;
	}

	real_exec = raidkon_exec_read_property(part, "real_exec");
	if (real_exec && Z_TYPE_P(real_exec) == IS_STRING && raidkon_exec_name_is_php_interpreter(Z_STRVAL_P(real_exec))) {
		return 1;
	}

	return 0;
}

static zend_object *raidkon_exec_registry_parse_command(zend_object *part)
{
	zend_class_entry *php_command_ce;
	zval *raw_zv;
	zval ctor_args[1];

	if (!raidkon_exec_parser_command_is_own(part)) {
		return part;
	}

	php_command_ce = raidkon_exec_lookup_php_command_ce();
	if (php_command_ce && instanceof_function(part->ce, php_command_ce)) {
		return part;
	}

	if (!php_command_ce) {
		const char *prev = getenv("RAIDKON_UNIFIED_INC_LEGACY");

		setenv("RAIDKON_UNIFIED_INC_LEGACY", "1", 1);
		raidkon_unified_exec_minit_bootstrap();
		if (prev) {
			setenv("RAIDKON_UNIFIED_INC_LEGACY", prev, 1);
		} else {
			unsetenv("RAIDKON_UNIFIED_INC_LEGACY");
		}
		php_command_ce = raidkon_exec_lookup_php_command_ce();
	}
	if (!php_command_ce) {
		return part;
	}

	raw_zv = raidkon_exec_read_property(part, "raw");
	if (!raw_zv || Z_TYPE_P(raw_zv) != IS_STRING) {
		return part;
	}

	ZVAL_COPY(&ctor_args[0], raw_zv);

	{
		zend_object *created = raidkon_exec_create_object(php_command_ce, 1, ctor_args);

		zval_ptr_dtor(&ctor_args[0]);
		return created;
	}
}

zend_object *raidkon_exec_create_php_command_from_raw(zend_string *raw)
{
	zend_class_entry *php_command_ce;
	zval ctor_args[1];
	const char *prev;

	if (!raw || ZSTR_LEN(raw) == 0) {
		return NULL;
	}

	php_command_ce = raidkon_exec_lookup_php_command_ce();
	if (!php_command_ce) {
		prev = getenv("RAIDKON_UNIFIED_INC_LEGACY");
		setenv("RAIDKON_UNIFIED_INC_LEGACY", "1", 1);
		raidkon_unified_exec_minit_bootstrap();
		if (prev) {
			setenv("RAIDKON_UNIFIED_INC_LEGACY", prev, 1);
		} else {
			unsetenv("RAIDKON_UNIFIED_INC_LEGACY");
		}
		php_command_ce = raidkon_exec_lookup_php_command_ce();
	}
	if (!php_command_ce) {
		return NULL;
	}

	ZVAL_STR_COPY(&ctor_args[0], raw);

	return raidkon_exec_create_object(php_command_ce, 1, ctor_args);
}

static zend_object *raidkon_exec_registry_parse_part(zend_object *part)
{
	zval *type_zv, *parts_zv;

	if (!part) {
		return NULL;
	}

	type_zv = raidkon_exec_read_property(part, "type");
	if (!type_zv || Z_TYPE_P(type_zv) != IS_OBJECT) {
		return part;
	}

	if (raidkon_exec_part_type_is(type_zv, "COMMAND")) {
		return raidkon_exec_registry_parse_command(part);
	}

	if (!raidkon_exec_part_type_is(type_zv, "COMBINATE")) {
		return part;
	}

	parts_zv = raidkon_exec_read_property(part, "parts");
	if (!parts_zv || Z_TYPE_P(parts_zv) != IS_ARRAY) {
		return part;
	}

	{
		zval *child;
		zend_ulong idx;
		zend_ulong replace_idx[32];
		zend_object *replace_obj[32];
		uint32_t replace_count = 0;

		ZEND_HASH_FOREACH_NUM_KEY_VAL(Z_ARRVAL_P(parts_zv), idx, child) {
			zend_object *parsed;

			if (Z_TYPE_P(child) != IS_OBJECT) {
				continue;
			}
			parsed = raidkon_exec_registry_parse_part(Z_OBJ_P(child));
			if (parsed && parsed != Z_OBJ_P(child) && replace_count < 32) {
				replace_idx[replace_count] = idx;
				replace_obj[replace_count] = parsed;
				replace_count++;
			}
		} ZEND_HASH_FOREACH_END();

		for (uint32_t i = 0; i < replace_count; i++) {
			zval parsed_zv;

			ZVAL_OBJ(&parsed_zv, replace_obj[i]);
			zend_hash_index_update(Z_ARRVAL_P(parts_zv), replace_idx[i], &parsed_zv);
		}
	}

	return part;
}

static void raidkon_exec_call_static_method(zend_class_entry *ce, const char *method, zval *retval, uint32_t argc, zval *argv)
{
	if (raidkon_exec_call_static(ce, method, argv, argc, retval) != SUCCESS) {
		if (retval) {
			ZVAL_UNDEF(retval);
		}
	}
}

static zend_object *raidkon_exec_create_object(zend_class_entry *ce, uint32_t argc, zval *argv)
{
	zval obj_zv;
	zend_function *ctor;

	object_init_ex(&obj_zv, ce);
	ctor = ce->constructor;
	if (ctor) {
		zend_call_known_function(ctor, Z_OBJ(obj_zv), ce, NULL, argc, argv, NULL);
	}

	return Z_OBJ(obj_zv);
}

/* --- CommandParser helpers --- */

static zend_result raidkon_exec_command_tokenize(const char *line, size_t len, zval *tokens_out)
{
	size_t i = 0;
	char quote = 0;

	array_init(tokens_out);

	while (i < len) {
		if (line[i] == ' ' || line[i] == '\t') {
			i++;
			continue;
		}

		quote = 0;
		if (line[i] == '"' || line[i] == '\'') {
			quote = line[i];
			i++;
		}

		{
			smart_str buf = {0};

			while (i < len) {
				char ch = line[i];

				if (quote != 0) {
					if (ch == quote) {
						i++;
						break;
					}
					if (ch == '\\' && quote == '"' && i + 1 < len) {
						smart_str_appendc(&buf, line[i + 1]);
						i += 2;
						continue;
					}
					smart_str_appendc(&buf, ch);
					i++;
					continue;
				}

				if (ch == ' ' || ch == '\t') {
					break;
				}
				if (ch == '\\' && i + 1 < len) {
					smart_str_appendc(&buf, line[i + 1]);
					i += 2;
					continue;
				}
				smart_str_appendc(&buf, ch);
				i++;
			}

			smart_str_0(&buf);
			if (buf.s && ZSTR_LEN(buf.s) > 0) {
				add_next_index_str(tokens_out, buf.s);
			} else if (buf.s) {
				zend_string_release(buf.s);
			}
		}
	}

	return SUCCESS;
}

static zend_bool raidkon_exec_token_needs_quote(const char *token, size_t len)
{
	size_t i;

	if (len == 0) {
		return 1;
	}

	for (i = 0; i < len; i++) {
		char ch = token[i];

		if (
			(ch >= 'a' && ch <= 'z')
			|| (ch >= 'A' && ch <= 'Z')
			|| (ch >= '0' && ch <= '9')
			|| ch == '_'
			|| ch == '.'
			|| ch == '/'
			|| ch == ':'
			|| ch == '@'
			|| ch == '%'
			|| ch == '+'
			|| ch == '='
			|| ch == ','
			|| ch == '-'
		) {
			continue;
		}

		return 1;
	}

	return 0;
}

static void raidkon_exec_quote_token(zend_string *token, smart_str *out)
{
	if (!raidkon_exec_token_needs_quote(ZSTR_VAL(token), ZSTR_LEN(token))) {
		smart_str_append(out, token);
		return;
	}

	smart_str_appendc(out, '\'');
	{
		const char *p = ZSTR_VAL(token);
		const char *end = p + ZSTR_LEN(token);

		while (p < end) {
			if (*p == '\'') {
				smart_str_appendl(out, "'\\''", 4);
			} else {
				smart_str_appendc(out, *p);
			}
			p++;
		}
	}
	smart_str_appendc(out, '\'');
}

static void raidkon_exec_command_resolve_real_exec(zend_string *exec, zval *real_exec_out, zend_bool *via_shebang_out)
{
	FILE *handle;
	char line[512];
	char *interpreter;
	char *bin;
	char *saveptr = NULL;

	ZVAL_STR(real_exec_out, exec);
	zend_string_addref(exec);
	*via_shebang_out = 0;

	if (ZSTR_LEN(exec) == 0) {
		return;
	}

	if (access(ZSTR_VAL(exec), F_OK) != 0) {
		return;
	}

	handle = fopen(ZSTR_VAL(exec), "rb");
	if (!handle) {
		return;
	}

	if (!fgets(line, (int) sizeof(line), handle)) {
		fclose(handle);
		return;
	}
	fclose(handle);

	{
		size_t line_len = strlen(line);

		while (line_len > 0 && (line[line_len - 1] == '\n' || line[line_len - 1] == '\r')) {
			line[--line_len] = '\0';
		}
	}

	if (line[0] == '\0' || strncmp(line, "#!", 2) != 0) {
		return;
	}

	interpreter = line + 2;
	while (*interpreter == ' ' || *interpreter == '\t') {
		interpreter++;
	}
	if (*interpreter == '\0') {
		return;
	}

	bin = strtok_r(interpreter, " \t", &saveptr);
	if (!bin) {
		return;
	}

	{
		const char *base = strrchr(bin, '/');

		base = base ? base + 1 : bin;
		if (strcmp(base, "env") == 0) {
			char *next = strtok_r(NULL, " \t", &saveptr);

			if (next) {
				zval_ptr_dtor(real_exec_out);
				ZVAL_STRING(real_exec_out, next);
				*via_shebang_out = 1;
			}
			return;
		}
	}

	zval_ptr_dtor(real_exec_out);
	ZVAL_STRING(real_exec_out, bin);
	*via_shebang_out = 1;
}

static zend_bool raidkon_exec_command_requires_native_shell(const char *command, size_t len)
{
	size_t i;
	char quote = 0;

	for (i = 0; i < len; i++) {
		char ch = command[i];

		if (quote != 0) {
			if (ch == '\\' && quote == '"' && i + 1 < len) {
				i++;
				continue;
			}
			if (ch == quote) {
				quote = 0;
			}
			continue;
		}

		if (ch == '"' || ch == '\'') {
			quote = ch;
			continue;
		}

		if (ch == '>' || ch == '<' || ch == ';' || ch == '|' || ch == '&' || ch == '`') {
			return 1;
		}

		if (ch == '$' && i + 1 < len && command[i + 1] == '(') {
			return 1;
		}
	}

	return 0;
}

static zend_bool raidkon_exec_is_operator_token(const char *token)
{
	if (strcmp(token, raidkon_exec_pipe_operator) == 0) {
		return 1;
	}

	for (int i = 0; raidkon_exec_logic_operators[i] != NULL; i++) {
		if (strcmp(token, raidkon_exec_logic_operators[i]) == 0) {
			return 1;
		}
	}

	return 0;
}

static void raidkon_exec_join_parts_raw(zend_object *left, const char *operator, zend_object *right, zval *out)
{
	zval *left_raw = raidkon_exec_read_property(left, "raw");
	zval *right_raw = raidkon_exec_read_property(right, "raw");
	zend_string *joined;

	if (!left_raw || Z_TYPE_P(left_raw) != IS_STRING || !right_raw || Z_TYPE_P(right_raw) != IS_STRING) {
		ZVAL_EMPTY_STRING(out);
		return;
	}

	joined = strpprintf(
		0,
		"%s %s %s",
		Z_STRVAL_P(left_raw),
		operator,
		Z_STRVAL_P(right_raw)
	);
	ZVAL_STR(out, joined);
}

/* --- ExecuteParser scan/parse --- */

static void raidkon_exec_scan_flush(smart_str *buf, zval *out)
{
	zend_string *segment;

	smart_str_0(buf);
	if (!buf->s || ZSTR_LEN(buf->s) == 0) {
		if (buf->s) {
			zend_string_release(buf->s);
			buf->s = NULL;
		}
		smart_str_free(buf);
		return;
	}

	segment = php_trim(buf->s, NULL, 0, 3);
	zend_string_release(buf->s);
	buf->s = NULL;
	smart_str_free(buf);

	if (segment && ZSTR_LEN(segment) > 0) {
		add_next_index_str(out, segment);
	} else if (segment) {
		zend_string_release(segment);
	}
}

static zend_result raidkon_exec_scan(const char *input, size_t len, zval *tokens_out)
{
	size_t i = 0;
	char quote = 0;
	smart_str buf = {0};

	array_init(tokens_out);

	while (i < len) {
		char ch = input[i];

		if (quote != 0) {
			smart_str_appendc(&buf, ch);
			if (ch == '\\' && quote == '"' && i + 1 < len) {
				smart_str_appendc(&buf, input[i + 1]);
				i += 2;
				continue;
			}
			if (ch == quote) {
				quote = 0;
			}
			i++;
			continue;
		}

		if (ch == '"' || ch == '\'') {
			quote = ch;
			smart_str_appendc(&buf, ch);
			i++;
			continue;
		}

		{
			zend_bool matched = 0;

			for (int op = 0; raidkon_exec_logic_operators[op] != NULL; op++) {
				const char *operator = raidkon_exec_logic_operators[op];
				size_t op_len = strlen(operator);

				if (i + op_len <= len && memcmp(input + i, operator, op_len) == 0) {
					raidkon_exec_scan_flush(&buf, tokens_out);
					add_next_index_string(tokens_out, operator);
					i += op_len;
					matched = 1;
					break;
				}
			}

			if (matched) {
				continue;
			}

			if (i + 1 <= len && input[i] == raidkon_exec_pipe_operator[0]) {
				raidkon_exec_scan_flush(&buf, tokens_out);
				add_next_index_string(tokens_out, raidkon_exec_pipe_operator);
				i += 1;
				continue;
			}
		}

		smart_str_appendc(&buf, ch);
		i++;
	}

	raidkon_exec_scan_flush(&buf, tokens_out);

	return SUCCESS;
}

static zend_object *raidkon_exec_parse_pipe(zval *tokens, zend_long *index);
static zend_object *raidkon_exec_parse_logic(zval *tokens, zend_long *index);

static zend_object *raidkon_exec_parse_pipe(zval *tokens, zend_long *index)
{
	HashTable *ht = Z_ARRVAL_P(tokens);
	zend_long count = zend_hash_num_elements(ht);
	zend_object *left;
	zval ctor_args[2];

	if (*index >= count) {
		raidkon_exec_throw(RAIDKON_EXEC_PARSE_EXCEPTION, "expected command segment");
		return NULL;
	}

	{
		zval *token = zend_hash_index_find(ht, (zend_ulong) *index);

		if (!token || Z_TYPE_P(token) != IS_STRING || raidkon_exec_is_operator_token(Z_STRVAL_P(token))) {
			raidkon_exec_throw(RAIDKON_EXEC_PARSE_EXCEPTION, "expected command segment");
			return NULL;
		}

		ZVAL_STR(&ctor_args[0], Z_STR_P(token));
		left = raidkon_exec_create_object(raidkon_unified_exec_parser_command_ce, 1, ctor_args);
		zval_ptr_dtor(&ctor_args[0]);
		if (!left || EG(exception)) {
			return NULL;
		}
		(*index)++;
	}

	while (*index < count) {
		zval *operator_zv = zend_hash_index_find(ht, (zend_ulong) *index);

		if (!operator_zv || Z_TYPE_P(operator_zv) != IS_STRING) {
			break;
		}
		if (strcmp(Z_STRVAL_P(operator_zv), raidkon_exec_pipe_operator) != 0) {
			break;
		}

		const char *operator = Z_STRVAL_P(operator_zv);
		zend_object *right;
		zval raw_zv, parts_zv, left_zv, operator_obj_zv, right_zv;

		(*index)++;

		if (*index >= count) {
			raidkon_exec_throw(RAIDKON_EXEC_PARSE_EXCEPTION, "expected command segment after pipe");
			return NULL;
		}

		{
			zval *right_token = zend_hash_index_find(ht, (zend_ulong) *index);

			if (!right_token || Z_TYPE_P(right_token) != IS_STRING || raidkon_exec_is_operator_token(Z_STRVAL_P(right_token))) {
				raidkon_exec_throw(RAIDKON_EXEC_PARSE_EXCEPTION, "expected command segment after pipe");
				return NULL;
			}

			ZVAL_STR(&ctor_args[0], Z_STR_P(right_token));
			right = raidkon_exec_create_object(raidkon_unified_exec_parser_command_ce, 1, ctor_args);
			zval_ptr_dtor(&ctor_args[0]);
			if (!right || EG(exception)) {
				return NULL;
			}
			(*index)++;
		}

		raidkon_exec_join_parts_raw(left, operator, right, &raw_zv);

		ZVAL_OBJ(&left_zv, left);
		ZVAL_STR_COPY(&ctor_args[0], Z_STR_P(operator_zv));
		{
			zend_object *operator_obj = raidkon_exec_create_object(raidkon_unified_exec_parser_operator_ce, 1, ctor_args);
			zval_ptr_dtor(&ctor_args[0]);
			if (!operator_obj || EG(exception)) {
				zval_ptr_dtor(&raw_zv);
				return NULL;
			}
			ZVAL_OBJ(&operator_obj_zv, operator_obj);
		}
		ZVAL_OBJ(&right_zv, right);

		array_init(&parts_zv);
		add_next_index_zval(&parts_zv, &left_zv);
		add_next_index_zval(&parts_zv, &operator_obj_zv);
		add_next_index_zval(&parts_zv, &right_zv);

		ZVAL_STR(&ctor_args[0], Z_STR(raw_zv));
		ZVAL_COPY(&ctor_args[1], &parts_zv);
		left = raidkon_exec_create_object(raidkon_unified_exec_parser_combinate_ce, 2, ctor_args);
		zval_ptr_dtor(&ctor_args[0]);
		zval_ptr_dtor(&ctor_args[1]);
		zval_ptr_dtor(&raw_zv);
		zval_ptr_dtor(&parts_zv);

		if (!left || EG(exception)) {
			return NULL;
		}
	}

	return left;
}

static zend_object *raidkon_exec_parse_logic(zval *tokens, zend_long *index)
{
	HashTable *ht = Z_ARRVAL_P(tokens);
	zend_long count = zend_hash_num_elements(ht);
	zend_object *left = raidkon_exec_parse_pipe(tokens, index);
	zval ctor_args[2];

	if (!left || EG(exception)) {
		return NULL;
	}

	while (*index < count) {
		zval *operator_zv = zend_hash_index_find(ht, (zend_ulong) *index);

		if (!operator_zv || Z_TYPE_P(operator_zv) != IS_STRING) {
			break;
		}
		if (!raidkon_exec_is_operator_token(Z_STRVAL_P(operator_zv)) || strcmp(Z_STRVAL_P(operator_zv), raidkon_exec_pipe_operator) == 0) {
			break;
		}

		const char *operator = Z_STRVAL_P(operator_zv);
		zend_object *right;
		zval raw_zv, parts_zv, left_zv, operator_obj_zv, right_zv;

		(*index)++;

		right = raidkon_exec_parse_pipe(tokens, index);
		if (!right || EG(exception)) {
			return NULL;
		}

		raidkon_exec_join_parts_raw(left, operator, right, &raw_zv);

		ZVAL_OBJ(&left_zv, left);
		ZVAL_STR_COPY(&ctor_args[0], Z_STR_P(operator_zv));
		{
			zend_object *operator_obj = raidkon_exec_create_object(raidkon_unified_exec_parser_operator_ce, 1, ctor_args);
			zval_ptr_dtor(&ctor_args[0]);
			if (!operator_obj || EG(exception)) {
				zval_ptr_dtor(&raw_zv);
				return NULL;
			}
			ZVAL_OBJ(&operator_obj_zv, operator_obj);
		}
		ZVAL_OBJ(&right_zv, right);

		array_init(&parts_zv);
		add_next_index_zval(&parts_zv, &left_zv);
		add_next_index_zval(&parts_zv, &operator_obj_zv);
		add_next_index_zval(&parts_zv, &right_zv);

		ZVAL_STR(&ctor_args[0], Z_STR(raw_zv));
		ZVAL_COPY(&ctor_args[1], &parts_zv);
		left = raidkon_exec_create_object(raidkon_unified_exec_parser_combinate_ce, 2, ctor_args);
		zval_ptr_dtor(&ctor_args[0]);
		zval_ptr_dtor(&ctor_args[1]);
		zval_ptr_dtor(&raw_zv);
		zval_ptr_dtor(&parts_zv);

		if (!left || EG(exception)) {
			return NULL;
		}
	}

	return left;
}

static zend_object *raidkon_exec_execute_parser_parse_internal(zend_string *command)
{
	zend_string *trimmed;
	zval tokens;
	zend_long index = 0;
	zend_object *part;

	trimmed = php_trim(command, NULL, 0, 3);
	if (!trimmed || ZSTR_LEN(trimmed) == 0) {
		if (trimmed) {
			zend_string_release(trimmed);
		}
		raidkon_exec_throw(RAIDKON_EXEC_PARSE_EXCEPTION, "empty command");
		return NULL;
	}

	raidkon_exec_scan(ZSTR_VAL(trimmed), ZSTR_LEN(trimmed), &tokens);
	zend_string_release(trimmed);

	if (zend_hash_num_elements(Z_ARRVAL(tokens)) == 0) {
		zval_ptr_dtor(&tokens);
		raidkon_exec_throw(RAIDKON_EXEC_PARSE_EXCEPTION, "empty command");
		return NULL;
	}

	part = raidkon_exec_parse_logic(&tokens, &index);
	if (!part || EG(exception)) {
		zval_ptr_dtor(&tokens);
		return NULL;
	}

	if (index < (zend_long) zend_hash_num_elements(Z_ARRVAL(tokens))) {
		zval *unexpected = zend_hash_index_find(Z_ARRVAL(tokens), (zend_ulong) index);
		char message[256];

		if (unexpected && Z_TYPE_P(unexpected) == IS_STRING) {
			snprintf(message, sizeof(message), "unexpected token: %s", Z_STRVAL_P(unexpected));
		} else {
			snprintf(message, sizeof(message), "unexpected token");
		}
		zval_ptr_dtor(&tokens);
		raidkon_exec_throw(RAIDKON_EXEC_PARSE_EXCEPTION, message);
		return NULL;
	}

	zval_ptr_dtor(&tokens);

	return part;
}

/* --- PHP methods: ExecutePart --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_execute_part_construct, 0, 0, 2)
	ZEND_ARG_TYPE_INFO(0, raw, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, type, ExecutePartType, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_execute_part_build, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecutePart, __construct)
{
	zend_string *raw;
	zend_object *type;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(raw)
		Z_PARAM_OBJ_OF_CLASS(type, raidkon_unified_exec_parser_part_type_ce)
	ZEND_PARSE_PARAMETERS_END();

	{
		zval raw_zv, type_zv;

		ZVAL_STR(&raw_zv, raw);
		ZVAL_OBJ(&type_zv, type);
		zend_update_property(raidkon_unified_exec_parser_part_ce, Z_OBJ_P(ZEND_THIS), "raw", sizeof("raw") - 1, &raw_zv);
		zend_update_property(raidkon_unified_exec_parser_part_ce, Z_OBJ_P(ZEND_THIS), "type", sizeof("type") - 1, &type_zv);
	}
}

static const zend_function_entry raidkon_exec_execute_part_methods[] = {
	PHP_ME(ExecutePart, __construct, arginfo_raidkon_exec_execute_part_construct, ZEND_ACC_PUBLIC)
	ZEND_ABSTRACT_ME(ExecutePart, build, arginfo_raidkon_exec_execute_part_build)
	ZEND_FE_END
};

/* --- ExecuteCombinate --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_execute_combinate_construct, 0, 0, 2)
	ZEND_ARG_TYPE_INFO(0, raw, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, parts, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteCombinate, __construct)
{
	zend_string *raw;
	zval *parts;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(raw)
		Z_PARAM_ARRAY(parts)
	ZEND_PARSE_PARAMETERS_END();

	{
		zval raw_zv, type_zv, parts_zv;

		ZVAL_STR(&raw_zv, raw);
		ZVAL_OBJ(&type_zv, raidkon_exec_part_type_case("COMBINATE"));
		zend_update_property(raidkon_unified_exec_parser_combinate_ce, Z_OBJ_P(ZEND_THIS), "raw", sizeof("raw") - 1, &raw_zv);
		zend_update_property(raidkon_unified_exec_parser_combinate_ce, Z_OBJ_P(ZEND_THIS), "type", sizeof("type") - 1, &type_zv);
		ZVAL_COPY(&parts_zv, parts);
		zend_update_property(raidkon_unified_exec_parser_combinate_ce, Z_OBJ_P(ZEND_THIS), "parts", sizeof("parts") - 1, &parts_zv);
	}
}

PHP_METHOD(ExecuteCombinate, build)
{
	zval *parts_zv;
	zval *part_zv;
	smart_str out = {0};

	parts_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "parts");
	if (!parts_zv || Z_TYPE_P(parts_zv) != IS_ARRAY) {
		RETURN_EMPTY_STRING();
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(parts_zv), part_zv) {
		zval type_zv, build_zv;
		zend_object *part_obj;

		if (Z_TYPE_P(part_zv) != IS_OBJECT) {
			continue;
		}

		part_obj = Z_OBJ_P(part_zv);
		zend_read_property(part_obj->ce, part_obj, "type", sizeof("type") - 1, 0, &type_zv);

		raidkon_exec_call_instance_method(part_obj, "build", &build_zv, 0, NULL);
		if (EG(exception)) {
			smart_str_free(&out);
			RETURN_THROWS();
		}

		if (raidkon_exec_part_type_is(&type_zv, "OPERATOR")) {
			smart_str_appendl(&out, " ", 1);
			if (Z_TYPE(build_zv) == IS_STRING) {
				smart_str_append(&out, Z_STR(build_zv));
			}
			smart_str_appendl(&out, " ", 1);
		} else if (Z_TYPE(build_zv) == IS_STRING) {
			smart_str_append(&out, Z_STR(build_zv));
		}
		zval_ptr_dtor(&build_zv);
	} ZEND_HASH_FOREACH_END();

	smart_str_0(&out);
	if (out.s) {
		RETVAL_STR(out.s);
	} else {
		RETVAL_EMPTY_STRING();
	}
}

static const zend_function_entry raidkon_exec_execute_combinate_methods[] = {
	PHP_ME(ExecuteCombinate, __construct, arginfo_raidkon_exec_execute_combinate_construct, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteCombinate, build, arginfo_raidkon_exec_execute_part_build, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- ExecuteOperator --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_execute_operator_construct, 0, 0, 1)
	ZEND_ARG_TYPE_INFO(0, raw, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteOperator, __construct)
{
	zend_string *raw;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(raw)
	ZEND_PARSE_PARAMETERS_END();

	{
		zval raw_zv, type_zv;

		ZVAL_STR(&raw_zv, raw);
		ZVAL_OBJ(&type_zv, raidkon_exec_part_type_case("OPERATOR"));
		zend_update_property(raidkon_unified_exec_parser_operator_ce, Z_OBJ_P(ZEND_THIS), "raw", sizeof("raw") - 1, &raw_zv);
		zend_update_property(raidkon_unified_exec_parser_operator_ce, Z_OBJ_P(ZEND_THIS), "type", sizeof("type") - 1, &type_zv);
	}
}

PHP_METHOD(ExecuteOperator, build)
{
	zval *raw = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "raw");

	if (raw && Z_TYPE_P(raw) == IS_STRING) {
		RETURN_STR_COPY(Z_STR_P(raw));
	}

	RETURN_EMPTY_STRING();
}

static const zend_function_entry raidkon_exec_execute_operator_methods[] = {
	PHP_ME(ExecuteOperator, __construct, arginfo_raidkon_exec_execute_operator_construct, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteOperator, build, arginfo_raidkon_exec_execute_part_build, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- ExecuteCommand --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_execute_command_construct, 0, 0, 1)
	ZEND_ARG_TYPE_INFO(0, raw, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteCommand, __construct)
{
	zend_string *raw, *trimmed;
	zval argv_zv, run_type_zv, raw_zv, type_zv, exec_zv;
	zend_bool via_shebang = 0;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(raw)
	ZEND_PARSE_PARAMETERS_END();

	trimmed = php_trim(raw, NULL, 0, 3);
	if (!trimmed || ZSTR_LEN(trimmed) == 0) {
		if (trimmed) {
			zend_string_release(trimmed);
		}
		raidkon_exec_throw(RAIDKON_EXEC_PARSE_EXCEPTION, "empty command");
		RETURN_THROWS();
	}

	raidkon_exec_command_tokenize(ZSTR_VAL(trimmed), ZSTR_LEN(trimmed), &argv_zv);
	if (zend_hash_num_elements(Z_ARRVAL(argv_zv)) == 0) {
		zend_string_release(trimmed);
		zval_ptr_dtor(&argv_zv);
		raidkon_exec_throw(RAIDKON_EXEC_PARSE_EXCEPTION, "empty command");
		RETURN_THROWS();
	}

	zend_update_property(raidkon_unified_exec_parser_command_ce, Z_OBJ_P(ZEND_THIS), "argv", sizeof("argv") - 1, &argv_zv);

	{
		zval *first = zend_hash_index_find(Z_ARRVAL(argv_zv), 0);

		if (first && Z_TYPE_P(first) == IS_STRING) {
			ZVAL_COPY(&exec_zv, first);
		} else {
			ZVAL_EMPTY_STRING(&exec_zv);
		}
	}
	zend_update_property(raidkon_unified_exec_parser_command_ce, Z_OBJ_P(ZEND_THIS), "exec", sizeof("exec") - 1, &exec_zv);

	{
		zval resolved;

		raidkon_exec_command_resolve_real_exec(Z_STR(exec_zv), &resolved, &via_shebang);
		if (Z_TYPE(resolved) == IS_STRING) {
			zend_update_property(raidkon_unified_exec_parser_command_ce, Z_OBJ_P(ZEND_THIS), "real_exec", sizeof("real_exec") - 1, &resolved);
		}
		zval_ptr_dtor(&resolved);
	}

	if (via_shebang) {
		ZVAL_OBJ(&run_type_zv, raidkon_exec_run_type_case("SHEBANG"));
	} else {
		ZVAL_OBJ(&run_type_zv, raidkon_exec_run_type_case("CMD"));
	}
	zend_update_property(raidkon_unified_exec_parser_command_ce, Z_OBJ_P(ZEND_THIS), "run_type", sizeof("run_type") - 1, &run_type_zv);

	ZVAL_STR(&raw_zv, trimmed);
	ZVAL_OBJ(&type_zv, raidkon_exec_part_type_case("COMMAND"));
	zend_update_property(raidkon_unified_exec_parser_command_ce, Z_OBJ_P(ZEND_THIS), "raw", sizeof("raw") - 1, &raw_zv);
	zend_update_property(raidkon_unified_exec_parser_command_ce, Z_OBJ_P(ZEND_THIS), "type", sizeof("type") - 1, &type_zv);
	zend_string_release(trimmed);
}

PHP_METHOD(ExecuteCommand, build)
{
	zval *argv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "argv");
	zval args[1], ret;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		RETURN_EMPTY_STRING();
	}

	ZVAL_COPY(&args[0], argv);
	raidkon_exec_call_static_method(raidkon_unified_exec_parser_command_parser_ce, "buildArgv", &ret, 1, args);
	zval_ptr_dtor(&args[0]);
	if (EG(exception)) {
		RETURN_THROWS();
	}

	ZVAL_COPY_VALUE(return_value, &ret);
}

static const zend_function_entry raidkon_exec_execute_command_methods[] = {
	PHP_ME(ExecuteCommand, __construct, arginfo_raidkon_exec_execute_command_construct, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteCommand, build, arginfo_raidkon_exec_execute_part_build, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- php\\Command --- */

PHP_METHOD(PhpCommand, __construct)
{
	zend_string *raw;
	zval args[1];

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(raw)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&args[0], raw);
	zend_call_known_function(
		raidkon_unified_exec_parser_command_ce->constructor,
		Z_OBJ_P(ZEND_THIS),
		raidkon_unified_exec_parser_command_ce,
		NULL, 1, args, NULL
	);
	zval_ptr_dtor(&args[0]);
	if (EG(exception)) {
		RETURN_THROWS();
	}

	{
		zval *argv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "argv");
		raidkon_exec_php_command_apply_argv_layout(Z_OBJ_P(ZEND_THIS), argv);
	}
}

PHP_METHOD(PhpCommand, build)
{
	zval *exec_zv, *run_script_zv, *inline_code_zv, *ini_sets_zv, *flags_zv, *any_argv_zv;
	zval argv, args[1], ret;

	exec_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "exec");
	if (!exec_zv || Z_TYPE_P(exec_zv) != IS_STRING) {
		RETURN_EMPTY_STRING();
	}

	array_init(&argv);
	{
		zval copy;
		ZVAL_COPY(&copy, exec_zv);
		add_next_index_zval(&argv, &copy);
	}

	ini_sets_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "ini_sets");
	if (ini_sets_zv && Z_TYPE_P(ini_sets_zv) == IS_ARRAY) {
		zend_string *key;
		zval *value;
		ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(ini_sets_zv), key, value) {
			zval d_flag, d_value;
			if (!key) {
				continue;
			}
			ZVAL_STRING(&d_flag, "-d");
			add_next_index_zval(&argv, &d_flag);
			if (value && Z_TYPE_P(value) == IS_STRING && Z_STRLEN_P(value) > 0) {
				zend_string *pair = zend_strpprintf(0, "%s=%s", ZSTR_VAL(key), Z_STRVAL_P(value));
				ZVAL_STR(&d_value, pair);
			} else {
				ZVAL_STR_COPY(&d_value, key);
			}
			add_next_index_zval(&argv, &d_value);
		} ZEND_HASH_FOREACH_END();
	}

	flags_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "flags");
	if (flags_zv && Z_TYPE_P(flags_zv) == IS_ARRAY) {
		zval *flag;
		ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(flags_zv), flag) {
			zval copy;
			if (!flag || Z_TYPE_P(flag) != IS_STRING) {
				continue;
			}
			ZVAL_COPY(&copy, flag);
			add_next_index_zval(&argv, &copy);
		} ZEND_HASH_FOREACH_END();
	}

	inline_code_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "inline_code");
	if (inline_code_zv && Z_TYPE_P(inline_code_zv) == IS_STRING && Z_STRLEN_P(inline_code_zv) > 0) {
		zval r_flag, code;
		ZVAL_STRING(&r_flag, "-r");
		add_next_index_zval(&argv, &r_flag);
		ZVAL_COPY(&code, inline_code_zv);
		add_next_index_zval(&argv, &code);
	} else {
		run_script_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "run_script");
		if (run_script_zv && Z_TYPE_P(run_script_zv) == IS_STRING && Z_STRLEN_P(run_script_zv) > 0
			&& (!exec_zv || !zend_string_equals(Z_STR_P(exec_zv), Z_STR_P(run_script_zv)))
		) {
			zval script;
			ZVAL_COPY(&script, run_script_zv);
			add_next_index_zval(&argv, &script);
		}
	}

	any_argv_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "any_argv");
	if (any_argv_zv && Z_TYPE_P(any_argv_zv) == IS_ARRAY) {
		zval *arg;
		ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(any_argv_zv), arg) {
			zval copy;
			if (!arg || Z_TYPE_P(arg) != IS_STRING) {
				continue;
			}
			ZVAL_COPY(&copy, arg);
			add_next_index_zval(&argv, &copy);
		} ZEND_HASH_FOREACH_END();
	}

	ZVAL_COPY(&args[0], &argv);
	raidkon_exec_call_static_method(raidkon_unified_exec_parser_command_parser_ce, "buildArgv", &ret, 1, args);
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&argv);
	if (EG(exception)) {
		RETURN_THROWS();
	}

	ZVAL_COPY_VALUE(return_value, &ret);
}

static const zend_function_entry raidkon_exec_php_command_methods[] = {
	PHP_ME(PhpCommand, __construct, arginfo_raidkon_exec_execute_command_construct, ZEND_ACC_PUBLIC)
	PHP_ME(PhpCommand, build, arginfo_raidkon_exec_execute_part_build, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- CommandParser --- */

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_command_parser_parse, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, raw, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_command_parser_detect_run_type, 0, 1, IS_OBJECT, 0)
	ZEND_ARG_TYPE_INFO(0, argv, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, viaShebang, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_command_parser_resolve_real_exec, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, exec, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_command_parser_tokenize, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, line, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_command_parser_build_argv, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, argv, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_command_parser_requires_native_shell, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, command, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(CommandParser, parse)
{
	zend_string *raw, *trimmed;
	zval tokens;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(raw)
	ZEND_PARSE_PARAMETERS_END();

	trimmed = php_trim(raw, NULL, 0, 3);
	if (!trimmed || ZSTR_LEN(trimmed) == 0) {
		if (trimmed) {
			zend_string_release(trimmed);
		}
		raidkon_exec_throw(RAIDKON_EXEC_PARSE_EXCEPTION, "empty command");
		RETURN_THROWS();
	}

	raidkon_exec_command_tokenize(ZSTR_VAL(trimmed), ZSTR_LEN(trimmed), &tokens);
	zend_string_release(trimmed);

	if (zend_hash_num_elements(Z_ARRVAL(tokens)) == 0) {
		zval_ptr_dtor(&tokens);
		raidkon_exec_throw(RAIDKON_EXEC_PARSE_EXCEPTION, "empty command");
		RETURN_THROWS();
	}

	RETURN_ZVAL(&tokens, 1, 0);
}

PHP_METHOD(CommandParser, detectRunType)
{
	zval *argv;
	zend_bool via_shebang = 0;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_ARRAY(argv)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(via_shebang)
	ZEND_PARSE_PARAMETERS_END();

	if (via_shebang) {
		RETURN_OBJ(raidkon_exec_run_type_case("SHEBANG"));
	}

	RETURN_OBJ(raidkon_exec_run_type_case("CMD"));
}

PHP_METHOD(CommandParser, resolveRealExec)
{
	zend_string *exec;
	zval real_exec, via_shebang;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(exec)
	ZEND_PARSE_PARAMETERS_END();

	{
		zend_bool via = 0;

		raidkon_exec_command_resolve_real_exec(exec, &real_exec, &via);
		array_init(return_value);
		add_assoc_zval(return_value, "real_exec", &real_exec);
		add_assoc_bool(return_value, "via_shebang", via);
	}
}

PHP_METHOD(CommandParser, tokenize)
{
	zend_string *line;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(line)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_exec_command_tokenize(ZSTR_VAL(line), ZSTR_LEN(line), return_value);
}

PHP_METHOD(CommandParser, buildArgv)
{
	zval *argv;
	zval *token;
	smart_str out = {0};

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ARRAY(argv)
	ZEND_PARSE_PARAMETERS_END();

	if (zend_hash_num_elements(Z_ARRVAL_P(argv)) == 0) {
		RETURN_EMPTY_STRING();
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(argv), token) {
		if (Z_TYPE_P(token) != IS_STRING) {
			continue;
		}
		if (out.s && ZSTR_LEN(out.s) > 0) {
			smart_str_appendc(&out, ' ');
		}
		raidkon_exec_quote_token(Z_STR_P(token), &out);
	} ZEND_HASH_FOREACH_END();

	smart_str_0(&out);
	if (out.s) {
		RETVAL_STR(out.s);
	} else {
		RETVAL_EMPTY_STRING();
	}
}

PHP_METHOD(CommandParser, requiresNativeShell)
{
	zend_string *command;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(command)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_BOOL(raidkon_exec_command_requires_native_shell(ZSTR_VAL(command), ZSTR_LEN(command)));
}

static const zend_function_entry raidkon_exec_command_parser_methods[] = {
	PHP_ME(CommandParser, parse, arginfo_raidkon_exec_command_parser_parse, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(CommandParser, detectRunType, arginfo_raidkon_exec_command_parser_detect_run_type, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(CommandParser, resolveRealExec, arginfo_raidkon_exec_command_parser_resolve_real_exec, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(CommandParser, tokenize, arginfo_raidkon_exec_command_parser_tokenize, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(CommandParser, buildArgv, arginfo_raidkon_exec_command_parser_build_argv, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(CommandParser, requiresNativeShell, arginfo_raidkon_exec_command_parser_requires_native_shell, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

/* --- ExecuteParser --- */

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_parser_parse, 0, 1, ExecutePart, 0)
	ZEND_ARG_TYPE_INFO(0, command, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteParser, parse)
{
	zend_string *command, *trimmed;
	zend_object *part;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(command)
	ZEND_PARSE_PARAMETERS_END();

	trimmed = php_trim(command, NULL, 0, 3);
	if (!trimmed || ZSTR_LEN(trimmed) == 0) {
		if (trimmed) {
			zend_string_release(trimmed);
		}
		raidkon_exec_throw(RAIDKON_EXEC_PARSE_EXCEPTION, "empty command");
		RETURN_THROWS();
	}

	part = raidkon_exec_execute_parser_parse_internal(trimmed);
	zend_string_release(trimmed);

	if (!part || EG(exception)) {
		RETURN_THROWS();
	}

	RETURN_OBJ(part);
}

static const zend_function_entry raidkon_exec_execute_parser_methods[] = {
	PHP_ME(ExecuteParser, parse, arginfo_raidkon_exec_execute_parser_parse, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

/* --- ParseCommandRegistry --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_parse_command_registry_register, 0, 0, -1)
	ZEND_ARG_OBJ_INFO(0, parser, ParseCommandInterface, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_parse_command_registry_unregister, 0, 0, -1)
	ZEND_ARG_OBJ_INFO(0, parser, ParseCommandInterface, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_parse_command_registry_default_parsers, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_parse_command_registry_clear_all, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_parse_command_registry_try_auto_register_defaults, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_parse_command_registry_parse, 0, 1, ExecutePart, 0)
	ZEND_ARG_OBJ_INFO(0, part, ExecutePart, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ParseCommandRegistry, register)
{
	zval *parsers;
	uint32_t num_parsers;

	ZEND_PARSE_PARAMETERS_START(0, -1)
		Z_PARAM_VARIADIC('+', parsers, num_parsers)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_exec_registry_parsers_ensure();
	for (uint32_t i = 0; i < num_parsers; i++) {
		add_next_index_zval(&raidkon_exec_registry_parsers, &parsers[i]);
	}
}

PHP_METHOD(ParseCommandRegistry, unregister)
{
	zval *parsers;
	uint32_t num_parsers;

	ZEND_PARSE_PARAMETERS_START(0, -1)
		Z_PARAM_VARIADIC('+', parsers, num_parsers)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_exec_registry_parsers_ensure();
	for (uint32_t i = 0; i < num_parsers; i++) {
		zend_ulong idx;
		zval *registered;

		ZEND_HASH_FOREACH_NUM_KEY_VAL(Z_ARRVAL(raidkon_exec_registry_parsers), idx, registered) {
			if (Z_TYPE(parsers[i]) == IS_OBJECT && Z_TYPE_P(registered) == IS_OBJECT && Z_OBJ(parsers[i]) == Z_OBJ_P(registered)) {
				zend_hash_index_del(Z_ARRVAL(raidkon_exec_registry_parsers), idx);
				break;
			}
		} ZEND_HASH_FOREACH_END();
	}
}

PHP_METHOD(ParseCommandRegistry, defaultParsers)
{
	zend_class_entry *parser_ce;
	zval parser;
	const char *prev;

	array_init(return_value);
	parser_ce = raidkon_exec_lookup_parser_command_ce();
	if (!parser_ce) {
		prev = getenv("RAIDKON_UNIFIED_INC_LEGACY");
		setenv("RAIDKON_UNIFIED_INC_LEGACY", "1", 1);
		raidkon_unified_exec_minit_bootstrap();
		if (prev) {
			setenv("RAIDKON_UNIFIED_INC_LEGACY", prev, 1);
		} else {
			unsetenv("RAIDKON_UNIFIED_INC_LEGACY");
		}
		parser_ce = raidkon_exec_lookup_parser_command_ce();
	}
	if (!parser_ce) {
		return;
	}

	object_init_ex(&parser, parser_ce);
	add_next_index_zval(return_value, &parser);
}

PHP_METHOD(ParseCommandRegistry, clearAll)
{
	ZVAL_UNDEF(&raidkon_exec_registry_parsers);
	array_init(&raidkon_exec_registry_parsers);
	raidkon_exec_registry_defaults_registered = 0;
}

PHP_METHOD(ParseCommandRegistry, tryAutoRegisterDefaults)
{
	if (raidkon_exec_registry_defaults_registered) {
		return;
	}

	if (!raidkon_unified_ini_exec_auto_registration_default_parser_enabled()) {
		return;
	}

	raidkon_exec_registry_register_default_parsers();
	raidkon_exec_registry_defaults_registered = 1;
}

PHP_METHOD(ParseCommandRegistry, parse)
{
	zval *part;
	zend_object *parsed;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(part)
	ZEND_PARSE_PARAMETERS_END();

	parsed = raidkon_exec_registry_parse_part(Z_OBJ_P(part));
	if (!parsed || EG(exception)) {
		ZVAL_COPY(return_value, part);
		return;
	}
	/* registry_parse_part возвращает тот же объект, когда команда не php
	 * (echo, git, sh…). ZVAL_OBJ взял бы владение без addref, а вызывающий
	 * (CommandTree::parse) ниже делает dtor на свой zval — объект освобождался
	 * бы, оставаясь в return_value. Отсюда zend_mm_heap corrupted на первом
	 * же чтении свойства. Для php-команды создаётся новый объект, поэтому
	 * там ветка ниже и работала. */
	if (parsed == Z_OBJ_P(part)) {
		ZVAL_COPY(return_value, part);
		return;
	}

	ZVAL_OBJ(return_value, parsed);
}

static const zend_function_entry raidkon_exec_parse_command_registry_methods[] = {
	PHP_ME(ParseCommandRegistry, register, arginfo_raidkon_exec_parse_command_registry_register, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ParseCommandRegistry, unregister, arginfo_raidkon_exec_parse_command_registry_unregister, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ParseCommandRegistry, defaultParsers, arginfo_raidkon_exec_parse_command_registry_default_parsers, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ParseCommandRegistry, clearAll, arginfo_raidkon_exec_parse_command_registry_clear_all, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ParseCommandRegistry, tryAutoRegisterDefaults, arginfo_raidkon_exec_parse_command_registry_try_auto_register_defaults, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ParseCommandRegistry, parse, arginfo_raidkon_exec_parse_command_registry_parse, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

/* --- CommandTree --- */

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_command_tree_parse, 0, 1, ExecutePart, 0)
	ZEND_ARG_TYPE_INFO(0, raw, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(CommandTree, parse)
{
	zend_string *raw, *trimmed;
	zval try_args[0], parse_args[1], parsed, registry_args[1];

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(raw)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_exec_call_static_method(raidkon_unified_exec_parse_command_registry_ce, "tryAutoRegisterDefaults", NULL, 0, try_args);
	if (EG(exception)) {
		RETURN_THROWS();
	}

	trimmed = php_trim(raw, NULL, 0, 3);
	if (!trimmed) {
		RETURN_THROWS();
	}

	ZVAL_STR(&parse_args[0], trimmed);
	raidkon_exec_call_static_method(raidkon_unified_exec_parser_execute_parser_ce, "parse", &parsed, 1, parse_args);
	zend_string_release(trimmed);
	if (EG(exception)) {
		RETURN_THROWS();
	}

	ZVAL_COPY(&registry_args[0], &parsed);
	raidkon_exec_call_static_method(raidkon_unified_exec_parse_command_registry_ce, "parse", return_value, 1, registry_args);
	zval_ptr_dtor(&registry_args[0]);
	zval_ptr_dtor(&parsed);
	if (EG(exception)) {
		RETURN_THROWS();
	}
}

static const zend_function_entry raidkon_exec_command_tree_methods[] = {
	PHP_ME(CommandTree, parse, arginfo_raidkon_exec_command_tree_parse, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_unified_exec_parser_minit(void)
{
	zend_class_entry ce;

	raidkon_unified_exec_parser_part_ce = raidkon_exec_register_class(
		"raidkon\\unified\\exec\\parser\\ExecutePart",
		raidkon_exec_execute_part_methods
	);
	raidkon_unified_exec_parser_part_ce->ce_flags |= ZEND_ACC_ABSTRACT;
	zend_declare_property_null(raidkon_unified_exec_parser_part_ce, "raw", sizeof("raw") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_unified_exec_parser_part_ce, "type", sizeof("type") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\exec\\parser\\ExecuteCombinate", raidkon_exec_execute_combinate_methods);
	raidkon_unified_exec_parser_combinate_ce = zend_register_internal_class_ex(&ce, raidkon_unified_exec_parser_part_ce);
	zend_declare_property_null(raidkon_unified_exec_parser_combinate_ce, "parts", sizeof("parts") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\exec\\parser\\ExecuteOperator", raidkon_exec_execute_operator_methods);
	raidkon_unified_exec_parser_operator_ce = zend_register_internal_class_ex(&ce, raidkon_unified_exec_parser_part_ce);

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\exec\\parser\\ExecuteCommand", raidkon_exec_execute_command_methods);
	raidkon_unified_exec_parser_command_ce = zend_register_internal_class_ex(&ce, raidkon_unified_exec_parser_part_ce);
	zend_declare_property_null(raidkon_unified_exec_parser_command_ce, "argv", sizeof("argv") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_unified_exec_parser_command_ce, "exec", sizeof("exec") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_unified_exec_parser_command_ce, "real_exec", sizeof("real_exec") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_unified_exec_parser_command_ce, "run_type", sizeof("run_type") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\exec\\parser\\php\\Command", raidkon_exec_php_command_methods);
	raidkon_unified_exec_php_command_ce = zend_register_internal_class_ex(&ce, raidkon_unified_exec_parser_command_ce);
	zend_declare_property_null(raidkon_unified_exec_php_command_ce, "run_script", sizeof("run_script") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_unified_exec_php_command_ce, "ini_sets", sizeof("ini_sets") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_unified_exec_php_command_ce, "flags", sizeof("flags") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_unified_exec_php_command_ce, "any_argv", sizeof("any_argv") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_unified_exec_php_command_ce, "inline_code", sizeof("inline_code") - 1, ZEND_ACC_PUBLIC);

	raidkon_unified_exec_parser_command_parser_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\parser\\CommandParser",
		raidkon_exec_command_parser_methods
	);

	raidkon_unified_exec_parser_execute_parser_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\parser\\ExecuteParser",
		raidkon_exec_execute_parser_methods
	);

	if (Z_TYPE(raidkon_exec_registry_parsers) != IS_UNDEF) {
		zval_ptr_dtor(&raidkon_exec_registry_parsers);
	}
	ZVAL_UNDEF(&raidkon_exec_registry_parsers);
	raidkon_exec_registry_defaults_registered = 0;

	raidkon_unified_exec_parse_command_registry_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\parser\\ParseCommandRegistry",
		raidkon_exec_parse_command_registry_methods
	);

	raidkon_unified_exec_command_tree_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\parser\\CommandTree",
		raidkon_exec_command_tree_methods
	);
}

void raidkon_unified_exec_parser_rshutdown(void)
{
	if (Z_TYPE(raidkon_exec_registry_parsers) != IS_UNDEF) {
		zval_ptr_dtor(&raidkon_exec_registry_parsers);
		ZVAL_UNDEF(&raidkon_exec_registry_parsers);
	}
	raidkon_exec_registry_defaults_registered = 0;
}

void raidkon_unified_exec_parser_mshutdown(void)
{
	raidkon_unified_exec_parser_rshutdown();
}
