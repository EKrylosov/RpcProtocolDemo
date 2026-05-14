Лог вывода на esp32

	add(10,3)
	[Сервер] Сложение: 10 + 3 = 13
	add(10,3) = 13

	sub(10,3)
	[Сервер] Вычитание: 10 - 3 = 7
	sub(10,3) = 7

	mux(10,3)
	[Сервер] Умножение: 10 * 3 = 30
	mux(10,3) = 30

	div(10,3)
	[Сервер] Деление: 10 / 3 = 3
	div(10,3) = 3

	on_led()
	[Сервер] Светодиод включен

	off_led()
	[Сервер] Светодиод выключен

Описание реализации RPC протокола

	1. Организация виртуального интерфейса через очереди:

		Для тестирования протокола на одном устройстве без реального UART реализован виртуальный физический уровень на базе RTOS-очередей. 
		Данные от клиента к серверу и обратно передаются через две независимые очереди.

		Файл: RpcProtocolDemo.ino

			#if (CFG_VIRTUAL_MODE == 1)

			static QueueHandle_t  _client_to_server_queue = NULL;
			static QueueHandle_t  _server_to_client_queue = NULL;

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
			#endif

		Виртуальный режим использует две RTOS-очереди: _client_to_server_queue для передачи данных от клиента к серверу 
		и _server_to_client_queue для обратного направления.

	2. Организация реального интерфейса на UART:

		Для работы на реальном железе используется два аппаратных UART ESP32: 
		Serial1 для клиента и Serial2 для сервера. Пины настраиваются #define.

		Файл: RpcProtocolDemo.ino

			// Инициализация физического уровня (реальный UART).
			void physicalInit(void) {
				CLIENT_UART.begin(CFG_UART_BAUD, SERIAL_8N1, CLIENT_RX_PIN, CLIENT_TX_PIN);
				SERVER_UART.begin(CFG_UART_BAUD, SERIAL_8N1, SERVER_RX_PIN, SERVER_TX_PIN);
			}

			// Отправка байта от клиента.
			void physicalClientSend(uint8_t byte) {
				CLIENT_UART.write(byte);
			}

			// Отправка байта от сервера.
			void physicalServerSend(uint8_t byte) {
				SERVER_UART.write(byte);
			}

		Реальный режим использует два аппаратных UART ESP32: Serial1 (пины 16, 17) для клиента и Serial2 (пины 18, 19) для сервера.

	3. Функция call вызова удалённой функции:

		Функция call является основным интерфейсом клиента.
		Она генерирует порядковый номер, отправляет запрос и ожидает ответ с соответствующим номером.

		Файл: TransportClient.cpp

			int TransportClient::call(char* name, uint8_t* args, size_t args_len,
									  uint8_t* response, size_t* response_len, uint32_t timeout_ms) {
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

		Функция генерирует уникальный порядковый номер, отправляет запрос и ожидает ответ с соответствующим номером.
		При успехе возвращает 0, при ошибке — код ошибки.

	4. Место блокировки вызывающей задачи:

		Блокировка задачи осуществляется в цикле ожидания ответа.
		Вызов xQueueReceive с таймаутом 10 мс переводит задачу в состояние ожидания, освобождая процессор для других задач.

		Файл: TransportClient.cpp

			uint32_t start_ms = millis();

			while ((millis() - start_ms) < timeout_ms) {
				if (xQueueReceive(_response_queue, &msg, 10)) {
					// Обработка полученного сообщения.
				}
			}

		xQueueReceive с таймаутом 10 мс блокирует задачу до появления сообщения в очереди или истечения 10 мс.
		Если сообщения нет, задача переходит в состояние ожидания, освобождая процессор.

	5. Место разблокировки задачи по таймауту:
		При истечении таймаута цикл ожидания прерывается, и функция возвращает код ошибки 0xFF.

		Файл: TransportClient.cpp

			while ((millis() - start_ms) < timeout_ms) {
				// Цикл продолжается только пока не истёк таймаут.
			}

			return 0xFF;  // Таймаут.

		Цикл прерывается, когда время ожидания превышает заданное значение (по умолчанию 2000 мс).
		Функция возвращает 0xFF — код ошибки таймаута.

	6. Место разблокировки по принятому ответу и сверка номера запроса:

		При получении ответа проверяется соответствие порядкового номера.
		При совпадении задача разблокируется и возвращает результат.

		Файл: TransportClient.cpp

			if (xQueueReceive(_response_queue, &msg, 10)) {
				// Сверка порядкового номера запроса и ответа.
				if ((msg.type == TL_TYPE_RESPONSE) && (msg.seq == seq)) {
					// Ответ получен, разблокируем задачу.
					memcpy(response, msg.data, copy_len);
					*response_len = msg.data_len;
					return 0;  // Успех.
				}
			}

		Задача разблокируется, когда в очередь ответов приходит сообщение с типом TL_TYPE_RESPONSE и порядковым номером seq,
		совпадающим с номером отправленного запроса.

	7. Место регистрации функций сервера:

		Регистрация функций производится в setup() с помощью вызовов registerFunction().
		Функции сохраняются во внутренней таблице сервера.

		Файл: RpcProtocolDemo.ino

			void setup(void) {
				// ...
				g_transport_server.registerFunction("add", rpcAdd);
				g_transport_server.registerFunction("sub", rpcSub);
				g_transport_server.registerFunction("mux", rpcMux);
				g_transport_server.registerFunction("div", rpcDiv);
				g_transport_server.registerFunction("on_led", rpcOnLed);
				g_transport_server.registerFunction("off_led", rpcOffLed);
				// ...
			}

		Реализация регистрации (файл TransportServer.cpp):

			void TransportServer::registerFunction(char* name, RPC_FUNC_T func) {
				if (_func_count < CFG_MAX_RPC_FUNCTIONS) {
					_functions[_func_count].name = name;
					_functions[_func_count].func = func;
					_func_count++;
				}
			}

		Каждая функция сохраняется в массиве _functions с её именем.
		Максимальное количество функций ограничено константой CFG_MAX_RPC_FUNCTIONS.

	8. Место сверки имени функции в запросе и на сервере:

		При получении запроса сервер извлекает имя функции, ищет его в таблице с помощью strcmp()
		и вызывает соответствующую функцию при совпадении.

		Файл: TransportServer.cpp

			void TransportServer::onRequestReceived(uint8_t* data, size_t data_len) {
				// ...
				char*          func_name = (char*)(data + 2);
				size_t         name_len  = strlen(func_name);
				// ...
				RPC_FUNC_T func = findFunction(func_name);  // Поиск по имени.

				if (func != NULL) {
					// Функция найдена — вызываем.
					func(args, args_len, response, &resp_len);
					sendResponse(seq, response, resp_len);
				} else {
					// Функция не найдена — отправляем ошибку.
					sendError(seq, 0x01);
				}
			}

		Функция поиска:

		RPC_FUNC_T TransportServer::findFunction(char* name) {
			for (int i = 0; i < _func_count; i++) {
				if (strcmp(_functions[i].name, name) == 0) {  // Сверка строк.
					return _functions[i].func;
				}
			}
			return NULL;
		}

		Сервер извлекает имя функции из запроса, ищет его в таблице _functions с помощью strcmp().
		При совпадении вызывается соответствующая функция, при отсутствии — отправляется ответ с ошибкой.

Потенциальные проблемы и что можно улучшить:

	1. Нет поддержки параллельных вызовов RPC — ожидание ответа через один слот, при вызовах из разных задач возможна потеря ответов.
	Ввести таблицу ожидающих запросов _pending_table[]. Каждый слот хранит seq, TaskHandle_t, буфер ответа и флаг завершения.

	2. Только точка-точка — нет адресации, нельзя подключить несколько устройств на одну линию.
	Добавить в канальный уровень поле адреса (1 байт) после 0xFA. Перейти на физический уровень RS-485.

	3. Отсутствует автоматическая повторная отправка — при потере кадра запрос просто уходит в таймаут.
	Добавить механизм ретрансляции: при таймауте повторять запрос до N раз перед ошибкой.

	4. Потенциальный сбой при наличие в пакете спецбайтов — если в данных встретятся 0xFA, 0xFB или 0xFE, кадр разрушится.
	Добавлять дополнительный байт и убирать его при приеме

	5. Нет фрагментации больших сообщений — максимальный размер кадра ограничен 256 байтами.
	Добавить бит фрагментации в заголовок и собирать сообщение из нескольких кадров.


