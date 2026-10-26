//
// MDTActivity.java
//
// The activity of MicroDexed-touch on Android: a NativeActivity (libmdt.so,
// android/main.cpp) with what needs Java:
//  - USB MIDI devices: MidiManager finds and opens them (also when plugged
//    in later); the native side reads and writes them with AMidi
//    (android/amidi.cpp)
//  - the Maschine Jam (USB HID): UsbManager asks for the permission, opens
//    it and claims its HID interface; the native side reads and writes it
//    (android/usbhid.cpp)
//  - full screen: the system bars hidden (swipe from the edge shows them)
//
package org.mdtport.microdexedtouch;

import android.app.NativeActivity;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.hardware.usb.UsbConstants;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbEndpoint;
import android.hardware.usb.UsbInterface;
import android.hardware.usb.UsbManager;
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
	private static native void nativeHidOpened (int fd, int iface, int endpointIn, int endpointOut, int maxIn);
	private static native void nativeHidClosed ();

	private static final int JAM_VENDOR = 0x17cc, JAM_PRODUCT = 0x1500;
	private static final String ACTION_USB_PERMISSION = "org.mdtport.microdexedtouch.USB_PERMISSION";

	private UsbManager usbManager;
	private UsbDevice jam;				// opened
	private UsbDeviceConnection jamConnection;
	private UsbInterface jamInterface;

	private MidiManager midiManager;
	private final HashMap<Integer, MidiDevice> devices = new HashMap<> ();
	private final Handler handler = new Handler (Looper.getMainLooper ());

	@Override
	protected void onCreate (Bundle savedInstanceState)
	{
		super.onCreate (savedInstanceState);

		startUsb ();
		handleUsbIntent (getIntent ());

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

	// ---- the Maschine Jam (USB HID) ----

	private final BroadcastReceiver usbReceiver = new BroadcastReceiver ()
	{
		@Override
		public void onReceive (Context context, Intent intent)
		{
			@SuppressWarnings ("deprecation")	// the typed variant needs Android 13
			UsbDevice device = (UsbDevice) intent.getParcelableExtra (UsbManager.EXTRA_DEVICE);
			if (device == null || !isJam (device))
			{
				return;
			}

			String action = intent.getAction ();
			if (UsbManager.ACTION_USB_DEVICE_ATTACHED.equals (action))
			{
				requestJam (device);
			}
			else if (UsbManager.ACTION_USB_DEVICE_DETACHED.equals (action))
			{
				closeJam (device);
			}
			else if (ACTION_USB_PERMISSION.equals (action)
				 && intent.getBooleanExtra (UsbManager.EXTRA_PERMISSION_GRANTED, false))
			{
				openJam (device);
			}
		}
	};

	// started (or resumed, singleTask) for a plugged in Jam (res/xml/device_filter.xml):
	// the permission comes with the intent
	@Override
	protected void onNewIntent (Intent intent)
	{
		super.onNewIntent (intent);
		setIntent (intent);
		handleUsbIntent (intent);
	}

	private void handleUsbIntent (Intent intent)
	{
		if (usbManager == null || intent == null
		    || !UsbManager.ACTION_USB_DEVICE_ATTACHED.equals (intent.getAction ()))
		{
			return;
		}

		@SuppressWarnings ("deprecation")
		UsbDevice device = (UsbDevice) intent.getParcelableExtra (UsbManager.EXTRA_DEVICE);
		if (device != null && isJam (device))
		{
			requestJam (device);
		}
	}

	private static boolean isJam (UsbDevice device)
	{
		return device.getVendorId () == JAM_VENDOR && device.getProductId () == JAM_PRODUCT;
	}

	private void startUsb ()
	{
		usbManager = (UsbManager) getSystemService (USB_SERVICE);
		if (usbManager == null)
		{
			return;
		}

		IntentFilter filter = new IntentFilter ();
		filter.addAction (UsbManager.ACTION_USB_DEVICE_ATTACHED);
		filter.addAction (UsbManager.ACTION_USB_DEVICE_DETACHED);
		filter.addAction (ACTION_USB_PERMISSION);
		registerReceiver (usbReceiver, filter, Context.RECEIVER_EXPORTED);

		for (UsbDevice device : usbManager.getDeviceList ().values ())
		{
			if (isJam (device))
			{
				requestJam (device);
			}
		}
	}

	private void requestJam (UsbDevice device)
	{
		if (usbManager.hasPermission (device))
		{
			openJam (device);

			return;
		}

		Intent intent = new Intent (ACTION_USB_PERMISSION).setPackage (getPackageName ());
		PendingIntent permission = PendingIntent.getBroadcast (this, 0, intent, PendingIntent.FLAG_MUTABLE);
		usbManager.requestPermission (device, permission);
	}

	private void openJam (UsbDevice device)
	{
		if (jam != null)
		{
			return;
		}

		// the HID interface: interrupt IN, interrupt OUT (optional)
		for (int i = 0; i < device.getInterfaceCount (); i++)
		{
			UsbInterface iface = device.getInterface (i);
			if (iface.getInterfaceClass () != UsbConstants.USB_CLASS_HID)
			{
				continue;
			}

			UsbEndpoint in = null, out = null;
			for (int e = 0; e < iface.getEndpointCount (); e++)
			{
				UsbEndpoint endpoint = iface.getEndpoint (e);
				if (endpoint.getType () != UsbConstants.USB_ENDPOINT_XFER_INT)
				{
					continue;
				}
				if (endpoint.getDirection () == UsbConstants.USB_DIR_IN)
				{
					in = endpoint;
				}
				else
				{
					out = endpoint;
				}
			}
			if (in == null)
			{
				continue;
			}

			UsbDeviceConnection connection = usbManager.openDevice (device);
			if (connection == null)
			{
				return;
			}
			if (!connection.claimInterface (iface, true))
			{
				connection.close ();

				return;
			}

			jam = device;
			jamConnection = connection;
			jamInterface = iface;
			nativeHidOpened (connection.getFileDescriptor (), iface.getId (), in.getAddress (),
					 out != null ? out.getAddress () : 0, in.getMaxPacketSize ());

			return;
		}
	}

	private void closeJam (UsbDevice device)
	{
		if (jam == null || !jam.getDeviceName ().equals (device.getDeviceName ()))
		{
			return;
		}

		nativeHidClosed ();
		jamConnection.releaseInterface (jamInterface);
		jamConnection.close ();
		jam = null;
		jamConnection = null;
		jamInterface = null;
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
