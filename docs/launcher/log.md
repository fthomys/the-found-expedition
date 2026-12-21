# The log

`the-found-expedition.log` in the user folder, and the one of the start before
as `the-found-expedition-previous.log`. Every line has the time, its level and who wrote it:

| Who | What |
|---|---|
| `launcher` | the build, the system, the folders, where it looked for the translator, which discs are ready, what it started and how that ended, every error page |
| `prepare` | which translator and compiler, the free space, each step and how long it took, the whole text of an error |
| `game` | what the game prints |
| `update` | what GitHub offers, and how an update went |
| `remaster` | what is downloaded, the graphics card, how the test went and how fast, how many textures were made, what went wrong |
| `upscaler` | what Real-ESRGAN's program prints |

"Log level" on the page System, here and in the notebook, says what is kept. A change counts
at once, also while the game runs:

| Level | What it adds |
|---|---|
| Error | crashes, missing code, error pages. The version and the system are always there |
| Warn | what did not work while the game went on |
| Info, the default | the folders and discs, what was started, the settings, controllers, the graphics card, each level the game goes to, and Debug until the game turns its picture on |
| Debug | how the console is set up, the files the game opens, the GPU's summary every ten seconds |
| Trace | every call of the kernel and every draw list, 60 lines a second and more |

The toolkit prints without levels. `runtime/log.c` has a table of texts that decides, and a
line nobody knows counts as Info. After a crash everything is kept. Without the launcher
the game prints all of it to the terminal, whatever the level.

"Open the log" is on the page Tools and on every error page, which also says
in small writing what exactly went wrong. The translator's own output is in
`gen/<version>/recompile.log`.
