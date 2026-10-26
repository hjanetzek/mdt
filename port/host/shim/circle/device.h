//
// circle/device.h - Circle's CDevice as far as the port's MIDI code uses it
// (Linux host build): devices with properties (product name, ...)
//
#ifndef _circle_device_h
#define _circle_device_h

#include <circle/types.h>

class CDevice
{
public:
	enum TProperty
	{
		PropertyVendor,
		PropertyProduct,
		PropertySerialNumber
	};

	typedef void TRemovedHandler (CDevice *pDevice, void *pContext);
	typedef void *TRegistrationHandle;

	virtual ~CDevice (void)		{}

	// "" if unknown
	virtual const char *GetProperty (TProperty Property) const	{ return ""; }
};

#endif
