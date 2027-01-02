/*
The stub engine's config_manager.h: Cfg_GetConfigPath, as upstream's with
its defaults (cfg_use_home 0): the game folder's ezquake/configs.
*/
#ifndef _CONFIG_MANAGER_H_
#define _CONFIG_MANAGER_H_

void Cfg_GetConfigPath(char *path, size_t max_length, const char *name);

#endif
