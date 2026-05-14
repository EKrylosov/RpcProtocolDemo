/*
*********************************************************************************************************
*
*                   (c) Copyright 2023-2026, INNOPOL, Samara. Russia.
*                                    All Rights Reserved
*
*
* Project     : RpcProtocolDemo
*
* Filemane    : DataLink.cpp
*
* Target      : ESP32
* For         : Arduino
*
* Description : Реализация канального уровня
*
*
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*
*                                         REVISION HISTORY
*
*
* Created     : Крылосов Е.Н.
* By          : 15.05.2026
*
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                              INCLUDES
*********************************************************************************************************
*/

#include "DataLink.h"

/*
*********************************************************************************************************
*                                              CONSTANTS
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                            LOCAL DATA TYPES
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                            LOCAL VARIABLES
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                      LOCAL FUNCTION PROTOTYPES
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                           GLOBAL FUNCTIONS
*********************************************************************************************************
*/

// Расчет CRC8.
uint8_t DataLink::crc8(uint8_t* data, size_t data_len) {
	uint8_t crc = 0;

	for (size_t i = 0; i < data_len; i++) {
		crc ^= data[i];
		for (int bit = 0; bit < 8; bit++) {
			if (crc & 0x80) {
				crc = (crc << 1) ^ 0x07;
			} else {
				crc <<= 1;
			}
		}
	}
	return crc;
}

// Конструктор канального уровня.
DataLink::DataLink() :
	_state(WAIT_FA),
	_rx_pos(0),
	_expected_len(0),
	_frame_ready(false) {
}

// Отправка кадра.
void DataLink::sendFrame(uint8_t* data, size_t data_len, bool from_client) {
	uint8_t frame[CFG_MAX_FRAME];
	size_t  pos = 0;

	frame[pos++] = DL_START_BYTE_1;
	frame[pos++] = (uint8_t)(data_len & 0xFF);
	frame[pos++] = (uint8_t)((data_len >> 8) & 0xFF);

	uint16_t len_val = data_len;
	frame[pos++] = crc8((uint8_t*)&len_val, 2);

	frame[pos++] = DL_START_BYTE_2;

	memcpy(frame + pos, data, data_len);
	pos += data_len;

	frame[pos++] = crc8(data, data_len);
	frame[pos++] = DL_STOP_BYTE;

	for (size_t i = 0; i < pos; i++) {
		if (from_client) {
			physicalClientSend(frame[i]);
		} else {
			physicalServerSend(frame[i]);
		}
	}
}

// Обработка входящего байта.
void DataLink::feedByte(uint8_t byte) {
	if (_frame_ready) {
		return;
	}

	switch (_state) {
	case WAIT_FA:
		if (byte == DL_START_BYTE_1) {
			_state = WAIT_LEN_L;
			_rx_pos = 0;
		}
		break;

	case WAIT_LEN_L:
		_expected_len = byte;
		_state = WAIT_LEN_H;
		break;

	case WAIT_LEN_H:
		_expected_len |= (byte << 8);
		_state = WAIT_CRC_HEADER;
		break;

	case WAIT_CRC_HEADER: {
		uint16_t len_val = _expected_len;
		if (crc8((uint8_t*)&len_val, 2) == byte) {
			if (_expected_len <= CFG_MAX_FRAME) {
				_state = WAIT_FB;
			} else {
				_state = WAIT_FA;
			}
		} else {
			_state = WAIT_FA;
		}
		break;
	}

	case WAIT_FB:
		if (byte == DL_START_BYTE_2) {
			_state = WAIT_DATA;
		} else {
			_state = WAIT_FA;
		}
		break;

	case WAIT_DATA:
		if (_rx_pos < _expected_len) {
			_rx_buffer[_rx_pos++] = byte;
		}
		if (_rx_pos >= _expected_len) {
			_state = WAIT_CRC_BODY;
		}
		break;

	case WAIT_CRC_BODY:
		if (crc8(_rx_buffer, _expected_len) == byte) {
			_state = WAIT_FE;
		} else {
			_state = WAIT_FA;
		}
		break;

	case WAIT_FE:
		if (byte == DL_STOP_BYTE) {
			_frame_ready = true;
			_frame_len = _expected_len;
			memcpy(_frame_buffer, _rx_buffer, _frame_len);
		}
		_state = WAIT_FA;
		break;

	default:
		break;
	}
}

// Проверка наличия готового кадра.
int DataLink::isFrameAvailable(void) {
	return _frame_ready ? 1 : 0;
}

// Получение готового кадра.
size_t DataLink::getFrame(uint8_t* out_buffer, size_t max_len) {
	if (!_frame_ready) {
		return 0;
	}

	size_t copy_len = (_frame_len < max_len) ? _frame_len : max_len;
	memcpy(out_buffer, _frame_buffer, copy_len);
	_frame_ready = false;

	return copy_len;
}

/*
*********************************************************************************************************
*                                            LOCAL FUNCTIONS
*********************************************************************************************************
*/