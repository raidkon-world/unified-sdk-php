PHP_ARG_ENABLE([raidkon_unified], whether to enable Raidkon Unified support,
[  --enable-raidkon-unified  Enable Raidkon Unified FS/SPL forwarders (experimental)])

if test "$PHP_RAIDKON_UNIFIED" != "no"; then
  AC_DEFINE(HAVE_RAIDKON_UNIFIED, 1, [Have Raidkon Unified])

  dnl Версия берётся из VERSION, а не хардкодится: иначе raidkon\unified\version()
  dnl расходится с тегом релиза (было 1.0.12 при VERSION=0.1.0).
  RAIDKON_UNIFIED_VERSION="$(cat "$srcdir/VERSION" 2>/dev/null | tr -d '[:space:]')"
  if test -z "$RAIDKON_UNIFIED_VERSION"; then
    RAIDKON_UNIFIED_VERSION="dev"
  fi
  AC_MSG_NOTICE([raidkon_unified version: $RAIDKON_UNIFIED_VERSION])
  AC_DEFINE_UNQUOTED([PHP_RAIDKON_UNIFIED_VERSION], ["$RAIDKON_UNIFIED_VERSION"],
    [Raidkon Unified version from VERSION file])

  PHP_CHECK_LIBRARY(curl, curl_easy_init, [
    PHP_ADD_LIBRARY(curl, 1, RAIDKON_UNIFIED_SHARED_LIBADD)
    AC_DEFINE(HAVE_HTTP_TRANSPORT_CURL, 1, [Have libcurl for HTTP transport])
  ], [
    AC_MSG_WARN([libcurl not found — native HTTP transport disabled])
  ])
  PHP_ADD_BUILD_DIR([src/c])
  PHP_ADD_BUILD_DIR([src/c/spl])
  PHP_ADD_BUILD_DIR([src/c/spl/fs])
  PHP_ADD_BUILD_DIR([src/c/spl/fs/polyfill])
  PHP_ADD_BUILD_DIR([src/c/fs])
  PHP_ADD_BUILD_DIR([src/c/fs/ufsr])
  PHP_ADD_BUILD_DIR([src/c/exec])
  PHP_ADD_BUILD_DIR([src/c/stream])
  PHP_ADD_BUILD_DIR([src/c/service_bridge])
  PHP_ADD_BUILD_DIR([src/c/service_bridge/wire])
  PHP_ADD_BUILD_DIR([src/c/async])
  PHP_ADD_BUILD_DIR([src/c/http])
  PHP_ADD_EXTENSION_DEP([raidkon_unified], [spl])
  PHP_NEW_EXTENSION(raidkon_unified, src/c/extension.c src/c/bootstrap.c src/c/spl/spl.c src/c/spl/exceptions.c src/c/spl/rule.c src/c/spl/fs/common.c src/c/spl/fs/fs.c src/c/spl/fs/interfaces.c src/c/spl/fs/options.c src/c/spl/fs/stat_info.c src/c/spl/fs/registry_files.c src/c/spl/fs/registries.c src/c/spl/fs/path.c src/c/spl/fs/entity.c src/c/spl/fs/iterators.c src/c/spl/fs/polyfill/polyfill.c src/c/spl/fs/polyfill/support.c src/c/spl/fs/polyfill/classes.c src/c/spl/fs/polyfill/inc_bootstrap.c src/c/fs/fs.c src/c/fs/mount_registry.c src/c/fs/fs_ini.c src/c/fs/alias_ini_bootstrap.c src/c/fs/bootstrap.c src/c/fs/func.c src/c/fs/forward.c src/c/fs/io.c src/c/fs/write_policy.c src/c/fs/dispatch.c src/c/fs/alias.c src/c/fs/registry.c src/c/fs/registry_files_init.c src/c/fs/native.c src/c/fs/native_class.c src/c/fs/path.c src/c/fs/invoke.c src/c/fs/invoke_meta.c src/c/fs/invoke_meta_dispatch.c src/c/fs/invoke_meta_dispatch_glob.c src/c/fs/tree.c src/c/fs/binding.c src/c/fs/orig_handlers.c src/c/fs/ufsr/ufsr_minit.c src/c/fs/ufsr/ufsr_wire.c src/c/fs/ufsr/ufsr_format.c src/c/fs/ufsr/ufsr_read.c src/c/fs/ufsr/ufsr_buckets.c src/c/fs/ufsr/ufsr_freelist.c src/c/fs/ufsr/ufsr_write.c src/c/fs/ufsr/ufsr_pack.c src/c/fs/ufsr/ufsr_bindings.c src/c/fs/ufsr/ufsr_bindings_freelist.c src/c/fs/ufsr/ufsr_bindings_writers.c src/c/fs/ufsr/ufsr_mutator.c src/c/fs/ufsr/ufsr_entity_info.c src/c/fs/ufsr/ufsr_content_stream.c src/c/fs/ufsr/ufsr_image.c src/c/fs/ufsr/ufsr_fs.c src/c/exec/bootstrap.c src/c/exec/exec_minit_bootstrap.c src/c/exec/exec.c src/c/exec/exec_classes.c src/c/exec/exec_enums.c src/c/exec/exec_interfaces.c src/c/exec/exec_helpers.c src/c/exec/exec_models.c src/c/exec/exec_parser.c src/c/exec/exec_execute.c src/c/exec/exec_process.c src/c/exec/exec_polyfill_native.c src/c/exec/exec_polyfill_aux.c src/c/exec/exec_polyfill_func.c src/c/exec/exec_modules.c src/c/exec/exec_ini.c src/c/exec/exec_dispatch.c src/c/exec/exec_native.c src/c/exec/exec_override.c src/c/exec/exec_binding.c src/c/exec/process_resource.c src/c/stream/bootstrap.c src/c/stream/stream.c src/c/stream/stream_classes.c src/c/stream/stream_enums.c src/c/stream/stream_interfaces.c src/c/stream/stream_entity_directory.c src/c/stream/stream_proxy.c src/c/stream/stream_polyfill.c src/c/stream/stream_binding.c src/c/stream/stream_ops.c src/c/stream/stream_dispatch.c src/c/stream/stream_native.c src/c/stream/stream_override.c src/c/async/bootstrap.c src/c/async/async.c src/c/async/exceptions.c src/c/async/interfaces.c src/c/async/promise_settled_result.c src/c/async/event_loop.c src/c/async/promise_class.c src/c/async/call_promise.c src/c/async/combinators.c src/c/async/async_funcs.c src/c/async/promise.c src/c/http/bootstrap.c src/c/http/http.c src/c/http/classes.c src/c/http/request_helpers.c src/c/http/transport.c src/c/http/fetch.c src/c/service_bridge/module.c src/c/service_bridge/binding.c src/c/service_bridge/helpers.c src/c/service_bridge/socket_bridge_ini.c src/c/service_bridge/wire/st_client.c src/c/service_bridge/wire/st_msgpack.c src/c/service_bridge/wire/st_server.c, $ext_shared,, -DZEND_ENABLE_STATIC_TSRMLS_CACHE=1)
fi
