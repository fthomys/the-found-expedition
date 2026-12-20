#ifndef FOUND_EXPEDITION_LOG_H
#define FOUND_EXPEDITION_LOG_H

/* The launcher's log, with what the programs it starts print: the-found-expedition.log in
 * the user folder. The one of the last start is kept beside it. */
void log_open(const char *folder);
const char *log_path(void);

/* One line, with the time and who says it. Goes to the terminal as well. */
void log_line(const char *who, const char *format, ...);

#endif
