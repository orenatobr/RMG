__attribute__((visibility("default"))) int PluginStartup(void) { extern int helper(void); return 200 + helper(); }
