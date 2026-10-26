//
// MDTActivity.java
//
// The activity of MicroDexed-touch on Android: a NativeActivity (libmdt.so,
// android/main.cpp) with what needs Java:
//  - USB MIDI devices: MidiManager finds and opens them (also when plugged
//    in later); the native side reads and writes them with AMidi
//    (android/amidi.cpp)
//  - full screen: the system bars hidden (swipe from the edge shows them)
//
package org.mdtport.microdexedtouch;

import android.app.NativeActivity;
import android.media.midi.MidiDevice;
import android.media.midi.MidiDeviceInfo;
import android.media.midi.MidiManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import java.util.HashMap;

public class MDTActivity extends NativeActivity
{
	// libmdt.so: NativeActivity loads it too, but JNI finds the native
	// methods only in libraries loaded by System.loadLibrary()
	static
	{
		System.loadLibrary ("mdt");
	}

	private static native void nativeMidiDeviceOpened (MidiDevice device, int id, String name);
	private static native void nativeMidiDeviceClosed (int id);

	private MidiManager midiManager;
	private final HashMap<Integer, MidiDevice> devices = new HashMap<> ();
	private final Handler handler = new Handler (Looper.getMainLooper ());

	@Override
	protected void onCreate (Bundle savedInstanceState)
	{
		super.onCreate (savedInstanceState);

		midiManager = (MidiManager) getSystemService (MIDI_SERVICE);
		if (midiManager == null)
		{
			return;
		}

		midiManager.registerDeviceCallback (new MidiManager.DeviceCallback ()
		{
			@Override
			public void onDeviceAdded (MidiDeviceInfo info)
			{
				open (info);
			}

			@Override
			public void onDeviceRemoved (MidiDeviceInfo info)
			{
				close (info.getId ());
			}
		}, handler);

		for (MidiDeviceInfo info : midiManager.getDevices ())
		{
			open (info);
		}
	}

	@Override
	protected void onDestroy ()
	{
		// MDT keeps running until the process ends, the devices are closed
		// with it
		super.onDestroy ();
	}

	private void open (final MidiDeviceInfo info)
	{
		// USB devices only (not e.g. the system's virtual synthesizer)
		if (info.getType () != MidiDeviceInfo.TYPE_USB || devices.containsKey (info.getId ()))
		{
			return;
		}

		midiManager.openDevice (info, device ->
		{
			if (device == null)
			{
				return;
			}
			devices.put (info.getId (), device);

			// the product name, as Linux reports it (e.g. "My Kontrol M32")
			String name = info.getProperties ().getString (MidiDeviceInfo.PROPERTY_PRODUCT);
			if (name == null || name.isEmpty ())
			{
				name = info.getProperties ().getString (MidiDeviceInfo.PROPERTY_NAME);
			}
			nativeMidiDeviceOpened (device, info.getId (), name != null ? name : "USB MIDI");
		}, handler);
	}

	private void close (int id)
	{
		MidiDevice device = devices.remove (id);
		if (device == null)
		{
			return;
		}

		nativeMidiDeviceClosed (id);
		try
		{
			device.close ();
		}
		catch (java.io.IOException e)
		{
		}
	}

	@Override
	public void onWindowFocusChanged (boolean hasFocus)
	{
		super.onWindowFocusChanged (hasFocus);
		if (hasFocus)
		{
			hideSystemBars ();
		}
	}

	private void hideSystemBars ()
	{
		if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R)
		{
			WindowInsetsController controller = getWindow ().getInsetsController ();
			if (controller != null)
			{
				controller.hide (WindowInsets.Type.systemBars ());
				controller.setSystemBarsBehavior (WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
			}
		}
		else
		{
			getWindow ().getDecorView ().setSystemUiVisibility (
				View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_FULLSCREEN
				| View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
				| View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
		}
	}
}
