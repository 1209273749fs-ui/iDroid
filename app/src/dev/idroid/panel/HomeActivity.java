// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.app.Activity;
import android.os.Bundle;

/** Android's Home key while iDroid is the Home app: iOS or the phone's own (AndroidHome). */
public final class HomeActivity extends Activity {
    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        AndroidHome.pressed(this);
        finish();  // Theme.NoDisplay: before it would show
    }
}
