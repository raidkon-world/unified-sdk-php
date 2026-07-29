PHP_ARG_ENABLE([raidkon_unified], whether to enable Raidkon Unified support,
[  --enable-raidkon-unified  Enable Raidkon Unified FS/SPL forwarders (experimental)])

if test "$PHP_RAIDKON_UNIFIED" != "no"; then
  AC_DEFINE(HAVE_RAIDKON_UNIFIED, 1, [Have Raidkon Unified])
  PHP_ADD_BUILD_DIR([src/c])
  PHP_ADD_BUILD_DIR([src/c/fs])
  PHP_ADD_BUILD_DIR([src/c/exec])
  PHP_ADD_BUILD_DIR([src/c/stream])
  PHP_ADD_BUILD_DIR([src/c/service_bridge])
  PHP_ADD_BUILD_DIR([src/c/service_bridge/wire])
  PHP_ADD_BUILD_DIR([src/c/async])
  PHP_ADD_BUILD_DIR([src/c/http])
  PHP_NEW_EXTENSION(raidkon_unified, src/c/extension.c src/c/bootstrap.c src/c/fs/fs.c src/c/fs/fs_ini.c src/c/fs/bootstrap.c src/c/exec/bootstrap.c src/c/stream/bootstrap.c src/c/async/bootstrap.c src/c/http/bootstrap.c src/c/stream/stream.c src/c/stream/stream_binding.c src/c/stream/stream_ops.c src/c/stream/stream_dispatch.c src/c/stream/stream_native.c src/c/stream/stream_override.c src/c/exec/exec.c src/c/exec/exec_ini.c src/c/exec/exec_dispatch.c src/c/exec/exec_native.c src/c/exec/exec_override.c src/c/exec/exec_binding.c src/c/exec/process_resource.c src/c/fs/func.c src/c/fs/forward.c src/c/fs/io.c src/c/fs/write_policy.c src/c/fs/dispatch.c src/c/fs/alias.c src/c/fs/registry.c src/c/fs/native.c src/c/fs/native_class.c src/c/fs/path.c src/c/fs/invoke.c src/c/fs/tree.c src/c/fs/binding.c src/c/fs/orig_handlers.c src/c/service_bridge/module.c src/c/service_bridge/binding.c src/c/service_bridge/helpers.c src/c/service_bridge/socket_bridge_ini.c src/c/service_bridge/wire/st_client.c src/c/service_bridge/wire/st_msgpack.c src/c/service_bridge/wire/st_server.c src/c/async/promise.c, $ext_shared,, -DZEND_ENABLE_STATIC_TSRMLS_CACHE=1)
fi
