#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "http.h"
#include "classes.h"
#include "fetch.h"
#include "transport.h"

zend_class_entry *raidkon_http_abort_signal_ce;
zend_class_entry *raidkon_http_init_options_ce;
zend_class_entry *raidkon_http_request_ce;
zend_class_entry *raidkon_http_response_ce;

void raidkon_unified_http_minit(void)
{
	raidkon_unified_http_classes_minit();
	raidkon_unified_http_transport_minit(MODULE_PERSISTENT);
	raidkon_unified_http_fetch_minit();
}

void raidkon_unified_http_mshutdown(void)
{
	raidkon_unified_http_fetch_mshutdown();
	raidkon_unified_http_transport_mshutdown();
	raidkon_unified_http_classes_mshutdown();
}

void raidkon_unified_http_rshutdown(void)
{
	raidkon_unified_http_transport_rshutdown();
}
