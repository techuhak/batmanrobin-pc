/* android_host.h - what only Android needs (android_host.cpp): the app's folder, the system's file
 * picker, the entry point SDL calls. Nothing here is compiled for Windows or Linux. */
#pragma once
#ifdef __ANDROID__

#include <string>

std::string android_data_dir(void);     /* the app's own folder: settings.ini, the ROM, the log */
void android_pick_rom_start(void);      /* open the system's file picker; returns at once */
bool android_pick_rom_poll(std::string *path, std::string *error);   /* true once, when it was answered */

#endif
