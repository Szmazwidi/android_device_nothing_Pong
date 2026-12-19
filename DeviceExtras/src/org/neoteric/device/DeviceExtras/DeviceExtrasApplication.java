/*
* Copyright (C) 2016 The OmniROM Project
* Copyright (C) 2021 The dot X Project
* Copyright (C) 2018-2021 crDroid Android Project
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

import android.app.Application;

import androidx.preference.PreferenceManager;

public final class DeviceExtrasApplication extends Application {
    @Override
    public void onCreate() {
        super.onCreate();

        // LOCKED_BOOT_COMPLETED is not replayed after a persistent process restart.
        if (PreferenceManager.getDefaultSharedPreferences(this)
                .getBoolean(DeviceExtras.KEY_THERMAL_LIMITER, false)) {
            ThermalLimiter.startMonitoring(this);
        }
    }
}
