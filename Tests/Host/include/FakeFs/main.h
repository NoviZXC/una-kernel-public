// Host-test stand-in for the firmware's main.h, which pulls in the STM32 HAL:
// the settings file paths the settings managers take from it.

#ifndef HOST_TEST_FAKEFS_MAIN_H
#define HOST_TEST_FAKEFS_MAIN_H

#define SETTINGS_LOCAL_FILE_FULL_PATH "2:/local_settings.json"

#endif /* HOST_TEST_FAKEFS_MAIN_H */
