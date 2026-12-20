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

import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.view.MenuItem;
import androidx.preference.Preference;
import androidx.preference.PreferenceManager;
import androidx.preference.SeekBarPreference;
import androidx.preference.SwitchPreferenceCompat;
import androidx.preference.TwoStatePreference;

import org.neoteric.device.DeviceExtras.FileUtils;
import org.neoteric.device.DeviceExtras.R;

import com.android.settingslib.widget.SettingsBasePreferenceFragment;

import java.util.Set;

public class DeviceExtras extends SettingsBasePreferenceFragment
        implements Preference.OnPreferenceChangeListener,
        SharedPreferences.OnSharedPreferenceChangeListener {
    public static final String KEY_THERMAL_LIMITER = "thermal_limiter";
    public static final String KEY_THERMAL_APPS_PICKER = "thermal_limiter_apps_picker";

    private SharedPreferences mPrefs;
    private TwoStatePreference mThermalLimiter;

    private Preference mThermalAppsPicker;
    private SeekBarPreference mTempWarm;
    private SeekBarPreference mTempHigh;
    private SeekBarPreference mTempCritical;

    @Override
    public void onCreatePreferences(Bundle savedInstanceState, String rootKey) {
        mPrefs = PreferenceManager.getDefaultSharedPreferences(requireContext());
        addPreferencesFromResource(R.xml.main);
        getActivity().getActionBar().setDisplayHomeAsUpEnabled(true);

        // Thermal Limiter
        mThermalLimiter = (TwoStatePreference) findPreference(KEY_THERMAL_LIMITER);
        mThermalAppsPicker = findPreference(KEY_THERMAL_APPS_PICKER);
        mTempWarm = (SeekBarPreference) findPreference(ThermalLimiter.KEY_TEMP_WARM);
        mTempHigh = (SeekBarPreference) findPreference(ThermalLimiter.KEY_TEMP_HIGH);
        mTempCritical = (SeekBarPreference) findPreference(ThermalLimiter.KEY_TEMP_CRITICAL);

        if (ThermalLimiter.isSupported()) {
            mThermalLimiter.setChecked(mPrefs.getBoolean(KEY_THERMAL_LIMITER, false));
            mThermalLimiter.setOnPreferenceChangeListener(new ThermalLimiter());

            mThermalAppsPicker.setOnPreferenceClickListener(preference -> {
                startActivity(new Intent(getContext(), ThermalAppsActivity.class));
                return true;
            });

            mTempWarm.setOnPreferenceChangeListener(this);
            mTempHigh.setOnPreferenceChangeListener(this);
            mTempCritical.setOnPreferenceChangeListener(this);
            updateThresholds(null, mTempWarm.getValue(), mTempHigh.getValue(),
                    mTempCritical.getValue());
        } else {
            final Preference category = findPreference("thermal");
            if (category != null) {
                getPreferenceScreen().removePreference(category);
            }
            mThermalLimiter = null;
            mThermalAppsPicker = null;
        }
    }

    @Override
    public void onStart() {
        super.onStart();
        if (mThermalLimiter != null) {
            mPrefs.registerOnSharedPreferenceChangeListener(this);
            // The quick settings tile can change the switch while this screen is stopped.
            mThermalLimiter.setChecked(mPrefs.getBoolean(KEY_THERMAL_LIMITER, false));
        }
    }

    @Override
    public void onStop() {
        if (mThermalLimiter != null) {
            mPrefs.unregisterOnSharedPreferenceChangeListener(this);
        }
        super.onStop();
    }

    @Override
    public void onSharedPreferenceChanged(SharedPreferences prefs, String key) {
        if (mThermalLimiter != null && (key == null || KEY_THERMAL_LIMITER.equals(key))) {
            mThermalLimiter.setChecked(prefs.getBoolean(KEY_THERMAL_LIMITER, false));
            ThermalLimiterTileService.refreshTile();
        }
    }

    @Override
    public boolean onPreferenceChange(Preference preference, Object newValue) {
        final int value = (Integer) newValue;
        int warm = mTempWarm.getValue();
        int high = mTempHigh.getValue();
        int critical = mTempCritical.getValue();

        if (preference == mTempWarm) {
            warm = value;
        } else if (preference == mTempHigh) {
            high = value;
            warm = Math.min(warm, high - 1);
        } else if (preference == mTempCritical) {
            critical = value;
            high = Math.min(high, critical - 1);
            warm = Math.min(warm, high - 1);
        } else {
            return false;
        }
        updateThresholds(preference, warm, high, critical);
        return true;
    }

    private void updateThresholds(Preference changed, int warm, int high, int critical) {
        final int[] limits = ThermalLimiter.normalizeThresholds(warm, high, critical);
        mTempHigh.setMax(ThermalLimiter.maxHighThreshold(limits[0]));
        // AndroidX commits the edited slider after its change listener returns.
        if (changed != mTempWarm) mTempWarm.setValue(limits[0]);
        if (changed != mTempHigh) mTempHigh.setValue(limits[1]);
        if (changed != mTempCritical) mTempCritical.setValue(limits[2]);
        updateThresholdSummary(mTempWarm, R.string.thermal_limiter_temp_summary, limits[0]);
        updateThresholdSummary(mTempHigh, R.string.thermal_limiter_temp_high_summary, limits[1]);
        updateThresholdSummary(mTempCritical,
                R.string.thermal_limiter_temp_critical_summary, limits[2]);
    }

    private void updateThresholdSummary(SeekBarPreference preference, int resId, int value) {
        preference.setSummary(getString(resId, value));
    }

    private void updateAppsPickerSummary() {
        if (mThermalAppsPicker == null) {
            return;
        }
        final Set<String> selected = ThermalLimiter.getSelectedApps(getContext());
        if (selected.isEmpty()) {
            mThermalAppsPicker.setSummary(R.string.thermal_limiter_apps_none);
        } else {
            mThermalAppsPicker.setSummary(getResources().getQuantityString(
                    R.plurals.thermal_limiter_apps_selected, selected.size(), selected.size()));
        }
    }

    @Override
    public void onResume() {
        super.onResume();
        updateAppsPickerSummary();
    }

    @Override
    public boolean onOptionsItemSelected(MenuItem item) {
        switch (item.getItemId()) {
        // Respond to the action bar's Up/Home button
        case android.R.id.home:
            getActivity().finish();
            return true;
        }
        return super.onOptionsItemSelected(item);
    }
}
