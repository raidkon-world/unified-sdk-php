/*
 * SPL-bootstrap stream-подсистемы: компиляция PHP inc-модулей при RINIT.
 *
 * Две фазы: interfaces (до fs/providers) и handlers (после fs core + polyfill).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../bootstrap_internal.h"
#include "stream.h"

typedef struct {
	const char *path;
	const char *guard_lc;
	zend_bool is_function;
} raidkon_unified_stream_bootstrap_module;

static bool raidkon_unified_stream_bootstrap_compile_list(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size,
	const raidkon_unified_stream_bootstrap_module *modules
)
{
	for (int m = 0; modules[m].path != NULL; m++) {
		const raidkon_unified_stream_bootstrap_module *module = &modules[m];

		if (
			module->guard_lc != NULL
			&& raidkon_unified_bootstrap_symbol_exists(module->guard_lc, module->is_function)
		) {
			continue;
		}

		snprintf(inc_path, inc_path_size, "%s%s", prefix, module->path);
		if (!raidkon_unified_bootstrap_compile_module(inc_path)) {
			return 0;
		}
		if (modules_loaded != NULL) {
			(*modules_loaded)++;
		}
	}

	return 1;
}

bool raidkon_unified_stream_bootstrap_spl_interfaces(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
)
{
	static const raidkon_unified_stream_bootstrap_module modules[] = {
		{"polyfill/stream/enums/StreamType.inc", "raidkon\\unified\\polyfill\\stream\\enums\\streamtype", 0},
		{"stream/enums/LockOperation.inc", "raidkon\\unified\\stream\\enums\\lockoperation", 0},
		{"stream/enums/CryptoMethod.inc", "raidkon\\unified\\stream\\enums\\cryptomethod", 0},
		{"polyfill/stream/interfaces/BaseStreamInterface.inc", "raidkon\\unified\\polyfill\\stream\\interfaces\\basestreaminterface", 0},
		{"polyfill/stream/interfaces/NativeBackedStreamInterface.inc", "raidkon\\unified\\polyfill\\stream\\interfaces\\nativebackedstreaminterface", 0},
		{"stream/interfaces/StreamInterface.inc", "raidkon\\unified\\stream\\interfaces\\streaminterface", 0},
		{"polyfill/stream/interfaces/StreamInterface.inc", "raidkon\\unified\\polyfill\\stream\\interfaces\\streaminterface", 0},
		{"stream/interfaces/CryptoMetaInterface.inc", "raidkon\\unified\\stream\\interfaces\\cryptometainterface", 0},
		{"stream/interfaces/SocketStreamInterface.inc", "raidkon\\unified\\stream\\interfaces\\socketstreaminterface", 0},
		{"polyfill/stream/interfaces/DirectoryStreamInterface.inc", "raidkon\\unified\\polyfill\\stream\\interfaces\\directorystreaminterface", 0},
		{NULL, NULL, 0},
	};

	return raidkon_unified_stream_bootstrap_compile_list(
		prefix, modules_loaded, inc_path, inc_path_size, modules);
}

bool raidkon_unified_stream_bootstrap_spl_handlers(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
)
{
	static const raidkon_unified_stream_bootstrap_module modules[] = {
		{"polyfill/stream/toResource.inc", "raidkon\\unified\\polyfill\\stream\\toresource", 1},
		{"polyfill/stream/ResourceStream.inc", "raidkon\\unified\\polyfill\\stream\\resourcestream", 0},
		{"polyfill/stream/StreamWrapper.inc", "raidkon\\unified\\polyfill\\stream\\streamwrapper", 0},
		{"stream/ProxyStream.inc", "raidkon\\unified\\stream\\proxystream", 0},
		{"polyfill/stream/DirectoryProxyStream.inc", "raidkon\\unified\\polyfill\\stream\\directoryproxystream", 0},
		{"polyfill/stream/ProxyNativeStream.inc", "raidkon\\unified\\polyfill\\stream\\proxynativestream", 0},
		{"stream/SocketProxyStream.inc", "raidkon\\unified\\stream\\socketproxystream", 0},
		{"polyfill/stream/Native.inc", "raidkon\\unified\\polyfill\\stream\\native", 0},
		{"polyfill/stream/func_internal.inc", "raidkon\\unified\\polyfill\\stream\\isselectinterrupted", 1},
		{"polyfill/stream/func.inc", "raidkon\\unified\\polyfill\\stream\\stream_select", 1},
		{"polyfill/stream/bootstrap.inc", "raidkon\\unified\\polyfill\\stream\\registerstreamwrapper", 1},
		{NULL, NULL, 0},
	};

	return raidkon_unified_stream_bootstrap_compile_list(
		prefix, modules_loaded, inc_path, inc_path_size, modules);
}

bool raidkon_unified_stream_bootstrap_spl(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
)
{
	if (!raidkon_unified_stream_bootstrap_spl_interfaces(
		prefix, modules_loaded, inc_path, inc_path_size)) {
		return 0;
	}

	return raidkon_unified_stream_bootstrap_spl_handlers(
		prefix, modules_loaded, inc_path, inc_path_size);
}
