// The last crash (panic, abort, stack overflow) survives the reset in RTC memory: its
// reason, the task, the PC and a backtrace. The serial port's own report needs a cable,
// which the closed box has none of; this one goes to the Wi-Fi log after the restart.
// Decode: xtensa-esp32s3-elf-addr2line -pfiaC -e build/pytanyano.elf <addresses>
#pragma once

// Log the last crash, if any (once: the record is cleared). Call after net_log_start.
void crash_rec_report(void);
