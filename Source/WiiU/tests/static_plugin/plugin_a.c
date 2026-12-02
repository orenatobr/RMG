__attribute__((visibility("default"))) int PluginStartup(void) { extern int helper(void); return 100 + helper(); }
