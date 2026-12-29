//
// zynboard.cpp
//
#include "zynboard.h"
#include "zynmcp.h"
#include <Arduino.h>
#include <circle/logger.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <algorithm>
#include <vector>
#ifdef MDT_GPIOD
#include <gpiod.h>
#endif

LOGMODULE ("zynboard");

static const u8 GPIOA = 0x12;
static const unsigned BurstMs = 50;	// after an edge: every sample is a transfer
static const unsigned RefreshMs = 100;	// at least one transfer this often

CZynBoard::CZynBoard (void)
{
}

CZynBoard::~CZynBoard (void)
{
#ifdef MDT_GPIOD
	if (m_pEvents)
	{
		gpiod_edge_event_buffer_free (m_pEvents);
	}
	if (m_pRequest)
	{
		gpiod_line_request_release (m_pRequest);
	}
	if (m_pChip)
	{
		gpiod_chip_close (m_pChip);
	}
#endif
	if (m_nFD >= 0)
	{
		close (m_nFD);
	}
}

bool CZynBoard::Open (const char *pOptions, CZynMCP23017 *pMCP)
{
	std::string Bus = "/dev/i2c-1", Chip, Int = "27:4";
	std::string Options = pOptions ? pOptions : "";
	size_t nPos = 0;
	while (nPos < Options.size ())
	{
		size_t nEnd = Options.find (',', nPos);
		if (nEnd == std::string::npos)
		{
			nEnd = Options.size ();
		}
		std::string Option = Options.substr (nPos, nEnd - nPos);
		nPos = nEnd + 1;
		if (Option.empty ())
		{
			continue;
		}
		size_t nEq = Option.find ('=');
		std::string Key = Option.substr (0, nEq), Value = nEq == std::string::npos ? "" : Option.substr (nEq + 1);
		if (Key == "i2c")		Bus = Value;
		else if (Key == "addr")		m_nAddress = strtoul (Value.c_str (), nullptr, 0);
		else if (Key == "chip")		Chip = Value;
		else if (Key == "int")		Int = Value;
		else
		{
			LOGERR ("--input zynthian: unknown option %s (i2c=, addr=, chip=, int=)", Option.c_str ());

			return false;
		}
	}

	m_Bus = Bus;
	m_nFD = open (Bus.c_str (), O_RDWR | O_CLOEXEC);
	if (m_nFD < 0)
	{
		LOGERR ("%s: %s (group i2c? the i2c-dev module, dtparam=i2c_arm=on)", Bus.c_str (), strerror (errno));

		return false;
	}

	// is it there? (GPIOA, GPIOB)
	u8 ucRegister = GPIOA, Data[2];
	if (Transfer (&ucRegister, 1, Data, 2) != 2)
	{
		LOGERR ("%s: no MCP23017 at 0x%02X", Bus.c_str (), m_nAddress);

		return false;
	}

	bool bInterrupts = false;
	unsigned nLineA, nLineB;
	if (Int != "none" && sscanf (Int.c_str (), "%u:%u", &nLineA, &nLineB) == 2)
	{
		bInterrupts = OpenInterrupts (Chip, nLineA, nLineB);
	}
	else if (Int != "none")
	{
		LOGERR ("--input zynthian: int=%s: INTA:INTB lines (e.g. 27:4) or none", Int.c_str ());

		return false;
	}
	pMCP->SetInterruptOnChange (bInterrupts);

	LOGNOTE ("MCP23017 at %s 0x%02X, %s", Bus.c_str (), m_nAddress,
		 bInterrupts ? "sampled after INTA/INTB edges" : "polled");

	return true;
}

#ifdef MDT_GPIOD

bool CZynBoard::OpenInterrupts (const std::string &Chip, unsigned nLineA, unsigned nLineB)
{
	// the SoC's GPIO chip: its label, else the first one
	std::vector<std::string> Chips;
	if (!Chip.empty ())
	{
		Chips.push_back (Chip.find ('/') == std::string::npos ? "/dev/" + Chip : Chip);
	}
	else if (DIR *pDir = opendir ("/dev"))
	{
		while (dirent *pEntry = readdir (pDir))
		{
			if (strncmp (pEntry->d_name, "gpiochip", 8) == 0)
			{
				Chips.push_back (std::string ("/dev/") + pEntry->d_name);
			}
		}
		closedir (pDir);
		std::sort (Chips.begin (), Chips.end (), [] (const std::string &a, const std::string &b)
			   { return atoi (a.c_str () + 13) < atoi (b.c_str () + 13); });
	}
	// the given chip, else the one labelled as the SoC's, else the first
	for (unsigned nPass = 0; nPass < 2 && !m_pChip; nPass++)
	{
		for (const std::string &Path : Chips)
		{
			gpiod_chip *pChip = gpiod_chip_open (Path.c_str ());
			if (!pChip)
			{
				continue;
			}
			std::string Label;
			if (gpiod_chip_info *pInfo = gpiod_chip_get_info (pChip))
			{
				Label = gpiod_chip_info_get_label (pInfo);
				gpiod_chip_info_free (pInfo);
			}
			bool bSoC = Label.find ("bcm2711") != std::string::npos || Label.find ("bcm2835") != std::string::npos
				    || Label.find ("bcm2712") != std::string::npos;
			if (nPass == 1 || bSoC || !Chip.empty ())
			{
				m_pChip = pChip;
				m_Chip = Path + " (" + Label + ")";
				break;
			}
			gpiod_chip_close (pChip);
		}
	}
	if (!m_pChip)
	{
		LOGWARN ("No GPIO chip (group gpio?): polled");

		return false;
	}

	gpiod_line_settings *pSettings = gpiod_line_settings_new ();
	gpiod_line_config *pLineConfig = gpiod_line_config_new ();
	gpiod_request_config *pRequestConfig = gpiod_request_config_new ();
	if (pSettings && pLineConfig && pRequestConfig)
	{
		// both edges: the polarity does not matter (MDT sets active low)
		gpiod_line_settings_set_direction (pSettings, GPIOD_LINE_DIRECTION_INPUT);
		gpiod_line_settings_set_edge_detection (pSettings, GPIOD_LINE_EDGE_BOTH);
		gpiod_line_settings_set_bias (pSettings, GPIOD_LINE_BIAS_PULL_UP);
		m_nLines[0] = nLineA;
		m_nLines[1] = nLineB;
		unsigned Offsets[2] = {nLineA, nLineB};
		gpiod_line_config_add_line_settings (pLineConfig, Offsets, 2, pSettings);
		gpiod_request_config_set_consumer (pRequestConfig, "mdt-zynthian");
		m_pRequest = gpiod_chip_request_lines (m_pChip, pRequestConfig, pLineConfig);
	}
	int nError = errno;
	if (pSettings)		gpiod_line_settings_free (pSettings);
	if (pLineConfig)	gpiod_line_config_free (pLineConfig);
	if (pRequestConfig)	gpiod_request_config_free (pRequestConfig);
	if (!m_pRequest)
	{
		LOGWARN ("%s: lines %u, %u: %s: polled", m_Chip.c_str (), nLineA, nLineB, strerror (nError));

		return false;
	}

	m_pEvents = gpiod_edge_event_buffer_new (16);
	m_nEventFD = gpiod_line_request_get_fd (m_pRequest);
	LOGNOTE ("INTA/INTB: %s lines %u, %u", m_Chip.c_str (), nLineA, nLineB);

	return m_pEvents != nullptr;
}

bool CZynBoard::PendingEdges (void)
{
	pollfd Poll = {m_nEventFD, POLLIN, 0};
	if (poll (&Poll, 1, 0) <= 0 || !(Poll.revents & POLLIN))
	{
		return false;
	}

	int n = gpiod_line_request_read_edge_events (m_pRequest, m_pEvents, 16);
	if (n > 0)
	{
		m_nEdges.fetch_add (n, std::memory_order_relaxed);
	}

	return true;
}

#else

bool CZynBoard::OpenInterrupts (const std::string &Chip, unsigned nLineA, unsigned nLineB)
{
	(void) Chip; (void) nLineA; (void) nLineB;
	LOGNOTE ("Built without libgpiod: INTA/INTB unused, polled");

	return false;
}

bool CZynBoard::PendingEdges (void)
{
	return false;
}

#endif

int CZynBoard::Transfer (const u8 *pWrite, unsigned nWriteCount, u8 *pRead, unsigned nReadCount)
{
	i2c_msg Msgs[2];
	unsigned nMsgs = 0;
	if (nWriteCount)
	{
		Msgs[nMsgs++] = {(__u16) m_nAddress, 0, (__u16) nWriteCount, const_cast<u8 *> (pWrite)};
	}
	if (nReadCount)
	{
		Msgs[nMsgs++] = {(__u16) m_nAddress, I2C_M_RD, (__u16) nReadCount, pRead};
	}
	if (!nMsgs)
	{
		return 0;
	}
	i2c_rdwr_ioctl_data Data = {Msgs, nMsgs};
	if (ioctl (m_nFD, I2C_RDWR, &Data) != (int) nMsgs)
	{
		if (m_nErrors.fetch_add (1, std::memory_order_relaxed) == 0)
		{
			LOGWARN ("%s 0x%02X: %s", m_Bus.c_str (), m_nAddress, strerror (errno));
		}

		return -1;
	}
	m_nTransfers.fetch_add (1, std::memory_order_relaxed);

	return nReadCount ? nReadCount : nWriteCount;
}

int CZynBoard::Write (const u8 *pBuffer, unsigned nCount)
{
	m_bCacheValid = false;

	return Transfer (pBuffer, nCount, nullptr, 0);
}

// CMDTInput's sample (GPIOA and GPIOB) from the last transfer while nothing
// changed; anything else goes to the bus
int CZynBoard::WriteRead (const u8 *pWrite, unsigned nWriteCount, u8 *pRead, unsigned nReadCount)
{
	const bool bSample = nWriteCount == 1 && pWrite[0] == GPIOA && nReadCount == 2;
	if (!bSample || !m_pRequest)
	{
		return Transfer (pWrite, nWriteCount, pRead, nReadCount);
	}

	unsigned nNow = millis ();
	if (PendingEdges ())
	{
		m_nBurstUntil = nNow + BurstMs;
	}
	if (   m_bCacheValid
	    && (int) (nNow - m_nBurstUntil) >= 0
	    && nNow - m_nLastTransfer < RefreshMs)
	{
		memcpy (pRead, m_Cache, 2);
		m_nCached.fetch_add (1, std::memory_order_relaxed);

		return 2;
	}

	int nResult = Transfer (pWrite, nWriteCount, pRead, nReadCount);
	if (nResult == 2)
	{
		memcpy (m_Cache, pRead, 2);
		m_bCacheValid = true;
		m_nLastTransfer = nNow;
	}
	else
	{
		m_bCacheValid = false;
	}

	return nResult;
}

void CZynBoard::Describe (std::string *pReply) const
{
	char Text[256];
	snprintf (Text, sizeof Text, "zynthian %s 0x%02X int %s%s transfers %u cached %u edges %u errors %u",
		  m_Bus.c_str (), m_nAddress, m_pRequest ? m_Chip.c_str () : "none",
		  m_pRequest ? (" " + std::to_string (m_nLines[0]) + ":" + std::to_string (m_nLines[1])).c_str () : "",
		  m_nTransfers.load (), m_nCached.load (), m_nEdges.load (), m_nErrors.load ());
	*pReply = Text;
}
