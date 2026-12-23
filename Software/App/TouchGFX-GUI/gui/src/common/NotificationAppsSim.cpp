// The simulator project builds gui/, generated/ and simulator/ only. The
// notification screens use the app table, the glyphs and the text helpers
// that the firmware builds from Libs/, so the simulator gets them from here.
// On the watch this file is empty.
#if defined(SIMULATOR)
#include "../../../../../Libs/Source/Components/Shared/NotificationApps.cpp"
#include "../../../../../Libs/Source/Components/Shared/NotificationGlyphs.cpp"
#endif // defined(SIMULATOR)
