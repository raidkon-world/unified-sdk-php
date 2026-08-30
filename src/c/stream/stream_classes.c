#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "stream_classes.h"
#include "stream_enums.h"
#include "stream_interfaces.h"
#include "stream_entity_directory.h"

void raidkon_unified_stream_proxy_minit(void);
void raidkon_unified_stream_proxy_mshutdown(void);
void raidkon_unified_stream_polyfill_minit(void);
void raidkon_unified_stream_polyfill_mshutdown(void);

void raidkon_unified_stream_classes_minit(void)
{
	raidkon_unified_stream_enums_minit();
	raidkon_unified_stream_interfaces_minit();
	raidkon_unified_stream_entity_directory_minit();
	raidkon_unified_stream_proxy_minit();
	raidkon_unified_stream_polyfill_minit();
}

void raidkon_unified_stream_classes_mshutdown(void)
{
	raidkon_unified_stream_polyfill_mshutdown();
	raidkon_unified_stream_proxy_mshutdown();
	raidkon_unified_stream_entity_directory_mshutdown();
	raidkon_unified_stream_interfaces_mshutdown();
	raidkon_unified_stream_enums_mshutdown();
}
