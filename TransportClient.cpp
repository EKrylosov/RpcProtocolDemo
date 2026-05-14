/*
*********************************************************************************************************
*
*                   (c) Copyright 2023-2026, INNOPOL, Samara. Russia.
*                                    All Rights Reserved
*
*
* Project     : RpcProtocolDemo
*
* Filemane    : TransportClient.cpp
*
* Target      : ESP32
* For         : Arduino
*
* Description : Реализация транспортного уровня клиента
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

#include "TransportClient.h"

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

// Конструктор транспортного уровня клиента.
TransportClient::TransportClient(DataLink* datalink) :
	_datalink(datalink),
	_next_seq(1) {
	_response_queue = xQueueCreate(5, sizeof(TRANSPORT_MSG_S));
}

// Отправка RPC запроса.
void TransportClient::sendRequest(uint8_t seq, char* name,
                                  uint8_t* args, size_t args_len) {
	uint8_t buffer[CFG_MAX_FRAME];
	size_t  pos = 0;

	buffer[pos++] = TL_TYPE_REQUEST;
	buffer[pos++] = seq;

	size_t name_len = strlen(name);
	memcpy(buffer + pos, name, name_len);
	pos += name_len;
	buffer[pos++] = 0;

	memcpy(buffer + pos, args, args_len);
	pos += args_len;

	_datalink->sendFrame(buffer, pos, true);
}

// Вызов удаленной RPC функции.
int TransportClient::call(char* name, uint8_t* args, size_t args_len, uint8_t* response, size_t* response_len, uint32_t timeout_ms) {
	uint8_t          seq = _next_seq++;
	TRANSPORT_MSG_S  msg;

	if (_next_seq == 0) {
		_next_seq = 1;
	}

	sendRequest(seq, name, args, args_len);

	uint32_t start_ms = millis();

	while ((millis() - start_ms) < timeout_ms) {
		if (xQueueReceive(_response_queue, &msg, 10)) {
			if ((msg.type == TL_TYPE_RESPONSE) && (msg.seq == seq)) {
				size_t copy_len = (msg.data_len < *response_len) ? msg.data_len : *response_len;
				memcpy(response, msg.data, copy_len);
				*response_len = msg.data_len;
				return 0;
			} else if ((msg.type == TL_TYPE_ERROR) && (msg.seq == seq)) {
				return msg.data[0];
			}
		}
	}

	return 0xFF;
}

// Обработка полученного ответа.
void TransportClient::onResponseReceived(uint8_t* data, size_t data_len) {
	if (data_len >= 2) {
		TRANSPORT_MSG_S msg;

		msg.type = data[0];
		msg.seq  = data[1];

		if (data_len > 2) {
			msg.data_len = data_len - 2;
			memcpy(msg.data, data + 2, msg.data_len);
		} else {
			msg.data_len = 0;
		}

		xQueueSend(_response_queue, &msg, 0);
	}
}

/*
*********************************************************************************************************
*                                            LOCAL FUNCTIONS
*********************************************************************************************************
*/