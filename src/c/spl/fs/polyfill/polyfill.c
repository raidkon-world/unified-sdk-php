#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "polyfill.h"

void raidkon_unified_spl_fs_polyfill_support_minit(void);
void raidkon_unified_spl_fs_polyfill_support_mshutdown(void);
void raidkon_unified_spl_fs_polyfill_classes_minit(void);
void raidkon_unified_spl_fs_polyfill_classes_mshutdown(void);

void raidkon_unified_spl_fs_polyfill_minit(void)
{
	raidkon_unified_spl_fs_polyfill_support_minit();
	/* classes_minit — в late_minit после загрузки ext/spl (SplFileInfo и др.) */
}

void raidkon_unified_spl_fs_polyfill_mshutdown(void)
{
	raidkon_unified_spl_fs_polyfill_classes_mshutdown();
	raidkon_unified_spl_fs_polyfill_support_mshutdown();
}
