#ifndef INFO_LOG_H
#define INFO_LOG_H

namespace info {

const char LOG_DIR[] = "/mnt/hbdebug/hudinfo";

// Milliseconds of the monotonic clock.
long now_ms();

// Adds a line with the time to the log on the hard disk, from any thread.
void log_line(const char *text);

// The same, with the calling thread's number.
void log_thread(const char *what);

}

#endif
