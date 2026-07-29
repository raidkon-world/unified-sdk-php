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

static bool raidkon_unified_stream_bootstrap_compile_list(
	const char *prefix,
	int *boot_index,
	char *inc_path,
	size_t inc_path_size,
	const char **modules
)
{
	for (int m = 0; modules[m] != NULL; m++) {
		snprintf(inc_path, inc_path_size, "%s%s", prefix, modules[m]);
		if (!raidkon_unified_bootstrap_compile_module(inc_path, (*boot_index)++)) {
			return 0;
		}
	}

	return 1;
}

bool raidkon_unified_stream_bootstrap_spl_interfaces(
	const char *prefix,
	int *boot_index,
	char *inc_path,
	size_t inc_path_size
)
{
	static const char *modules[] = {
		"polyfill/stream/enums/StreamType.inc",
		"stream/enums/LockOperation.inc",
		"stream/enums/CryptoMethod.inc",
		"polyfill/stream/interfaces/BaseStreamInterface.inc",
		"polyfill/stream/interfaces/NativeBackedStreamInterface.inc",
		"stream/interfaces/StreamInterface.inc",
		"polyfill/stream/interfaces/StreamInterface.inc",
		"stream/interfaces/CryptoMetaInterface.inc",
		"stream/interfaces/SocketStreamInterface.inc",
		"polyfill/stream/interfaces/DirectoryStreamInterface.inc",
		NULL,
	};

	return raidkon_unified_stream_bootstrap_compile_list(
		prefix, boot_index, inc_path, inc_path_size, modules);
}

bool raidkon_unified_stream_bootstrap_spl_handlers(
	const char *prefix,
	int *boot_index,
	char *inc_path,
	size_t inc_path_size
)
{
	static const char *modules[] = {
		"polyfill/stream/toResource.inc",
		"polyfill/stream/ResourceStream.inc",
		"polyfill/stream/StreamWrapper.inc",
		"stream/ProxyStream.inc",
		"polyfill/stream/DirectoryProxyStream.inc",
		"polyfill/stream/ProxyNativeStream.inc",
		"stream/SocketProxyStream.inc",
		"polyfill/stream/Native.inc",
		"polyfill/stream/func_internal.inc",
		"polyfill/stream/func.inc",
		"polyfill/stream/bootstrap.inc",
		NULL,
	};

	return raidkon_unified_stream_bootstrap_compile_list(
		prefix, boot_index, inc_path, inc_path_size, modules);
}

bool raidkon_unified_stream_bootstrap_spl(
	const char *prefix,
	int *boot_index,
	char *inc_path,
	size_t inc_path_size
)
{
	if (!raidkon_unified_stream_bootstrap_spl_interfaces(
		prefix, boot_index, inc_path, inc_path_size)) {
		return 0;
	}

	return raidkon_unified_stream_bootstrap_spl_handlers(
		prefix, boot_index, inc_path, inc_path_size);
}
