#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "phar_internal.h"

/* Stub final classes — surface for bootstrap_load_once; Fs.inc remains PHP until full port. */
static void raidkon_phar_register_stub_class(const char *name)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, name, NULL);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
}

void raidkon_phar_minit(void)
{
	raidkon_phar_register_stub_class(RAIDKON_PHAR_NS "Meta");
	raidkon_phar_register_stub_class(RAIDKON_PHAR_NS "FileContentStream");
	raidkon_phar_register_stub_class(RAIDKON_PHAR_NS "PathInfo");
}

void raidkon_phar_mshutdown(void)
{
}
