package io.github.fthomys.the_found_expedition;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;

/** What the app's icon opens. Behind it may lie a running game, which the launcher itself could only end or cover, so
 *  this opens the launcher only where nothing is open yet, and otherwise makes way for what is. */
public class StartActivity extends Activity {
    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (isTaskRoot()) {
            Intent launcher = new Intent(this, LauncherActivity.class);
            if (getIntent().getExtras() != null)
                launcher.putExtras(getIntent().getExtras());
            startActivity(launcher);
        }
        finish();
    }
}
