#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "polyfill.h"

void raidkon_unified_spl_fs_polyfill_classes_minit(void);

void raidkon_unified_spl_fs_polyfill_late_minit(void)
{
	static zend_bool classes_registered = 0;

	if (!classes_registered) {
		raidkon_unified_spl_fs_polyfill_classes_minit();
		classes_registered = 1;
	}
}
