#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "spl.h"
#include "exceptions.h"
#include "rule.h"
#include "fs/fs.h"

void raidkon_unified_spl_minit(void)
{
	raidkon_unified_spl_exceptions_minit();
	raidkon_unified_spl_rule_minit();
	raidkon_unified_spl_fs_minit();
}

void raidkon_unified_spl_mshutdown(void)
{
	raidkon_unified_spl_fs_mshutdown();
	raidkon_unified_spl_rule_mshutdown();
	raidkon_unified_spl_exceptions_mshutdown();
}
