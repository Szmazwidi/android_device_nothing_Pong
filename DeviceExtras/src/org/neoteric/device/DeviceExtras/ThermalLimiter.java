/*
* Copyright (C) 2024-2026 Lunaris AOSP
*
* This program is free software: you can redistribute it and/or modify
* it under the terms of the GNU General Public License as published by
* the Free Software Foundation, either version 2 of the License, or
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
* GNU General Public License for more details.
*
* You should have received a copy of the GNU General Public License
* along with this program. If not, see <http://www.gnu.org/licenses/>.
*
*/
package org.neoteric.device.DeviceExtras;

import android.app.ActivityManager;
import android.app.ActivityTaskManager;
import android.app.TaskStackListener;
import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.hardware.display.DisplayManager;
import android.os.BatteryManager;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.util.Log;
import android.view.Display;
import android.widget.Toast;
import androidx.preference.Preference;
import androidx.preference.Preference.OnPreferenceChangeListener;
import androidx.preference.PreferenceManager;

import java.util.Collections;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

public class ThermalLimiter implements OnPreferenceChangeListener {
    private static final String TAG = "ThermalLimiter";
    private static final String KEY_THERMAL_STATE = "thermal_limiter_state";
    private static final String KEY_THERMAL_BOOT = "thermal_limiter_boot";

    public static final String KEY_TEMP_WARM = "thermal_limiter_temp_warm";
    public static final String KEY_TEMP_HIGH = "thermal_limiter_temp_high";
    public static final String KEY_TEMP_CRITICAL = "thermal_limiter_temp_critical";
    public static final String KEY_APPS = "thermal_limiter_apps";

    public static final int TEMP_DEFAULT_WARM = 40;
    public static final int TEMP_DEFAULT_HIGH = 43;
    public static final int TEMP_DEFAULT_CRITICAL = 45;
    public static final int TEMP_MIN = 35;
    public static final int TEMP_MAX = 60;

    // CPUs 0-3, 4-6 and 7 share a policy. Use one writer per policy. The two
    // old warm caps (2092800 and 2649600) fall between supported OPPs on Pong.
    private static final String CPU_BASE = "/sys/devices/system/cpu/cpufreq/";
    private static final FrequencyCap LITTLE = new FrequencyCap(
            CPU_BASE + "policy0/scaling_max_freq", 1555200, 1324800, 1132800);
    private static final FrequencyCap MID = new FrequencyCap(
            CPU_BASE + "policy4/scaling_max_freq", 1996800, 1881600, 1555200);
    private static final FrequencyCap PRIME = new FrequencyCap(
            CPU_BASE + "policy7/scaling_max_freq", 2592000, 2361600, 1996800);
    private static final FrequencyCap GPU = new FrequencyCap(
            "/sys/class/kgsl/kgsl-3d0/max_gpuclk", 710000000, 515000000, 364000000);
    private static final FrequencyCap[] CAPS = {LITTLE, MID, PRIME, GPU};

    public static final int STATE_NORMAL = 0;
    public static final int STATE_WARM = 1;
    public static final int STATE_HIGH = 2;
    public static final int STATE_CRITICAL = 3;

    private static final int INTERVAL_IDLE = 4000;
    private static final int INTERVAL_SCREEN_OFF = 30000;
    private static final int INTERVAL_RETRY = 1000;

    private static Handler mHandler;
    private static Runnable mThermalMonitor;
    private static boolean mIsMonitoring = false;
    private static int mCurrentThermalState = STATE_NORMAL;
    private static Context mContext;
    private static SharedPreferences mPrefs;
    private static BroadcastReceiver mScreenReceiver;
    private static TaskStackListener mTaskStackListener;
    private static String mThrottledPackage;
    private static volatile boolean mInteractive = true;

    public static boolean isSupported() {
        return LITTLE.isAvailable() && MID.isAvailable() && PRIME.isAvailable();
    }

    public static void startMonitoring(Context context) {
        if (mIsMonitoring || !isSupported()) {
            return;
        }

        mContext = context.getApplicationContext();
        mPrefs = PreferenceManager.getDefaultSharedPreferences(mContext);
        mIsMonitoring = true;
        mHandler = new Handler(Looper.getMainLooper());
        restoreMonitorState();
        seedInteractiveState();

        mThermalMonitor = new Runnable() {
            @Override
            public void run() {
                if (mIsMonitoring) {
                    mHandler.postDelayed(this, tick());
                }
            }
        };

        registerScreenReceiver();
        registerTaskStackListener();
        mHandler.post(mThermalMonitor);
        Log.i(TAG, "Thermal monitoring started");
    }

    public static void stopMonitoring() {
        if (!mIsMonitoring) {
            return;
        }

        mIsMonitoring = false;
        if (mHandler != null && mThermalMonitor != null) {
            mHandler.removeCallbacks(mThermalMonitor);
        }

        unregisterScreenReceiver();
        unregisterTaskStackListener();
        releaseThrottle();
        ThermalLimiterTileService.refreshTile();
        mContext = null;
        mPrefs = null;
        Log.i(TAG, "Thermal monitoring stopped");
    }

    public static boolean isMonitoring() {
        return mIsMonitoring;
    }

    private static int tick() {
        if (!isInteractive()) {
            releaseThrottle();
            return INTERVAL_SCREEN_OFF;
        }

        final String foreground = getForegroundPackage();

        if (foreground == null || !getSelectedApps(mContext).contains(foreground)) {
            releaseThrottle();
            return INTERVAL_IDLE;
        }

        mThrottledPackage = foreground;
        final Integer temperature = getBatteryTemperature();
        if (temperature == null) {
            // A missing sample is not a transition to NORMAL. Do not loosen a cap.
            updateCaps(mCurrentThermalState, false);
            return INTERVAL_RETRY;
        }
        adjustFrequencies(temperature);
        return getPollingInterval(temperature);
    }

    private static void releaseThrottle() {
        mThrottledPackage = null;
        final boolean wasThrottled = mCurrentThermalState != STATE_NORMAL;
        updateCaps(STATE_NORMAL, true);
        if (wasThrottled) {
            ThermalLimiterTileService.refreshTile();
        }
    }

    private static String getForegroundPackage() {
        if (mContext == null) {
            return null;
        }

        try {
            final ActivityTaskManager.RootTaskInfo task =
                    ActivityTaskManager.getService().getFocusedRootTaskInfo();
            if (task != null && task.topActivity != null) {
                return task.topActivity.getPackageName();
            }
        } catch (Exception e) {
            Log.w(TAG, "Focused task unavailable, falling back to running tasks", e);
        }

        final ActivityManager am = mContext.getSystemService(ActivityManager.class);
        if (am == null) {
            return null;
        }

        try {
            final List<ActivityManager.RunningTaskInfo> tasks = am.getRunningTasks(1);
            if (tasks != null && !tasks.isEmpty()) {
                final ActivityManager.RunningTaskInfo task = tasks.get(0);
                ComponentName component = task.topActivity != null
                        ? task.topActivity : task.baseActivity;
                if (component != null) {
                    return component.getPackageName();
                }
            }
        } catch (Exception e) {
            Log.w(TAG, "Failed to resolve foreground package", e);
        }

        return null;
    }

    public static Set<String> getSelectedApps(Context context) {
        final SharedPreferences prefs = context != null
                ? PreferenceManager.getDefaultSharedPreferences(context) : mPrefs;
        if (prefs == null) {
            return Collections.emptySet();
        }
        return prefs.getStringSet(KEY_APPS, Collections.emptySet());
    }

    public static void setSelectedApps(Context context, Set<String> packages) {
        PreferenceManager.getDefaultSharedPreferences(context).edit()
                .putStringSet(KEY_APPS, new HashSet<>(packages)).apply();
        requestImmediateCheck();
    }

    private static void requestImmediateCheck() {
        final Handler handler = mHandler;
        if (handler == null) {
            return;
        }
        handler.post(() -> {
            if (mIsMonitoring && mInteractive) {
                mHandler.removeCallbacks(mThermalMonitor);
                mHandler.post(mThermalMonitor);
            }
        });
    }

    private static void registerTaskStackListener() {
        mTaskStackListener = new TaskStackListener() {
            @Override
            public void onTaskStackChanged() {
                requestImmediateCheck();
            }

            @Override
            public void onTaskFocusChanged(int taskId, boolean focused) {
                requestImmediateCheck();
            }
        };
        try {
            ActivityTaskManager.getService().registerTaskStackListener(mTaskStackListener);
        } catch (Exception e) {
            mTaskStackListener = null;
            Log.w(TAG, "Task notifications unavailable; continuing periodic checks", e);
        }
    }

    private static void unregisterTaskStackListener() {
        if (mTaskStackListener != null) {
            try {
                ActivityTaskManager.getService().unregisterTaskStackListener(mTaskStackListener);
            } catch (Exception e) {
                Log.w(TAG, "Failed to unregister task listener", e);
            }
            mTaskStackListener = null;
        }
    }

    private static int[] getThresholds() {
        int warm = TEMP_DEFAULT_WARM;
        int high = TEMP_DEFAULT_HIGH;
        int critical = TEMP_DEFAULT_CRITICAL;

        if (mPrefs != null) {
            warm = mPrefs.getInt(KEY_TEMP_WARM, TEMP_DEFAULT_WARM);
            high = mPrefs.getInt(KEY_TEMP_HIGH, TEMP_DEFAULT_HIGH);
            critical = mPrefs.getInt(KEY_TEMP_CRITICAL, TEMP_DEFAULT_CRITICAL);
        }

        int[] limits = normalizeThresholds(warm, high, critical);
        for (int i = 0; i < limits.length; i++) {
            limits[i] *= 10; // BatteryManager reports tenths of a degree.
        }
        return limits;
    }

    // Only the top warm setting needs a high threshold above TEMP_MAX.
    static int maxHighThreshold(int warm) {
        return Math.max(TEMP_MAX, warm + 1);
    }

    // Shared by the monitor and settings, including preferences saved by older builds.
    static int[] normalizeThresholds(int warm, int high, int critical) {
        warm = Math.max(TEMP_MIN, Math.min(TEMP_MAX, warm));
        high = Math.max(warm + 1, Math.min(maxHighThreshold(warm), high));
        critical = Math.max(high + 1, Math.min(TEMP_MAX + 2, critical));
        return new int[] {warm, high, critical};
    }

    private static void restoreMonitorState() {
        // A process restart can leave sysfs limits in place. A reboot cannot.
        final int boot = Settings.Global.getInt(
                mContext.getContentResolver(), Settings.Global.BOOT_COUNT, -1);
        final boolean sameBoot = boot >= 0 && boot == mPrefs.getInt(KEY_THERMAL_BOOT, -1);
        mCurrentThermalState = sameBoot ? Math.max(STATE_NORMAL, Math.min(STATE_CRITICAL,
                mPrefs.getInt(KEY_THERMAL_STATE, STATE_NORMAL))) : STATE_NORMAL;
        SharedPreferences.Editor editor = mPrefs.edit();
        editor.putInt(KEY_THERMAL_BOOT, boot).putInt(KEY_THERMAL_STATE, mCurrentThermalState);
        for (FrequencyCap cap : CAPS) {
            cap.restore(sameBoot, editor);
        }
        editor.apply();
    }

    private static void updateCaps(int state, boolean canRelax) {
        SharedPreferences.Editor editor = mPrefs.edit();
        boolean changed = false;
        for (FrequencyCap cap : CAPS) {
            changed |= cap.update(state, canRelax, editor);
        }
        if (state != mCurrentThermalState || changed) {
            mCurrentThermalState = state;
            editor.putInt(KEY_THERMAL_STATE, state).apply();
        }
    }

    private static final class FrequencyCap {
        private final String path;
        private final int[] limits;
        private int previous;
        private int applied;

        FrequencyCap(String path, int warm, int high, int critical) {
            this.path = path;
            limits = new int[] {Integer.MAX_VALUE, warm, high, critical};
        }

        boolean isAvailable() {
            return FileUtils.isFileReadable(path) && FileUtils.fileWritable(path);
        }

        void restore(boolean sameBoot, SharedPreferences.Editor editor) {
            previous = sameBoot ? mPrefs.getInt(path + ".previous", 0) : 0;
            applied = sameBoot ? mPrefs.getInt(path + ".applied", 0) : 0;
            if (previous <= applied || (applied != limits[STATE_WARM]
                    && applied != limits[STATE_HIGH] && applied != limits[STATE_CRITICAL])) {
                clear(editor);
            }
        }

        private void clear(SharedPreferences.Editor editor) {
            previous = applied = 0;
            editor.remove(path + ".previous").remove(path + ".applied");
        }

        boolean update(int state, boolean canRelax, SharedPreferences.Editor editor) {
            if ((state == STATE_NORMAL && applied == 0) || !isAvailable()) {
                return false;
            }
            final String value = FileUtils.readOneLine(path);
            if (value == null) return false;
            final int current;
            try {
                current = Integer.parseInt(value.trim());
            } catch (NumberFormatException e) {
                Log.w(TAG, "Invalid frequency at " + path + ": " + value);
                return false;
            }
            if (current <= 0) return false;

            // Power HAL may have changed the same node. Never restore a stale
            // maximum over another writer's lower ceiling.
            boolean changed = false;
            if (applied != 0 && current != applied) {
                clear(editor);
                changed = true;
            }
            final int baseline = applied == 0 ? current : previous;
            final int target = Math.min(limits[state], baseline);
            if (target == current || (target > current && !canRelax)) return changed;
            if (!FileUtils.writeValue(path, Integer.toString(target))) return changed;

            if (target == baseline) {
                clear(editor);
            } else {
                previous = baseline;
                applied = target;
                editor.putInt(path + ".previous", previous).putInt(path + ".applied", applied);
            }
            return true;
        }
    }

    private static Integer getBatteryTemperature() {
        if (mContext == null) {
            Log.e(TAG, "Failed to read battery temperature");
            return null;
        }

        try {
            IntentFilter filter = new IntentFilter(Intent.ACTION_BATTERY_CHANGED);
            Intent batteryStatus = mContext.registerReceiver(null, filter);

            if (batteryStatus == null
                    || !batteryStatus.getBooleanExtra(BatteryManager.EXTRA_PRESENT, false)) {
                Log.e(TAG, "Failed to get battery temperature from battery status");
                return null;
            }

            int temp = batteryStatus.getIntExtra(
                    BatteryManager.EXTRA_TEMPERATURE, Integer.MIN_VALUE);

            if (temp < -400 || temp > 800) {
                Log.w(TAG, "Ignored suspicious temperature reading: " + temp);
                return null;
            }

            return temp;
        } catch (RuntimeException e) {
            Log.e(TAG, "Failed to read battery temperature", e);
            return null;
        }
    }

    private static int getPollingInterval(int temperature) {
        final int[] thresholds = getThresholds();
        if (temperature >= thresholds[2]) return 1000;
        if (temperature >= thresholds[1]) return 1500;
        if (temperature >= thresholds[0]) return 2000;
        return 3000;
    }

    private static void showToast(String message) {
        if (mContext != null) {
            mHandler.post(() -> Toast.makeText(mContext, message, Toast.LENGTH_SHORT).show());
        }
    }

    private static void adjustFrequencies(int temperature) {
        final int[] thresholds = getThresholds();
        final int newState;
        final String stateName;
        if (temperature >= thresholds[2]) {
            newState = STATE_CRITICAL;
            stateName = "CRITICAL";
        } else if (temperature >= thresholds[1]) {
            newState = STATE_HIGH;
            stateName = "HIGH";
        } else if (temperature >= thresholds[0]) {
            newState = STATE_WARM;
            stateName = "WARM";
        } else {
            newState = STATE_NORMAL;
            stateName = "NORMAL";
        }

        final boolean stateChanged = newState != mCurrentThermalState;
        updateCaps(newState, true);
        if (stateChanged) {
            float tempCelsius = temperature / 10.0f;
            Log.i(TAG, String.format("%s | Temp: %.1f°C | Requested: %s",
                    mThrottledPackage, tempCelsius, stateName));
            if (newState > STATE_NORMAL) {
                showToast(String.format("Thermal Throttling: %s (%.1f°C)", stateName, tempCelsius));
            }
            ThermalLimiterTileService.updateTileState(stateName, tempCelsius);
        }
    }

    private static boolean isInteractive() {
        return mContext != null && mInteractive;
    }

    private static void seedInteractiveState() {
        final DisplayManager dm = mContext.getSystemService(DisplayManager.class);
        final Display display = dm != null ? dm.getDisplay(Display.DEFAULT_DISPLAY) : null;
        mInteractive = display == null || display.getState() == Display.STATE_ON;
    }

    private static void registerScreenReceiver() {
        mScreenReceiver = new BroadcastReceiver() {
            @Override
            public void onReceive(Context context, Intent intent) {
                if (!mIsMonitoring) {
                    return;
                }
                if (Intent.ACTION_SCREEN_OFF.equals(intent.getAction())) {
                    mInteractive = false;
                    mHandler.removeCallbacks(mThermalMonitor);
                    releaseThrottle();
                } else if (Intent.ACTION_SCREEN_ON.equals(intent.getAction())) {
                    mInteractive = true;
                    mHandler.removeCallbacks(mThermalMonitor);
                    mHandler.post(mThermalMonitor);
                }
            }
        };

        final IntentFilter filter = new IntentFilter();
        filter.addAction(Intent.ACTION_SCREEN_ON);
        filter.addAction(Intent.ACTION_SCREEN_OFF);
        mContext.registerReceiver(mScreenReceiver, filter, Context.RECEIVER_NOT_EXPORTED);
    }

    private static void unregisterScreenReceiver() {
        if (mContext != null && mScreenReceiver != null) {
            try {
                mContext.unregisterReceiver(mScreenReceiver);
            } catch (IllegalArgumentException e) {
                // Never registered, nothing to do
            }
        }
        mScreenReceiver = null;
    }

    public static String getStatusSummary(Context context) {
        final SharedPreferences prefs = PreferenceManager.getDefaultSharedPreferences(context);
        if (!prefs.getBoolean(DeviceExtras.KEY_THERMAL_LIMITER, false)) {
            return context.getString(R.string.accessibility_quick_settings_off);
        }
        if (getSelectedApps(context).isEmpty()) {
            return context.getString(R.string.thermal_limiter_status_no_apps);
        }
        if (mCurrentThermalState == STATE_NORMAL) {
            return context.getString(R.string.thermal_limiter_status_idle);
        }
        return context.getString(R.string.thermal_limiter_status_throttling);
    }

    @Override
    public boolean onPreferenceChange(Preference preference, Object newValue) {
        Boolean enabled = (Boolean) newValue;

        if (enabled) {
            startMonitoring(preference.getContext());
        } else {
            stopMonitoring();
        }

        return true;
    }
}
