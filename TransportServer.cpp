/*
*********************************************************************************************************
*
*                   (c) Copyright 2023-2026, INNOPOL, Samara. Russia.
*                                    All Rights Reserved
*
*
* Project     : RpcProtocolDemo
*
* Filemane    : TransportServer.cpp
*
* Target      : ESP32
* For         : Arduino
*
* Description : Реализация транспортного уровня сервера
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

#include "TransportServer.h"
#include <string.h>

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

// Конструктор транспортного уровня сервера.
TransportServer::TransportServer(DataLink* datalink) :
	_datalink(datalink),
	_func_count(0) {
}

// Регистрация RPC функции.
void TransportServer::registerFunction(char* name, RPC_FUNC_T func) {
	if (_func_count < CFG_MAX_RPC_FUNCTIONS) {
		_functions[_func_count].name = name;
		_functions[_func_count].func = func;
		_func_count++;
	}
}

// Поиск функции по имени.
RPC_FUNC_T TransportServer::findFunction(char* name) {
	for (int i = 0; i < _func_count; i++) {
		if (strcmp(_functions[i].name, name) == 0) {
			return _functions[i].func;
		}
	}
	return NULL;
}

// Отправка ответа.
void TransportServer::sendResponse(uint8_t seq, uint8_t* data, size_t data_len) {
	uint8_t buffer[CFG_MAX_FRAME];

	buffer[0] = TL_TYPE_RESPONSE;
	buffer[1] = seq;
	memcpy(buffer + 2, data, data_len);

	_datalink->sendFrame(buffer, data_len + 2, false);
}

// Отправка ошибки.
void TransportServer::sendError(uint8_t seq, uint8_t error_code) {
	uint8_t buffer[3];

	buffer[0] = TL_TYPE_ERROR;
	buffer[1] = seq;
	buffer[2] = error_code;

	_datalink->sendFrame(buffer, 3, false);
}

// Обработка полученного RPC запроса.
void TransportServer::onRequestReceived(uint8_t* data, size_t data_len) {
	if (data_len < 2) {
		return;
	}

	uint8_t type = data[0];
	uint8_t seq  = data[1];

	if (type != TL_TYPE_REQUEST) {
		return;
	}

	char*          func_name = (char*)(data + 2);
	size_t         name_len  = strlen(func_name);
	uint8_t*       args      = data + 2 + name_len + 1;
	size_t         args_len  = data_len - (2 + name_len + 1);

	RPC_FUNC_T func = findFunction(func_name);

	if (func != NULL) {
		uint8_t response[CFG_MAX_FRAME];
		size_t  resp_len = 0;

		func(args, args_len, response, &resp_len);
		sendResponse(seq, response, resp_len);
	} else {
		sendError(seq, 0x01);
	}
}

/*
*********************************************************************************************************
*                                            LOCAL FUNCTIONS
*********************************************************************************************************
*/