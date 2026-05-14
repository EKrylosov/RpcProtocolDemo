/*
*********************************************************************************************************
*
*                   (c) Copyright 2023-2026, INNOPOL, Samara. Russia.
*                                    All Rights Reserved
*
*
* Project     : RpcProtocolDemo
*
* Filemane    : RpcProtocolProject.ino
*
* Target      : ESP32
* For         : Arduino
*
* Description : Главный файл проекта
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
#include "TransportClient.h"
#include "TransportServer.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>

/*
*********************************************************************************************************
*                                              CONSTANTS
*********************************************************************************************************
*/

// НАСТРОЙКИ.

#define CFG_VIRTUAL_MODE                   0          // 1 = виртуальный канал, 0 = реальный UART.
#define CFG_UART_BAUD                      115200     // Скорость UART.
#define CFG_VIRTUAL_QUEUE_SIZE             256        // Размер виртуальных очередей.

#define CLIENT_UART                        Serial1    // Клиентский UART.
#define CLIENT_RX_PIN                      16         // RX пин клиента.
#define CLIENT_TX_PIN                      17         // TX пин клиента.

#define SERVER_UART                        Serial2    // Серверный UART.
#define SERVER_RX_PIN                      18         // RX пин сервера.
#define SERVER_TX_PIN                      19         // TX пин сервера.
#define SERVER_LED_PIN                     2         	// Пин светодиода.

/*
*********************************************************************************************************
*                                            GLOBAL MACROS
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                          GLOBAL DATA TYPES
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                           GLOBAL VARIABLES
*********************************************************************************************************
*/

#if (CFG_VIRTUAL_MODE == 1)

static QueueHandle_t  _client_to_server_queue = NULL;
static QueueHandle_t  _server_to_client_queue = NULL;

#endif

DataLink            	g_client_dl;
DataLink            	g_server_dl;
TransportClient     	g_transport_client(&g_client_dl);
TransportServer     	g_transport_server(&g_server_dl);

/*
*********************************************************************************************************
*                                               EXTERNALS
*********************************************************************************************************
*/

/*
*********************************************************************************************************
*                                      LOCAL FUNCTION PROTOTYPES
*********************************************************************************************************
*/

#if (CFG_VIRTUAL_MODE == 1)
static void     virtualInit(void);
static void     virtualClientSend(uint8_t byte);
static void     virtualServerSend(uint8_t byte);
static int      virtualServerAvailable(void);
static uint8_t  virtualServerRead(void);
static int      virtualClientAvailable(void);
static uint8_t  virtualClientRead(void);
#endif

void     				physicalInit(void);
void     				physicalClientSend(uint8_t byte);
void     				physicalServerSend(uint8_t byte);
int      				physicalClientAvailable(void);
int      				physicalServerAvailable(void);
uint8_t  				physicalClientRead(void);
uint8_t  				physicalServerRead(void);

static void     clientPhyTask(void* pv);
static void     serverPhyTask(void* pv);
static void     clientRxTask(void* pv);
static void     serverRxTask(void* pv);

void     				rpcAdd(uint8_t* args, size_t args_len, uint8_t* out, size_t* out_len);
void     				rpcSub(uint8_t* args, size_t args_len, uint8_t* out, size_t* out_len);
void     				rpcMux(uint8_t* args, size_t args_len, uint8_t* out, size_t* out_len);
void     				rpcDiv(uint8_t* args, size_t args_len, uint8_t* out, size_t* out_len);
void     				rpcOnLed(uint8_t* args, size_t args_len, uint8_t* out, size_t* out_len);
void     				rpcOffLed(uint8_t* args, size_t args_len, uint8_t* out, size_t* out_len);

/*
*********************************************************************************************************
*                                           GLOBAL FUNCTIONS
*********************************************************************************************************
*/

// setup - инициализация системы.
void setup(void) {
	Serial.begin(115200);
	delay(1000);

	physicalInit();

	g_transport_server.registerFunction("add", rpcAdd);
	g_transport_server.registerFunction("sub", rpcSub);
	g_transport_server.registerFunction("mux", rpcMux);
	g_transport_server.registerFunction("div", rpcDiv);
	g_transport_server.registerFunction("on_led", rpcOnLed);
	g_transport_server.registerFunction("off_led", rpcOffLed);

	xTaskCreate(clientPhyTask, "client_phy", 4096, NULL, 2, NULL);
	xTaskCreate(serverPhyTask, "server_phy", 4096, NULL, 2, NULL);
	xTaskCreate(clientRxTask, "client_rx", 4096, NULL, 1, NULL);
	xTaskCreate(serverRxTask, "server_rx", 4096, NULL, 1, NULL);

	Serial.println("RPC протокол запущен");
	delay(500);
}

// loop - основной цикл.
void loop(void) {
	uint8_t  args[]      = {10, 3};
	uint8_t  response[4];
	size_t   response_len = sizeof(response);

	Serial.println();
	Serial.println("add(10,3)");
	g_transport_client.call("add", args, 2, response, &response_len, CFG_TIMEOUT_MS);
	Serial.print("add(10,3) = ");
	Serial.println(response[0]);
	delay(2000);

	Serial.println();
	Serial.println("sub(10,3)");
	g_transport_client.call("sub", args, 2, response, &response_len, CFG_TIMEOUT_MS);
	Serial.print("sub(10,3) = ");
	Serial.println(response[0]);
	delay(2000);

	Serial.println();
	Serial.println("mux(10,3)");
	g_transport_client.call("mux", args, 2, response, &response_len, CFG_TIMEOUT_MS);
	Serial.print("mux(10,3) = ");
	Serial.println(response[0]);
	delay(2000);

	Serial.println();
	Serial.println("div(10,3)");
	g_transport_client.call("div", args, 2, response, &response_len, CFG_TIMEOUT_MS);
	Serial.print("div(10,3) = ");
	Serial.println(response[0]);
	delay(2000);

	Serial.println();
	Serial.println("on_led()");
	g_transport_client.call("on_led", NULL, 0, response, &response_len, CFG_TIMEOUT_MS);
	delay(2000);

	Serial.println();
	Serial.println("off_led()");
	g_transport_client.call("off_led", NULL, 0, response, &response_len, CFG_TIMEOUT_MS);
	delay(3000);
}

/*
*********************************************************************************************************
*                                            LOCAL FUNCTIONS
*********************************************************************************************************
*/

// ФИЗИЧЕСКИЙ УРОВЕНЬ.

#if (CFG_VIRTUAL_MODE == 1)

// Инициализация виртуальных очередей.
static void virtualInit(void) {
	_client_to_server_queue = xQueueCreate(CFG_VIRTUAL_QUEUE_SIZE, sizeof(uint8_t));
	_server_to_client_queue = xQueueCreate(CFG_VIRTUAL_QUEUE_SIZE, sizeof(uint8_t));
}

// Отправка байта от клиента в виртуальном режиме.
static void virtualClientSend(uint8_t byte) {
	xQueueSend(_client_to_server_queue, &byte, 0);
}

// Отправка байта от сервера в виртуальном режиме.
static void virtualServerSend(uint8_t byte) {
	xQueueSend(_server_to_client_queue, &byte, 0);
}

// Проверка наличия данных для сервера.
static int virtualServerAvailable(void) {
	return (uxQueueMessagesWaiting(_client_to_server_queue) > 0) ? 1 : 0;
}

// Чтение байта сервером.
static uint8_t virtualServerRead(void) {
	uint8_t byte;
	xQueueReceive(_client_to_server_queue, &byte, 0);
	return byte;
}

// Проверка наличия данных для клиента.
static int virtualClientAvailable(void) {
	return (uxQueueMessagesWaiting(_server_to_client_queue) > 0) ? 1 : 0;
}

// Чтение байта клиентом.
static uint8_t virtualClientRead(void) {
	uint8_t byte;
	xQueueReceive(_server_to_client_queue, &byte, 0);
	return byte;
}

// Инициализация физического уровня (виртуальный режим).
void physicalInit(void) {
	virtualInit();
	Serial.println("Виртуальный режим");
}

// Отправка байта от клиента.
void physicalClientSend(uint8_t byte) {
	virtualClientSend(byte);
}

// Отправка байта от сервера.
void physicalServerSend(uint8_t byte) {
	virtualServerSend(byte);
}

// Проверка наличия данных для клиента.
int physicalClientAvailable(void) {
	return virtualClientAvailable();
}

// Проверка наличия данных для сервера.
int physicalServerAvailable(void) {
	return virtualServerAvailable();
}

// Чтение байта клиентом.
uint8_t physicalClientRead(void) {
	return virtualClientRead();
}

// Чтение байта сервером.
uint8_t physicalServerRead(void) {
	return virtualServerRead();
}

#else

// Инициализация физического уровня (реальный UART).
void physicalInit(void) {
	CLIENT_UART.begin(CFG_UART_BAUD, SERIAL_8N1, CLIENT_RX_PIN, CLIENT_TX_PIN);
	SERVER_UART.begin(CFG_UART_BAUD, SERIAL_8N1, SERVER_RX_PIN, SERVER_TX_PIN);
	Serial.println("Режим UART");
}

// Отправка байта от клиента.
void physicalClientSend(uint8_t byte) {
	CLIENT_UART.write(byte);
}

// Отправка байта от сервера.
void physicalServerSend(uint8_t byte) {
	SERVER_UART.write(byte);
}

// Проверка наличия данных для клиента.
int physicalClientAvailable(void) {
	return CLIENT_UART.available();
}

// Проверка наличия данных для сервера.
int physicalServerAvailable(void) {
	return SERVER_UART.available();
}

// Чтение байта клиентом.
uint8_t physicalClientRead(void) {
	return (uint8_t)CLIENT_UART.read();
}

// Чтение байта сервером.
uint8_t physicalServerRead(void) {
	return (uint8_t)SERVER_UART.read();
}

#endif

// RPC ФУНКЦИИ.

// Сложение.
void rpcAdd(uint8_t* args, size_t args_len, uint8_t* out, size_t* out_len) {
	if (args_len >= 2) {
		int a = args[0];
		int b = args[1];
		int result = a + b;
		out[0] = (uint8_t)result;
		*out_len = 1;
		Serial.printf("[Сервер] Сложение: %d + %d = %d\n", a, b, result);
	} else {
		*out_len = 0;
	}
}

// Вычитание.
void rpcSub(uint8_t* args, size_t args_len, uint8_t* out, size_t* out_len) {
	if (args_len >= 2) {
		int a = args[0];
		int b = args[1];
		int result = a - b;
		out[0] = (uint8_t)result;
		*out_len = 1;
		Serial.printf("[Сервер] Вычитание: %d - %d = %d\n", a, b, result);
	} else {
		*out_len = 0;
	}
}

// Умножение.
void rpcMux(uint8_t* args, size_t args_len, uint8_t* out, size_t* out_len) {
	if (args_len >= 2) {
		int a = args[0];
		int b = args[1];
		int result = a * b;
		out[0] = (uint8_t)result;
		*out_len = 1;
		Serial.printf("[Сервер] Умножение: %d * %d = %d\n", a, b, result);
	} else {
		*out_len = 0;
	}
}

// Деление.
void rpcDiv(uint8_t* args, size_t args_len, uint8_t* out, size_t* out_len) {
	if (args_len >= 2) {
		int a = args[0];
		int b = args[1];
		if (b != 0) {
			int result = a / b;
			out[0] = (uint8_t)result;
			*out_len = 1;
			Serial.printf("[Сервер] Деление: %d / %d = %d\n", a, b, result);
		} else {
			*out_len = 0;
			Serial.println("Ошибка: деление на ноль");
		}
	} else {
		*out_len = 0;
	}
}

// Включить светодиод.
void rpcOnLed(uint8_t* args, size_t args_len, uint8_t* out, size_t* out_len) {
	pinMode(SERVER_LED_PIN, OUTPUT);
	digitalWrite(SERVER_LED_PIN, HIGH);
	*out_len = 0;
	Serial.println("[Сервер] Светодиод включен");
}

// Выключить светодиод.
void rpcOffLed(uint8_t* args, size_t args_len, uint8_t* out, size_t* out_len) {
	pinMode(SERVER_LED_PIN, OUTPUT);
	digitalWrite(SERVER_LED_PIN, LOW);
	*out_len = 0;
	Serial.println("[Сервер] Светодиод выключен");
}

// RTOS ЗАДАЧИ.

// Задача чтения физического уровня клиента.
static void clientPhyTask(void* pv) {
	(void)pv;
	while (1) {
		if (physicalClientAvailable()) {
			uint8_t byte = physicalClientRead();
			g_client_dl.feedByte(byte);
		}
		vTaskDelay(1);
	}
}

// Задача чтения физического уровня сервера.
static void serverPhyTask(void* pv) {
	(void)pv;
	while (1) {
		if (physicalServerAvailable()) {
			uint8_t byte = physicalServerRead();
			g_server_dl.feedByte(byte);
		}
		vTaskDelay(1);
	}
}

// Задача обработки ответов клиента.
static void clientRxTask(void* pv) {
	(void)pv;
	while (1) {
		if (g_client_dl.isFrameAvailable()) {
			uint8_t frame[CFG_MAX_FRAME];
			size_t  len = g_client_dl.getFrame(frame, sizeof(frame));
			if (len > 0) {
				g_transport_client.onResponseReceived(frame, len);
			}
		}
		vTaskDelay(1);
	}
}

// Задача обработки запросов сервера.
static void serverRxTask(void* pv) {
	(void)pv;
	while (1) {
		if (g_server_dl.isFrameAvailable()) {
			uint8_t frame[CFG_MAX_FRAME];
			size_t  len = g_server_dl.getFrame(frame, sizeof(frame));
			if (len > 0) {
				g_transport_server.onRequestReceived(frame, len);
			}
		}
		vTaskDelay(1);
	}
}