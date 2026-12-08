/*
 * Перехват internal PHP exec-функций и переадресация в polyfill\exec\{func}.
 *
 * На MINIT handler каждой функции из exec_manifest.h заменяется на обёртку,
 * которая упаковывает аргументы в массив и вызывает polyfill\exec\{func}().
 * Если polyfill вернул FAILURE (класс не загружен, исключение), выполняется
 * fallback на сохранённый оригинальный handler.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "exec_internal.h"
#include "exec_helpers.h"
#include "exec_manifest.h"
#include "exec_polyfill_func.h"
#include "process_resource.h"
#include "../fs/api.h"

#include <string.h>

#define RAIDKON_OVERRIDE_ORIG_EXTERN(name) extern zif_handler raidkon_unified_orig_##name;
RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS(RAIDKON_OVERRIDE_ORIG_EXTERN)
#undef RAIDKON_OVERRIDE_ORIG_EXTERN

/*
 * Подменяет zif_handler internal-функции в CG(function_table).
 * Оригинал сохраняется в *orig_storage для последующего restore и native_call.
 */
static void raidkon_unified_exec_override_internal_handler(
	const char *name,
	size_t name_len,
	zif_handler replacement,
	zif_handler *orig_storage
)
{
	zend_function *func = zend_hash_str_find_ptr(CG(function_table), name, name_len);

	if (!func || func->type != ZEND_INTERNAL_FUNCTION || !orig_storage) {
		return;
	}

	*orig_storage = func->internal_function.handler;
	func->internal_function.handler = replacement;
}

/* Восстанавливает handler, сохранённый при override_internal_handler. */
static void raidkon_unified_exec_restore_internal_handler(
	const char *name,
	size_t name_len,
	zif_handler orig_handler
)
{
	zend_function *func;

	if (!orig_handler) {
		return;
	}

	func = zend_hash_str_find_ptr(CG(function_table), name, name_len);
	if (func && func->type == ZEND_INTERNAL_FUNCTION) {
		func->internal_function.handler = orig_handler;
	}
}

/*
 * Общий обработчик для всех перехваченных функций: собирает ZEND_CALL_ARG
 * в индексированный массив и делегирует в invoke_meta_forward_args.
 */
static bool raidkon_unified_exec_override_is_embed_host(void)
{
	const char *embed = getenv("EMBED_UFSR_PATH");

	return embed && embed[0] != '\0';
}

static void raidkon_unified_exec_proc_open_apply_quiet_ini(
	INTERNAL_FUNCTION_PARAMETERS,
	uint32_t num_args
)
{
	zval *command_arg = ZEND_CALL_ARG(execute_data, 1);
	zval *descriptor_arg = num_args >= 2 ? ZEND_CALL_ARG(execute_data, 2) : NULL;

	if (!command_arg || !descriptor_arg) {
		return;
	}
	if (Z_TYPE_P(command_arg) == IS_ARRAY
		&& raidkon_exec_proc_open_should_quiet_stdin_job(command_arg, descriptor_arg)
	) {
		zval command_work;

		ZVAL_COPY(&command_work, command_arg);
		if (raidkon_exec_inject_proc_quiet_ini(&command_work)) {
			zval_ptr_dtor(command_arg);
			ZVAL_COPY_VALUE(command_arg, &command_work);
		} else {
			zval_ptr_dtor(&command_work);
		}
	} else if (Z_TYPE_P(command_arg) == IS_STRING
		&& raidkon_exec_proc_open_should_quiet_stdin_command(command_arg, descriptor_arg)
	) {
		zval argv_from_string;

		if (raidkon_exec_tokenize_proc_command_string(Z_STR_P(command_arg), &argv_from_string)
			&& raidkon_exec_inject_proc_quiet_ini(&argv_from_string)
		) {
			zval_ptr_dtor(command_arg);
			ZVAL_COPY_VALUE(command_arg, &argv_from_string);
		} else {
			zval_ptr_dtor(&argv_from_string);
		}
	}
}

static void raidkon_unified_exec_proc_open_passthrough_orig(
	INTERNAL_FUNCTION_PARAMETERS,
	zif_handler orig_handler
)
{
	uint32_t num_args = ZEND_NUM_ARGS();

	if (num_args >= 4 && orig_handler) {
		zval *cwd_arg = ZEND_CALL_ARG(execute_data, 4);

		if (raidkon_exec_proc_open_cwd_is_virtual_mount(cwd_arg)) {
			zval saved;

			ZVAL_COPY(&saved, cwd_arg);
			ZVAL_NULL(cwd_arg);
			orig_handler(INTERNAL_FUNCTION_PARAM_PASSTHRU);
			zval_ptr_dtor(cwd_arg);
			ZVAL_COPY(cwd_arg, &saved);
			zval_ptr_dtor(&saved);
			return;
		}
	}

	if (orig_handler) {
		orig_handler(INTERNAL_FUNCTION_PARAM_PASSTHRU);
		return;
	}

	RETURN_FALSE;
}

static void raidkon_unified_exec_proc_close_passthrough_orig(
	INTERNAL_FUNCTION_PARAMETERS,
	zif_handler orig_handler
)
{
	if (orig_handler) {
		orig_handler(INTERNAL_FUNCTION_PARAM_PASSTHRU);
	} else {
		RETURN_LONG(-1);
	}
	if (!raidkon_unified_exec_override_is_embed_host()) {
		raidkon_exec_after_native_subprocess_close();
	}
}

static void raidkon_unified_exec_null_closed_process_arg(zval *process)
{
	if (!process || Z_TYPE_P(process) == IS_NULL) {
		return;
	}

	/* Do not dtor: unified destroy may have already list_closed this handle. */
	ZVAL_NULL(process);
}

static void raidkon_unified_exec_manifest_dispatch(
	INTERNAL_FUNCTION_PARAMETERS,
	const char *internal,
	zif_handler orig_handler
)
{
	uint32_t num_args = ZEND_NUM_ARGS();

	if (strcmp(internal, "proc_open") == 0
		&& getenv("RCG_EMBED_PROC_DIAG")
		&& strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0
	) {
		fprintf(stderr, "[embed] proc_open override enter embed_host=%d\n",
			raidkon_unified_exec_override_is_embed_host());
	}

	if (num_args >= 1) {
		zval *arg1 = ZEND_CALL_ARG(execute_data, 1);

		if (arg1 && raidkon_unified_process_resource_is(arg1)) {
			if (strcmp(internal, "proc_get_status") == 0) {
				raidkon_exec_dispatch_proc_get_status_zval(arg1, return_value);
				return;
			}
			if (strcmp(internal, "proc_close") == 0) {
				if (raidkon_unified_exec_forward_proc_close(arg1, return_value) == SUCCESS) {
					raidkon_unified_exec_null_closed_process_arg(arg1);
					return;
				}
				if (EG(exception)) {
					RETURN_THROWS();
				}
				/* Polyfill missing: fall through to manifest / orig below. */
			} else if (strcmp(internal, "proc_terminate") == 0) {
				zval php_args;

				array_init(&php_args);
				Z_TRY_ADDREF_P(arg1);
				add_next_index_zval(&php_args, arg1);
				if (num_args >= 2) {
					zval *arg2 = ZEND_CALL_ARG(execute_data, 2);

					if (arg2) {
						Z_TRY_ADDREF_P(arg2);
						add_next_index_zval(&php_args, arg2);
					}
				}
				if (raidkon_unified_exec_invoke_meta_forward_args(internal, &php_args, return_value) == SUCCESS) {
					zval_ptr_dtor(&php_args);
					return;
				}
				zval_ptr_dtor(&php_args);
			}
		}
	}

	if (!raidkon_unified_exec_override_is_embed_host()) {
		if (strcmp(internal, "proc_open") == 0) {
			zval *cwd_arg = NULL;

			if (num_args >= 4) {
				cwd_arg = ZEND_CALL_ARG(execute_data, 4);
			}
			if (!cwd_arg || !raidkon_exec_proc_open_cwd_is_virtual_mount(cwd_arg)) {
				raidkon_unified_exec_proc_open_apply_quiet_ini(INTERNAL_FUNCTION_PARAM_PASSTHRU, num_args);
				raidkon_unified_exec_proc_open_passthrough_orig(INTERNAL_FUNCTION_PARAM_PASSTHRU, orig_handler);
				return;
			}
		} else if (strcmp(internal, "proc_close") == 0) {
			raidkon_unified_exec_proc_close_passthrough_orig(INTERNAL_FUNCTION_PARAM_PASSTHRU, orig_handler);
			if (num_args >= 1) {
				zval *process_arg = ZEND_CALL_ARG(execute_data, 1);

				raidkon_unified_exec_null_closed_process_arg(process_arg);
			}
			return;
		} else if (orig_handler) {
			orig_handler(INTERNAL_FUNCTION_PARAM_PASSTHRU);
			return;
		} else {
			RETURN_FALSE;
		}
	}

	if (strcmp(internal, "proc_open") == 0) {
		raidkon_unified_exec_proc_open_apply_quiet_ini(INTERNAL_FUNCTION_PARAM_PASSTHRU, num_args);
	}

	if (strcmp(internal, "proc_close") == 0 && num_args >= 1) {
		zval *process_arg = ZEND_CALL_ARG(execute_data, 1);

		if (process_arg && raidkon_unified_process_resource_is(process_arg)) {
			if (raidkon_unified_exec_forward_proc_close(process_arg, return_value) == SUCCESS) {
				raidkon_unified_exec_null_closed_process_arg(process_arg);
				return;
			}
			if (EG(exception)) {
				RETURN_THROWS();
			}
		}
	}

	zval php_args;

	array_init(&php_args);
	for (uint32_t i = 1; i <= num_args; i++) {
		zval *arg = ZEND_CALL_ARG(execute_data, i);
		Z_TRY_ADDREF_P(arg);
		add_next_index_zval(&php_args, arg);
	}

	if (raidkon_unified_exec_invoke_meta_forward_args(internal, &php_args, return_value) == FAILURE) {
		if (strcmp(internal, "proc_open") == 0
			&& getenv("RCG_EMBED_PROC_DIAG")
			&& strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0
		) {
			fprintf(stderr, "[embed] invoke_meta_forward proc_open FAILURE\n");
		}
		if (orig_handler) {
			orig_handler(INTERNAL_FUNCTION_PARAM_PASSTHRU);
		} else {
			RETURN_FALSE;
		}
	} else {
		if (strcmp(internal, "proc_close") == 0 && num_args >= 1) {
			zval *process_arg = ZEND_CALL_ARG(execute_data, 1);

			raidkon_unified_exec_null_closed_process_arg(process_arg);
		}
		if (strcmp(internal, "proc_open") == 0
			&& getenv("RCG_EMBED_PROC_DIAG")
			&& strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0
		) {
			fprintf(stderr, "[embed] invoke_meta_forward proc_open SUCCESS\n");
		}
	}

	zval_ptr_dtor(&php_args);
}

#define RAIDKON_OVERRIDE_BODY(name) \
static void raidkon_unified_##name##_override(INTERNAL_FUNCTION_PARAMETERS) \
{ \
	raidkon_unified_exec_manifest_dispatch(INTERNAL_FUNCTION_PARAM_PASSTHRU, #name, raidkon_unified_orig_##name); \
}

RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS(RAIDKON_OVERRIDE_BODY)
#undef RAIDKON_OVERRIDE_BODY

#define RAIDKON_OVERRIDE_SETUP(name) \
	raidkon_unified_exec_override_internal_handler( \
		#name, sizeof(#name) - 1, \
		raidkon_unified_##name##_override, \
		&raidkon_unified_orig_##name \
	);

#define RAIDKON_OVERRIDE_TEARDOWN(name) \
	raidkon_unified_exec_restore_internal_handler(#name, sizeof(#name) - 1, raidkon_unified_orig_##name); \
	raidkon_unified_orig_##name = NULL;

void raidkon_unified_exec_override_minit(void)
{
	RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS(RAIDKON_OVERRIDE_SETUP)
}

void raidkon_unified_exec_override_mshutdown(void)
{
	RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS(RAIDKON_OVERRIDE_TEARDOWN)
}
