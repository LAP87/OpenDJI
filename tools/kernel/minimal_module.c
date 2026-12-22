/*
 * Minimal GPL v2 module used by build_kernel_module.py.
 *
 * Compiled against the target build's headers extracted from kheaders.ko.
 * It calls no kernel function, so the resulting .ko has no undefined symbols
 * to resolve against target exports. init returns 0 without registering
 * anything.
 */
#include <linux/module.h>
#include <linux/init.h>

static int __used noinline opendji_probe_helper(void)
{
	return 0;
}

static int __init opendji_probe_init(void)
{
	return opendji_probe_helper();
}

static void __exit opendji_probe_exit(void)
{
}

module_init(opendji_probe_init);
module_exit(opendji_probe_exit);

MODULE_LICENSE("GPL v2");
MODULE_AUTHOR("OpenDJI");
MODULE_DESCRIPTION("Minimal kheaders module build-chain probe");
