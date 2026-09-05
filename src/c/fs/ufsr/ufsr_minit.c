#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "../../stream/stream_interfaces.h"
#include "../../spl/fs/fs.h"

void raidkon_ufsr_minit(void)
{
	raidkon_ufsr_register_image_class();
	raidkon_ufsr_register_fs_class();
	raidkon_ufsr_register_mutator_class();
	raidkon_ufsr_register_content_stream_class();
	raidkon_ufsr_register_entity_info_class();
	raidkon_ufsr_register_bindings();
}

void raidkon_ufsr_mshutdown(void)
{
	raidkon_ufsr_fs_live_mshutdown();
}

void raidkon_ufsr_late_minit(void)
{
	if (raidkon_ufsr_content_stream_ce && raidkon_unified_stream_interface_ce) {
		zend_class_implements(raidkon_ufsr_content_stream_ce, 1, raidkon_unified_stream_interface_ce);
	}
	if (raidkon_ufsr_fs_ce && raidkon_fs_fs_interface_ce) {
		zend_class_implements(raidkon_ufsr_fs_ce, 1, raidkon_fs_fs_interface_ce);
	}
}
