/* Two plugins define PluginStartup and a same-named internal helper. After wiiu_static_plugin() both link
 * into one binary with prefixed API names; the internal helper() stays local to each plugin. */
#include <coreinit/debug.h>
extern int plugin_a_PluginStartup(void);
extern int plugin_b_PluginStartup(void);
int main(void)
{
    int a = plugin_a_PluginStartup(), b = plugin_b_PluginStartup();
    OSReport("[static_plugin] a=%d b=%d %s\n", a, b, (a == 101 && b == 202) ? "PASS" : "FAIL");
    return (a == 101 && b == 202) ? 0 : 1;
}
