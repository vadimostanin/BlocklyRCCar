#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <esp_task_wdt.h>
#include <esp_wifi.h>
#include "utils.h"

#include <LittleFS.h>
#define SPIFFS LittleFS

// #define LOG_ENABLED

#ifdef LOG_ENABLED
#define LOG(x) Serial.print(String(__func__) + String(":") + String(__LINE__) + ": ");Serial.println(x)
#else
#define LOG(x)
#endif

bool isRunning = false;
std::string currentProgram = "";
AsyncWebServer server(80);

#define ssid_AP "ESP32_Robot"

#define PIN_WHEELS_REAR (1)
#define PIN_ROTATE_RIGHT (2)
#define PIN_ROTATE_LEFT (4)

#define PIN_GO_BACKWARD (37)
#define PIN_WHEELS_FRONT (39)
#define PIN_GO_FORWARD (40)

MOVE_INFO move_infos[] = {{PIN_WHEELS_REAR, "wheels_rear"}, {PIN_WHEELS_FRONT, "wheels_front"},
{PIN_GO_FORWARD, "robot_forward"}, {PIN_GO_BACKWARD, "robot_backward"}, {PIN_ROTATE_RIGHT, "robot_right"},
{PIN_ROTATE_LEFT, "robot_left"}, {0, "robot_stop"}};

bool IsMoveCommand(const String& cmd)
{
  const uint size = sizeof(move_infos)/sizeof(move_infos[0]);
  for(uint i = 0; i < size; ++i)
  {
    if(cmd == move_infos[i].cmd)
    {
      return true;
    }
  }
  return false;
}

uint GetPinByCommand(const String& cmd)
{
  const uint size = sizeof(move_infos)/sizeof(move_infos[0]);
  for(uint i = 0; i < size; ++i)
  {
    if(cmd == move_infos[i].cmd)
    {
      return move_infos[i].pin;
    }
  }
  return 0;
}

void TriggerProgramm(std::string programm)
{
  currentProgram = std::move(programm);
  isRunning = true;
}

static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                                    int32_t event_id, void* event_data)
{
    if (event_id == WIFI_EVENT_AP_STOP) {
      wifi_init_softap(ssid_AP, (void*)wifi_event_handler);
        digitalWrite(PIN_GO_FORWARD, HIGH);
        delay(300);
        digitalWrite(PIN_GO_FORWARD, LOW);
    } else if (event_id == WIFI_EVENT_AP_STACONNECTED) {
        wifi_event_ap_staconnected_t* event = (wifi_event_ap_staconnected_t*) event_data;
        // ESP_LOGI(TAG, "station "MACSTR" join, AID=%d",
        //          MAC2STR(event->mac), event->aid);
    } else if (event_id == WIFI_EVENT_AP_STADISCONNECTED) {
        wifi_event_ap_stadisconnected_t* event = (wifi_event_ap_stadisconnected_t*) event_data;
        // ESP_LOGI(TAG, "station "MACSTR" leave, AID=%d",
        //          MAC2STR(event->mac), event->aid);
    }
}

void setup() {
#ifdef LOG_ENABLED
  Serial.begin(115200);
  esp_log_level_set("*", ESP_LOG_VERBOSE);
  delay(100);
#endif
  LOG("setup");

  esp_task_wdt_delete(NULL);

  if(!SPIFFS.begin(true)){
    LOG("Ошибка монтирования SPIFFS");
    return;
  }

  my_setCpuFrequencyMhz(160);
  esp_wifi_set_ps(WIFI_PS_NONE);//WIFI_PS_MIN_MODEM

  uint32_t cpuFreq = getCpuFrequencyMhz(); // Get the current CPU frequency
  LOG("Current CPU Frequency: " + String(cpuFreq) + " MHz");

  wifi_init_softap(ssid_AP, (void*)wifi_event_handler);
  set_wifi_tx_power();

  String webpage_index = "/index.html.gz";

  server.on("/", HTTP_GET, [webpage = std::move(webpage_index)](AsyncWebServerRequest *request){
    wdt_trigger_yield();
    LOG("Sending " + webpage + " begin");
    File file = LittleFS.open(webpage, "r");
    if (!file) {
      request->send(404, "text/html", "File not found");
      return;
    }
    const int file_size = file.size();
    AsyncWebServerResponse *response = request->beginChunkedResponse("text/html", [file](uint8_t *buffer, size_t maxLen, size_t index) mutable -> size_t {
      if (!file.available()) {
        file.close();
        return 0;
      }
      size_t len = file.read(buffer, maxLen);
      return len;
    });
    response->addHeader("Content-Encoding", "gzip");
    response->addHeader("Content-Length", String(file_size));
    request->send(response);
    LOG("Sending " + webpage + " end");
    wdt_trigger_yield();
  });

  server.on("/upload", HTTP_OPTIONS, [](AsyncWebServerRequest *request){
    wdt_trigger_yield();
    AsyncWebServerResponse *response = request->beginResponse(200);
    response->addHeader("Access-Control-Allow-Origin", "*");
    response->addHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    response->addHeader("Access-Control-Allow-Headers", "Content-Type");
    request->send(response);
    wdt_trigger_yield();
  });

  server.on("/upload", HTTP_POST, [](AsyncWebServerRequest *request) {
    wdt_trigger_yield();
    AsyncWebServerResponse *response = request->beginResponse(200, "text/plain", "OK");
    response->addHeader("Access-Control-Allow-Origin", "*");
    response->addHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    response->addHeader("Access-Control-Allow-Headers", "Content-Type");
    request->send(response);
    wdt_trigger_yield();
  }, NULL, [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
    std::string json((char*)data, len);
    LOG("Received JSON:" + String(json.c_str()));
    TriggerProgramm(std::move(json));
    wdt_trigger_yield();
  });

  server.begin();

  pinMode(PIN_ROTATE_LEFT, OUTPUT);
  pinMode(PIN_ROTATE_RIGHT, OUTPUT);
  pinMode(PIN_GO_FORWARD, OUTPUT);
  pinMode(PIN_GO_BACKWARD, OUTPUT);
  pinMode(PIN_WHEELS_REAR, OUTPUT);
  pinMode(PIN_WHEELS_FRONT, OUTPUT);

  digitalWrite(PIN_WHEELS_FRONT, HIGH);
  delay(100);
  digitalWrite(PIN_WHEELS_FRONT, LOW);
  delay(100);
  digitalWrite(PIN_WHEELS_FRONT, HIGH);
  delay(100);
  digitalWrite(PIN_WHEELS_FRONT, LOW);
  wdt_trigger_yield();
}

void loop() {
  if (isRunning && currentProgram.length() > 0) {
    StaticJsonDocument<2048> doc;
    DeserializationError error = deserializeJson(doc, currentProgram.c_str());
    if (error) {
      isRunning = false;
      return;
    }
    JsonArray arr = doc.as<JsonArray>();
    executeBlock(std::move(arr));
    isRunning = false;
  }
  wdt_trigger_yield();
}

struct TaskParams {
    JsonObject cmd;
    EventGroupHandle_t group;
    int bit;
};

void taskExecuteCommand(void *param) {
  TaskParams *params = (TaskParams *)param;
  executeCommand(std::move(params->cmd));
  xEventGroupSetBits(params->group, (1 << params->bit));
  delete params; // освободить память
  vTaskDelete(NULL);
}

void executeParallel(JsonArray body) {
  wdt_trigger_yield();
  int taskCount = body.size();
  if (taskCount == 0) return;
  EventGroupHandle_t group = xEventGroupCreate();
  EventBits_t allBits = (1 << taskCount) - 1;
  for (int i = 0; i < taskCount; i++) {
    JsonObject cmd = body[i];
    TaskParams *params = new TaskParams{std::move(cmd), group, i};
    xTaskCreate(taskExecuteCommand, "parallelTask", 4096, params, 1, NULL);
  }
  xEventGroupWaitBits(group, allBits, pdTRUE, pdTRUE, portMAX_DELAY);
  vEventGroupDelete(group);
}

void executeCommand(JsonObject cmdObj)
{
  String cmd = cmdObj["cmd"].as<String>();
  wdt_trigger_yield();

  if (IsMoveCommand(cmd)) {
    int time = cmdObj["time"] | 500;
    LOG("Execute: " + String(cmd.c_str()) + " time=" + String(time));
    move(std::move(cmd), time);
    wdt_trigger_yield();
  }
  else if (cmd == "repeat") {
    int count = cmdObj["count"] | 1;
    JsonArray body = cmdObj["body"].as<JsonArray>();
    for (int i = 0; i < count; i++) {
      LOG("Повтор " + String(i+1) + "/" + String(count));
      executeBlock(std::move(body));
    }
    wdt_trigger_yield();
  }
  else if (cmd == "if") {
    String condition = cmdObj["condition"].as<String>();
    if (condition == "true") {
      JsonArray body = cmdObj["body"].as<JsonArray>();
      executeBlock(std::move(body));
    }
    wdt_trigger_yield();
  }
  else if (cmd == "parallel") {
    JsonArray body = cmdObj["body"].as<JsonArray>();
    executeParallel(std::move(body));
  }
}

void executeBlock(JsonArray arr)
{
  for (JsonObject cmdObj : arr)
  {
    executeCommand(std::move(cmdObj));
  }
}

void move(String cmd, int time) {
  const int pin = GetPinByCommand(cmd);

  digitalWrite(pin, HIGH);
  wdt_trigger_yield();
  delay(time);
  wdt_trigger_yield();
  digitalWrite(pin, LOW);
}

void stopAll() {
  digitalWrite(PIN_ROTATE_LEFT, LOW);
  digitalWrite(PIN_ROTATE_RIGHT, LOW);
  digitalWrite(PIN_GO_FORWARD, LOW);
  digitalWrite(PIN_GO_BACKWARD, LOW);
  digitalWrite(PIN_WHEELS_FRONT, LOW);
  digitalWrite(PIN_WHEELS_REAR, LOW);
}