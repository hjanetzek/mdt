//
// wire.cpp
//
// Arduino TwoWire on Circle, see Wire.h.
//
#include "Wire.h"
#include <circle/i2cmaster.h>

TwoWire::TwoWire (unsigned nBus)
:	m_nBus (nBus),
	m_pI2C (nullptr),
	m_ucAddress (0),
	m_bTransmitting (false),
	m_bPending (false),
	m_nTxLength (0),
	m_nRxLength (0),
	m_nRxIndex (0)
{
}

void TwoWire::begin (void)
{
	if (m_pI2C)
	{
		return;
	}

	m_pI2C = new CI2CMaster (m_nBus, TRUE);		// 400 kHz
	if (!m_pI2C->Initialize ())
	{
		delete m_pI2C;
		m_pI2C = nullptr;
	}
}

void TwoWire::setClock (uint32_t frequency)
{
	if (m_pI2C)
	{
		m_pI2C->SetClock (frequency);
	}
}

void TwoWire::beginTransmission (uint8_t address)
{
	m_ucAddress = address;
	m_bTransmitting = true;
	m_bPending = false;
	m_nTxLength = 0;
}

// returns 0: success, 1: data too long, 2: NACK on address, 3: NACK on data,
// 4: other error
uint8_t TwoWire::endTransmission (uint8_t sendStop)
{
	m_bTransmitting = false;

	if (!m_pI2C)
	{
		return 4;
	}

	if (!sendStop)
	{
		m_bPending = true;	// sent with the following requestFrom()

		return 0;
	}

	int nResult = m_pI2C->Write (m_ucAddress, m_TxBuffer, m_nTxLength);
	if (nResult == (int) m_nTxLength)
	{
		return 0;
	}

	return nResult == -I2C_MASTER_ERROR_NACK ? 2 : 4;
}

uint8_t TwoWire::requestFrom (uint8_t address, uint8_t quantity, uint8_t sendStop)
{
	m_nRxLength = 0;
	m_nRxIndex = 0;

	if (!m_pI2C || quantity == 0)
	{
		return 0;
	}

	if (quantity > BUFFER_LENGTH)
	{
		quantity = BUFFER_LENGTH;
	}

	int nResult;
	if (m_bPending && m_ucAddress == address)
	{
		m_bPending = false;
		nResult = m_pI2C->WriteReadRepeatedStart (address, m_TxBuffer, m_nTxLength,
							  m_RxBuffer, quantity);
	}
	else
	{
		m_bPending = false;
		nResult = m_pI2C->Read (address, m_RxBuffer, quantity);
	}

	if (nResult < 0)
	{
		return 0;
	}

	m_nRxLength = quantity;

	return quantity;
}

size_t TwoWire::write (uint8_t data)
{
	if (!m_bTransmitting || m_nTxLength >= BUFFER_LENGTH)
	{
		return 0;
	}

	m_TxBuffer[m_nTxLength++] = data;

	return 1;
}

size_t TwoWire::write (const uint8_t *data, size_t quantity)
{
	size_t i;
	for (i = 0; i < quantity; i++)
	{
		if (!write (data[i]))
		{
			break;
		}
	}

	return i;
}

int TwoWire::read (void)
{
	if (m_nRxIndex >= m_nRxLength)
	{
		return -1;
	}

	return m_RxBuffer[m_nRxIndex++];
}

int TwoWire::peek (void)
{
	if (m_nRxIndex >= m_nRxLength)
	{
		return -1;
	}

	return m_RxBuffer[m_nRxIndex];
}

TwoWire Wire (1);
