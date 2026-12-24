#include "android.h"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <jni.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <SDL3/SDL.h>
#include <android/log.h>

#include "controls.h"
#include "log.h"

#define NATIVE_OF(activity, name) JNIEXPORT void JNICALL Java_io_github_fthomys_the_1found_1expedition_##activity##_##name
#define NATIVE(name) NATIVE_OF(LauncherActivity, name)

/* The answers come on Android's own thread. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct {
    bool ended, picked, elsewhere, has_file, is_save;
    int code;
    char path[1024], file[2048];
} answers;
static SDL_AtomicInt away, cutout[4];

static bool for_game;
static int output;

typedef struct {
    JNIEnv *env;
    jobject activity;
    jmethodID method;
} Call;

/* Every call has to give back what it takes: this thread never returns to Java, which would do it. */
static bool begin(Call *call, const char *name, const char *signature)
{
    jclass class;

    call->env = SDL_GetAndroidJNIEnv();
    call->activity = SDL_GetAndroidActivity();
    if (!call->env || !call->activity || (*call->env)->PushLocalFrame(call->env, 96))
        return false;
    class = (*call->env)->GetObjectClass(call->env, call->activity);
    call->method = (*call->env)->GetMethodID(call->env, class, name, signature);
    return true;
}

static void end(const Call *call)
{
    (*call->env)->PopLocalFrame(call->env, NULL);
    (*call->env)->DeleteLocalRef(call->env, call->activity);
}

static void tell(const char *name)
{
    Call call;

    if (!begin(&call, name, "()V"))
        return;
    (*call.env)->CallVoidMethod(call.env, call.activity, call.method);
    end(&call);
}

static bool ask_text(const char *name, char *text, size_t room)
{
    Call call;
    jstring answer;
    const char *given;

    text[0] = 0;
    if (!begin(&call, name, "()Ljava/lang/String;"))
        return false;
    answer = (*call.env)->CallObjectMethod(call.env, call.activity, call.method);
    if (answer && (given = (*call.env)->GetStringUTFChars(call.env, answer, NULL))) {
        SDL_strlcpy(text, given, room);
        (*call.env)->ReleaseStringUTFChars(call.env, answer, given);
    }
    end(&call);
    return text[0] != 0;
}

static void *read_output(void *unused)
{
    static char line[4096];
    LogSource source = { 0 };
    FILE *lines = fdopen(output, "r");

    (void)unused;
    while (lines && fgets(line, sizeof line, lines)) {
        line[strcspn(line, "\r\n")] = 0;
        if (for_game && line[0])
            log_printed(&source, "game", line);
        else if (line[0])
            __android_log_write(ANDROID_LOG_INFO, "FoundExpedition", line);
    }
    return NULL;
}

void android_follow_output(const char *user_folder_of_game)
{
    pthread_t thread;
    int ends[2];

    for_game = user_folder_of_game != NULL;
    if (for_game)
        log_join(user_folder_of_game);
    if (pipe2(ends, O_CLOEXEC)) {
        __android_log_print(ANDROID_LOG_ERROR, "FoundExpedition", "no pipe: %s", strerror(errno));
        return;
    }
    output = ends[0];
    dup2(ends[1], STDOUT_FILENO);
    dup2(ends[1], STDERR_FILENO);
    close(ends[1]);
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IOLBF, 0);
    if (!pthread_create(&thread, NULL, read_output, NULL))
        pthread_detach(thread);
}

void android_end(int code)
{
    Call call;

    if (!begin(&call, "ended", "(I)V"))
        return;
    (*call.env)->CallVoidMethod(call.env, call.activity, call.method, (jint)code);
    end(&call);
}

/* SDL puts these events into no queue. */
static bool SDLCALL watch(void *unused, SDL_Event *event)
{
    (void)unused;
    if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND || event->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
        SDL_SetAtomicInt(&away, event->type == SDL_EVENT_WILL_ENTER_BACKGROUND);
        controls_away(event->type == SDL_EVENT_WILL_ENTER_BACKGROUND);
    }
    return true;
}

void android_watch(void)
{
    SDL_AddEventWatch(watch, NULL);
}

NATIVE_OF(GameActivity, cutoutChanged)(JNIEnv *env, jclass class, jint left, jint top, jint right, jint bottom)
{
    (void)env, (void)class;
    SDL_SetAtomicInt(&cutout[0], left);
    SDL_SetAtomicInt(&cutout[1], top);
    SDL_SetAtomicInt(&cutout[2], right);
    SDL_SetAtomicInt(&cutout[3], bottom);
}

void android_cutout(int *left, int *top, int *right, int *bottom)
{
    *left = SDL_GetAtomicInt(&cutout[0]);
    *top = SDL_GetAtomicInt(&cutout[1]);
    *right = SDL_GetAtomicInt(&cutout[2]);
    *bottom = SDL_GetAtomicInt(&cutout[3]);
}

bool android_is_away(void)
{
    return SDL_GetAtomicInt(&away) != 0;
}

const char *android_program_folder(void)
{
    static char folder[1024];
    Dl_info here;
    char *slash;

    if (!folder[0] && dladdr((void *)android_program_folder, &here) && here.dli_fname) {
        SDL_strlcpy(folder, here.dli_fname, sizeof folder);
        if ((slash = strrchr(folder, '/')))
            *slash = 0;
    }
    return folder;
}

const char *android_unpack_translator(void)
{
    static char folder[1024];

    return folder[0] || ask_text("unpackTranslator", folder, sizeof folder) ? folder : NULL;
}

void android_show_work(const char *title, const char *text, float done)
{
    Call call;

    if (!begin(&call, "showWork", "(Ljava/lang/String;Ljava/lang/String;I)V"))
        return;
    (*call.env)->CallVoidMethod(call.env, call.activity, call.method, (*call.env)->NewStringUTF(call.env, title),
                                (*call.env)->NewStringUTF(call.env, text), (jint)(done * 1000));
    end(&call);
}

void android_end_work(void)
{
    tell("endWork");
}

void android_start_game(const char *const *options)
{
    Call call;
    jobjectArray given;
    int count = 0;

    while (options[count])
        count++;
    if (!begin(&call, "startGame", "([Ljava/lang/String;)V"))
        return;
    given = (*call.env)->NewObjectArray(call.env, count, (*call.env)->FindClass(call.env, "java/lang/String"), NULL);
    for (int i = 0; i < count; i++)
        (*call.env)->SetObjectArrayElement(call.env, given, i, (*call.env)->NewStringUTF(call.env, options[i]));
    (*call.env)->CallVoidMethod(call.env, call.activity, call.method, given);
    end(&call);
}

NATIVE(gameEnded)(JNIEnv *env, jclass class, jint code)
{
    (void)env, (void)class;
    pthread_mutex_lock(&lock);
    answers.ended = true;
    answers.code = code;
    pthread_mutex_unlock(&lock);
}

bool android_game_ended(int *code)
{
    bool ended;

    pthread_mutex_lock(&lock);
    ended = answers.ended;
    answers.ended = false;
    *code = answers.code;
    pthread_mutex_unlock(&lock);
    return ended;
}

static bool ask_yes(const char *name)
{
    Call call;
    bool yes;

    if (!begin(&call, name, "()Z"))
        return false;
    yes = (*call.env)->CallBooleanMethod(call.env, call.activity, call.method);
    end(&call);
    return yes;
}

bool android_is_weak(void)
{
    static int weak = -1;

    if (weak < 0)
        weak = ask_yes("isWeak");
    return weak;
}

bool android_has_access(void)
{
    return ask_yes("hasAccess");
}

void android_ask_access(void)
{
    tell("askAccess");
}

void android_usual_folder(char *path, size_t room)
{
    ask_text("usualFolder", path, room);
}

bool android_version(char *name, size_t room)
{
    return ask_text("versionName", name, room);
}

/* False while it goes on. */
static bool fetch_ended(char *why, size_t room)
{
    Call call;
    jstring answer;
    const char *given;

    if (!begin(&call, "fetchEnded", "()Ljava/lang/String;"))
        return false;
    answer = (*call.env)->CallObjectMethod(call.env, call.activity, call.method);
    if (answer && (given = (*call.env)->GetStringUTFChars(call.env, answer, NULL))) {
        SDL_strlcpy(why, given, room);
        (*call.env)->ReleaseStringUTFChars(call.env, answer, given);
    }
    end(&call);
    return answer != NULL;
}

bool android_fetch(const char *from, const char *to, const char *accept, SDL_AtomicInt *cancelled, char *why, size_t room)
{
    Call call;

    why[0] = 0;
    if (!begin(&call, "startFetch", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V"))
        return false;
    (*call.env)->CallVoidMethod(call.env, call.activity, call.method, (*call.env)->NewStringUTF(call.env, from),
                                (*call.env)->NewStringUTF(call.env, to), (*call.env)->NewStringUTF(call.env, accept));
    end(&call);
    while (!fetch_ended(why, room)) {
        if (SDL_GetAtomicInt(cancelled)) {
            tell("stopFetch");
            return false;
        }
        SDL_Delay(50);
    }
    return !why[0];
}

void android_pick_file(bool save)
{
    Call call;

    if (!begin(&call, "pickFile", "(Z)V"))
        return;
    (*call.env)->CallVoidMethod(call.env, call.activity, call.method, (jboolean)save);
    end(&call);
}

NATIVE(filePicked)(JNIEnv *env, jclass class, jstring address, jboolean save)
{
    const char *given = (*env)->GetStringUTFChars(env, address, NULL);

    (void)class;
    pthread_mutex_lock(&lock);
    answers.has_file = given != NULL;
    answers.is_save = save;
    SDL_strlcpy(answers.file, given ? given : "", sizeof answers.file);
    pthread_mutex_unlock(&lock);
    if (given)
        (*env)->ReleaseStringUTFChars(env, address, given);
}

bool android_file_picked(char *address, size_t room, bool *save)
{
    bool picked;

    pthread_mutex_lock(&lock);
    picked = answers.has_file;
    answers.has_file = false;
    *save = answers.is_save;
    SDL_strlcpy(address, answers.file, room);
    pthread_mutex_unlock(&lock);
    return picked;
}

void android_pick_folder(void)
{
    tell("pickFolder");
}

NATIVE(folderPicked)(JNIEnv *env, jclass class, jstring path, jboolean elsewhere)
{
    const char *given = path ? (*env)->GetStringUTFChars(env, path, NULL) : NULL;

    (void)class;
    pthread_mutex_lock(&lock);
    answers.picked = true;
    answers.elsewhere = elsewhere;
    SDL_strlcpy(answers.path, given ? given : "", sizeof answers.path);
    pthread_mutex_unlock(&lock);
    if (given)
        (*env)->ReleaseStringUTFChars(env, path, given);
}

bool android_folder_picked(char *path, size_t room, bool *elsewhere)
{
    bool picked;

    pthread_mutex_lock(&lock);
    picked = answers.picked;
    answers.picked = false;
    *elsewhere = answers.elsewhere;
    SDL_strlcpy(path, answers.path, room);
    pthread_mutex_unlock(&lock);
    return picked;
}
