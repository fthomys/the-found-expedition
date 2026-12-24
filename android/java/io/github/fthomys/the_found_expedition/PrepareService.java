package io.github.fthomys.the_found_expedition;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.IBinder;
import android.os.PowerManager;

/** Keeps the app at work while a disc is prepared, also behind another app and with the screen off, and shows how far it
 *  is. The work itself is done by the programs the launcher started. */
public class PrepareService extends Service {
    private static final String CHANNEL = "prepare", TITLE = "title", TEXT = "text", DONE = "done";
    private static final int NOTIFICATION = 1;
    private static final long LONGEST = 3 * 60 * 60 * 1000L;
    private static boolean running;
    private PowerManager.WakeLock awake;

    static void show(Context context, String title, String text, int done) {
        Intent intent = new Intent(context, PrepareService.class).putExtra(TITLE, title).putExtra(TEXT, text).putExtra(DONE, done);
        if (running) {
            context.getSystemService(NotificationManager.class).notify(NOTIFICATION, notification(context, intent));
        } else {
            running = true;
            context.startForegroundService(intent);
        }
    }

    static void end(Context context) {
        running = false;
        context.stopService(new Intent(context, PrepareService.class));
    }

    private static Notification notification(Context context, Intent about) {
        PendingIntent open = PendingIntent.getActivity(context, 0,
            new Intent(context, StartActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), PendingIntent.FLAG_IMMUTABLE);
        return new Notification.Builder(context, CHANNEL)
            .setSmallIcon(android.R.drawable.stat_sys_download)
            .setContentTitle(about.getStringExtra(TITLE))
            .setContentText(about.getStringExtra(TEXT))
            .setProgress(1000, about.getIntExtra(DONE, 0), false)
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setContentIntent(open)
            .setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE)
            .build();
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int id) {
        NotificationChannel channel = new NotificationChannel(CHANNEL, intent.getStringExtra(TITLE), NotificationManager.IMPORTANCE_LOW);
        getSystemService(NotificationManager.class).createNotificationChannel(channel);
        startForeground(NOTIFICATION, notification(this, intent), ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
        if (awake == null) {
            awake = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "FoundExpedition:prepare");
            awake.acquire(LONGEST);
        }
        return START_NOT_STICKY;
    }

    @Override
    public void onDestroy() {
        if (awake != null && awake.isHeld())
            awake.release();
        running = false;
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
