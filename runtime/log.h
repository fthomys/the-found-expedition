#ifndef FOUND_EXPEDITION_LOG_H
#define FOUND_EXPEDITION_LOG_H

/* The values of the setting `log-level`: what is below it stays out of the file. */
typedef enum {
    LOG_TRACE = 1,  /* every call, file and frame */
    LOG_DEBUG,      /* how the console was set up, and the GPU's summaries */
    LOG_INFO,
    LOG_WARN,       /* something did not work, and the game goes on */
    LOG_ERROR,      /* a crash, missing code, an error page */
    LOG_ALWAYS      /* the version and the system, which every report needs */
} LogLevel;

/* The launcher's log, with what the programs it starts print: the-found-expedition.log in
 * the user folder. The one of the last start is kept beside it. */
void log_open(const char *folder);
/* For the game on Android, which writes into the launcher's log itself. */
void log_join(const char *folder);
const char *log_path(void);

/* One line, with the time, its level and who says it. Goes to the terminal as well. */
void log_line(LogLevel level, const char *who, const char *format, ...);

/* A program whose lines have no level of their own. Starts as zeros. */
typedef struct {
    LogLevel last;
    int running;    /* the console is set up; until then LOG_DEBUG counts as LOG_INFO */
    int fault;      /* something broke: all that follows is about it */
} LogSource;
void log_printed(LogSource *source, const char *who, const char *line);

#endif
