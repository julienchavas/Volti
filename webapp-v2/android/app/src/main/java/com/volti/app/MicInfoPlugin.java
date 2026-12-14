package com.volti.app;

import android.content.Context;
import android.media.AudioManager;
import android.media.MicrophoneInfo;
import android.os.Build;
import android.util.Pair;
import com.getcapacitor.JSArray;
import com.getcapacitor.JSObject;
import com.getcapacitor.Plugin;
import com.getcapacitor.PluginCall;
import com.getcapacitor.PluginMethod;
import com.getcapacitor.annotation.CapacitorPlugin;

/**
 * Micros du téléphone déclarés par le fabricant (Android 9+) : type, emplacement et courbe de réponse,
 * pour compenser la calibration de la pièce. La courbe est souvent vide : l'app mesure alors sans compensation.
 */
@CapacitorPlugin(name = "MicInfo")
public class MicInfoPlugin extends Plugin {

    @PluginMethod
    public void getMicrophones(PluginCall call) {
        JSArray mics = new JSArray();
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            try {
                AudioManager am = (AudioManager) getContext().getSystemService(Context.AUDIO_SERVICE);
                for (MicrophoneInfo m : am.getMicrophones()) {
                    JSArray response = new JSArray();
                    for (Pair<Float, Float> p : m.getFrequencyResponse()) {
                        if (p.first == null || p.second == null || p.first.isNaN() || p.second.isNaN()) continue;
                        JSArray pt = new JSArray();
                        pt.put(p.first.doubleValue());
                        pt.put(p.second.doubleValue());
                        response.put(pt);
                    }
                    JSObject o = new JSObject();
                    o.put("type", m.getType());
                    o.put("address", m.getAddress());
                    o.put("description", m.getDescription());
                    o.put("location", m.getLocation());
                    o.put("response", response);
                    mics.put(o);
                }
            } catch (Exception e) {
                call.reject("Micros illisibles : " + e.getMessage());
                return;
            }
        }
        JSObject ret = new JSObject();
        ret.put("mics", mics);
        call.resolve(ret);
    }
}
