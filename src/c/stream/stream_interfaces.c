#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "stream_interfaces.h"

zend_class_entry *raidkon_unified_polyfill_base_stream_interface_ce;
zend_class_entry *raidkon_unified_polyfill_native_backed_stream_interface_ce;
zend_class_entry *raidkon_unified_stream_interface_ce;
zend_class_entry *raidkon_unified_polyfill_stream_interface_ce;
zend_class_entry *raidkon_unified_crypto_meta_interface_ce;
zend_class_entry *raidkon_unified_socket_stream_interface_ce;
zend_class_entry *raidkon_unified_polyfill_directory_stream_interface_ce;

static zend_class_entry *raidkon_unified_stream_register_interface(const char *name)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, name, NULL);

	return zend_register_internal_interface(&ce);
}

void raidkon_unified_stream_interfaces_minit(void)
{
	raidkon_unified_polyfill_base_stream_interface_ce = raidkon_unified_stream_register_interface(
		"raidkon\\unified\\polyfill\\stream\\interfaces\\BaseStreamInterface"
	);
	raidkon_unified_polyfill_native_backed_stream_interface_ce = raidkon_unified_stream_register_interface(
		"raidkon\\unified\\polyfill\\stream\\interfaces\\NativeBackedStreamInterface"
	);
	raidkon_unified_stream_interface_ce = raidkon_unified_stream_register_interface(
		"raidkon\\unified\\stream\\interfaces\\StreamInterface"
	);
	raidkon_unified_polyfill_stream_interface_ce = raidkon_unified_stream_register_interface(
		"raidkon\\unified\\polyfill\\stream\\interfaces\\StreamInterface"
	);
	raidkon_unified_crypto_meta_interface_ce = raidkon_unified_stream_register_interface(
		"raidkon\\unified\\stream\\interfaces\\CryptoMetaInterface"
	);
	raidkon_unified_socket_stream_interface_ce = raidkon_unified_stream_register_interface(
		"raidkon\\unified\\stream\\interfaces\\SocketStreamInterface"
	);
	raidkon_unified_polyfill_directory_stream_interface_ce = raidkon_unified_stream_register_interface(
		"raidkon\\unified\\polyfill\\stream\\interfaces\\DirectoryStreamInterface"
	);

	zend_class_implements(
		raidkon_unified_polyfill_stream_interface_ce,
		2,
		raidkon_unified_polyfill_base_stream_interface_ce,
		raidkon_unified_stream_interface_ce
	);
	zend_class_implements(
		raidkon_unified_socket_stream_interface_ce,
		1,
		raidkon_unified_stream_interface_ce
	);
	zend_class_implements(
		raidkon_unified_polyfill_directory_stream_interface_ce,
		1,
		raidkon_unified_polyfill_base_stream_interface_ce
	);
}

void raidkon_unified_stream_interfaces_mshutdown(void)
{
}
