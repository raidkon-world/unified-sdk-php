/*
 * Жизненный цикл stream-подсистемы на этапах MINIT/MShutdown модуля raidkon_unified.
 *
 * MINIT: регистрация PHP-биндинга createResource() для схемы raidkonunified://.
 * MShutdown: отдельных ресурсов не держит — wrapper снимается вместе с модулем.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "stream.h"
#include "stream_internal.h"
#include "stream_classes.h"
#include "stream_entity_directory.h"

void raidkon_unified_stream_minit(int module_number, int module_type)
{
	(void) module_number;
	(void) module_type;
	raidkon_unified_stream_classes_minit();
	raidkon_unified_stream_register_functions(module_number);
	raidkon_unified_stream_override_minit();
}

void raidkon_unified_stream_rinit(void)
{
	raidkon_unified_stream_entity_directory_rinit();
	raidkon_unified_stream_override_rinit();
}

void raidkon_unified_stream_rshutdown(void)
{
	raidkon_unified_stream_entity_directory_rshutdown();
}

void raidkon_unified_stream_mshutdown(int module_number, int module_type)
{
	(void) module_number;
	(void) module_type;
	raidkon_unified_stream_override_mshutdown();
	raidkon_unified_stream_classes_mshutdown();
}
