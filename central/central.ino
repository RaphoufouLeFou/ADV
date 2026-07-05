#include <LiquidCrystal_I2C.h>
#include <WebServer.h>
#include <WiFi.h>
#include <Wire.h>

HardwareSerial SerialMotor1(1);
HardwareSerial SerialMotor2(2);

LiquidCrystal_I2C lcd(0x27, 20, 4);
WebServer server(80);

#define SDA_PIN 25
#define SCL_PIN 26

const char* WIFI_SSID = "Deco M5";
const char* WIFI_PASSWORD = "tplinkMatthieu1972!";

const char* AP_SSID = "Boitier de commande";

const int Butt1 = 27;
const int Butt2 = 13;

const unsigned long MOTOR_COMMAND_TIMEOUT = 3000;

enum Direction
{
    NORM = 0,
    DEVI = 1,
    UNKN = 2
};

enum Command
{
    CMD_INIT,
    CMD_RECV,
    CMD_DONE,
    CMD_UNKNOWN,
};

Direction M1_Dir = UNKN;
Direction M2_Dir = UNKN;

int lastButt1_State = HIGH;
int lastButt2_State = HIGH;

bool Motor1_Connected = false;
bool Motor2_Connected = false;

enum Status
{
    Idle,
    Asked,
    Moving
};
Status Motor1_Status = Idle;
Status Motor2_Status = Idle;

unsigned long Motor1_CommandSentTime = 0;
unsigned long Motor2_CommandSentTime = 0;

byte norm[8] = {
    B01000, B01000, B01000, B01000, B01000, B01000, B01000, B01000
};
byte devi[8] = {
    B00000, B00001, B00010, B00100, B01000, B01000, B01000, B01000
};
byte trans[8] = {
    B00000, B00000, B00000, B00000, B01000, B01000, B01000, B01000
};

void setupLCD()
{
    lcd.init();
    lcd.backlight();
    lcd.createChar(NORM, norm);
    lcd.createChar(DEVI, devi);
    lcd.createChar(UNKN, trans);
    lcd.setCursor(0, 0);
    lcd.print("Demarrage...");
}

void setupPins()
{
    pinMode(Butt1, INPUT_PULLUP);
    pinMode(Butt2, INPUT_PULLUP);
    lastButt1_State = digitalRead(Butt1);
    lastButt2_State = digitalRead(Butt2);
}

void displayInitStatus(int motorNumber, int row, bool ok)
{
    lcd.setCursor(0, row);
    lcd.print("M");
    lcd.print(motorNumber);
    lcd.print(": ");
    if (ok)
        lcd.print("OK            ");
    else
        lcd.print("Non branche   ");
}

void initMotorsParallel()
{
    delay(500);
    SerialMotor1.print("INIT");
    delay(100);
    SerialMotor2.print("INIT");
    unsigned long startTime = millis();
    String data1 = "";
    String data2 = "";
    bool ok1 = false;
    bool ok2 = false;
    while (millis() - startTime < 5000 && (!ok1 || !ok2))
    {
        if (!ok1 && SerialMotor1.available())
        {
            data1 += SerialMotor1.readStringUntil(0);
            Serial.print("Init results 1 : ");
            Serial.println(data1);
            if (data1.indexOf("INIT") != -1)
                ok1 = true;
        }
        if (!ok2 && SerialMotor2.available())
        {
            data2 += SerialMotor2.readStringUntil(0);
            Serial.print("Init results 2 : ");
            Serial.println(data1);
            for (int i = 0; i < data2.length(); i++) {
                Serial.print((uint8_t)data2[i], HEX);
                Serial.print(" ");
            }
            Serial.println();
            if (data2.indexOf("INIT") != -1)
                ok2 = true;
        }
    }
    
    Serial.println("END OF INIT");
    Motor1_Connected = ok1;
    Motor2_Connected = ok2;
    displayInitStatus(1, 2, ok1);
    displayInitStatus(2, 3, ok2);
    delay(100);
}

void runInitPhase()
{
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Init moteurs...");
    initMotorsParallel();
    lcd.setCursor(0, 3);
    lcd.print("M2:");
    lcd.setCursor(18, 2);
    lcd.write((uint8_t)M1_Dir);
    lcd.setCursor(0, 2);
    lcd.print("M1:");
    lcd.setCursor(18, 3);
    lcd.write((uint8_t)M2_Dir);
}

void startFallbackAP()
{
    Serial.println("Wifi introuvable, demarrage du point d'acces...");
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID);

    IPAddress apIP = WiFi.softAPIP();

    lcd.setCursor(0, 0);
    lcd.print("                    ");
    lcd.setCursor(0, 0);
    lcd.print(AP_SSID);
    lcd.setCursor(0, 1);
    lcd.print("                    ");
    lcd.setCursor(0, 1);
    lcd.print("IP:");
    lcd.print(apIP);

    Serial.print("AP SSID: ");
    Serial.println(AP_SSID);
    Serial.print("AP IP: ");
    Serial.println(apIP);
}

void connectWifi()
{
    lcd.setCursor(0, 0);
    lcd.print("Connection Wifi...  ");
    Serial.print("Connection to : ");
    Serial.println(WIFI_SSID);
    Serial.print("password : ");
    Serial.println(WIFI_PASSWORD);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);


    unsigned long startTime = millis();

    while (millis() - startTime < 5000 && WiFi.status() != WL_CONNECTED)
    {
        delay(500);
        Serial.print(".");
    }

    if (WiFi.status() != WL_CONNECTED)
    {
        startFallbackAP();
    }
    else
    {
        lcd.setCursor(0, 0);
        lcd.print("                    ");
        lcd.setCursor(0, 0);
        lcd.print(WIFI_SSID);
        lcd.setCursor(0, 1);
        lcd.print("IP:                 ");
        lcd.setCursor(0, 1);
        lcd.print("IP:");
        lcd.print(WiFi.localIP());
    }

}

void sendMotorCommand(HardwareSerial& motorSerial, Status& motorStatus,
                      Direction targetDir, unsigned long& commandSentTime)
{
    if (motorStatus != Idle)
        return;
    motorSerial.print(targetDir == DEVI ? "DEVI" : "NORM");
    motorStatus = Asked;
    commandSentTime = millis();
}

void handleButton(int buttonPin, int& lastState, Status& motorStatus,
                  HardwareSerial& motorSerial, Direction currentDir, int col,
                  int row, unsigned long& commandSentTime)
{
    int b = digitalRead(buttonPin);
    if (b == LOW && lastState == HIGH)
    { // Falling edge
        Direction dest = (currentDir == NORM) ? DEVI : NORM;
        sendMotorCommand(motorSerial, motorStatus, dest, commandSentTime);
    }
    lastState = b;
}

std::pair<Command, Direction> parseResult(HardwareSerial& motorSerial)
{
    if (!motorSerial.available())
        return { CMD_UNKNOWN, UNKN };

    String data = motorSerial.readStringUntil(':');
    String mode = motorSerial.readStringUntil('\n');

    Serial.print("results : ");
    Serial.print(data);
    Serial.print(" : ");
    Serial.println(mode);

    if (data.length() == 0 || mode.length() == 0)
        return { CMD_UNKNOWN, UNKN };

    Direction d = (mode.indexOf("NORM") != -1) ? NORM : DEVI;

    if (data == "DONE" || data == "SKIP")
        return { CMD_DONE, d };
    if (data == "RECV")
        return { CMD_RECV, d };
    return { CMD_UNKNOWN, d };
}

void handleMotorSerial(HardwareSerial& motorSerial, Status& motorStatus,
                       Direction& dir, int col, int row,
                       unsigned long& commandSentTime)
{
    bool dataArrived = motorSerial.available() > 0;

    auto result = parseResult(motorSerial);
    if (result.first == CMD_DONE)
    {
        motorStatus = Idle;
        dir = result.second;
        lcd.setCursor(4, row);
        lcd.print("OK            ");
    }
    else if (result.first == CMD_RECV)
    {
        motorStatus = Moving;
        dir = UNKN;
        lcd.setCursor(4, row);
        lcd.print("OK            ");
    }
    else if (result.first == CMD_UNKNOWN && result.second != UNKN)
    {
        motorStatus = Idle;
        lcd.setCursor(4, row);
        lcd.print("Erreur        ");
    }

    if (dataArrived)
    {
        // Reception of anything cancels the pending command timeout
        commandSentTime = 0;
    }

    lcd.setCursor(col, row);
    lcd.write((uint8_t)dir);
}

void checkMotorTimeout(Status& motorStatus, unsigned long& commandSentTime,
                       int row)
{
    if (motorStatus == Asked && commandSentTime != 0
        && millis() - commandSentTime > MOTOR_COMMAND_TIMEOUT)
    {
        motorStatus = Idle;
        commandSentTime = 0;
        lcd.setCursor(4, row);
        lcd.print("Erreur        ");
    }
}

String statusToString(Status s)
{
    if (s == Idle)
        return "Idle";
    if (s == Asked)
        return "Asked";
    return "Moving";
}

String dirToString(Direction d)
{
    if (d == NORM)
        return "NORM";
    if (d == DEVI)
        return "DEVI";
    if (d == UNKN)
        return "UNKN";
}

String buildPage()
{
    String html =
        "<!DOCTYPE html><html><head><meta charset='utf-8'><meta "
        "name='viewport' content='width=device-width, initial-scale=1'>";
    html += "<style>body{font-family:sans-serif;background:#121212;color:#eee;"
            "text-align:center;padding:20px;}";
    html += ".card{background:#1e1e1e;border-radius:12px;padding:20px;margin:"
            "15px auto;max-width:300px;}";
    html += ".disabled{opacity:0.4;pointer-events:none;}";
    html += "button{border:none;border-radius:8px;padding:12px "
            "20px;margin:5px;cursor:pointer;font-weight:bold;}";
    html += ".norm{background:#2e7d32;color:white;} "
            ".devi{background:#c62828;color:white;}";
    html += ".stat{margin-top:15px;display:flex;justify-content:center;}";
    html += "</style></head><body><h1>Controle Moteurs</h1>";
    html +=
        "<div id='m1card' class='card'><h2>Moteur 1</h2><button class='norm' "
        "onclick=\"send('m1','droit')\">DROIT</button><button class='devi' "
        "onclick=\"send('m1','tourner')\">TOURNER</button><div class='stat' "
        "id='m1stat'></div></div>";
    html +=
        "<div id='m2card' class='card'><h2>Moteur 2</h2><button class='norm' "
        "onclick=\"send('m2','droit')\">DROIT</button><button class='devi' "
        "onclick=\"send('m2','tourner')\">TOURNER</button><div class='stat' "
        "id='m2stat'></div></div>";
    html += "<script>";
    html += "const svgs = {";
    html += "'IdleNORM':'<svg width=\"40\" height=\"40\"><path d=\"M 10 35 L "
            "10 16 L 10 4\" fill=\"none\" stroke=\"white\" "
            "stroke-width=\"4\"/></svg>',";
    html += "'IdleDEVI':'<svg width=\"40\" height=\"40\"><path d=\"M 10 35 L "
            "10 16 L 22 4\" fill=\"none\" stroke=\"white\" "
            "stroke-width=\"4\"/></svg>',";
    html += "'Moving':'<svg width=\"40\" height=\"40\"><path d=\"M 10 35 L 10 "
            "16\" fill=\"none\" stroke=\"white\" "
            "stroke-width=\"4\"/></svg>'";
    html += "};";
    html += "function send(m,c){fetch('/'+m+'/'+c).then(refresh);}";
    html += "function refresh(){fetch('/status').then(r=>r.json()).then(d=>{";
    html += "document.getElementById('m1card').className='card "
            "'+(d.m1connected?'':'disabled');";
    html += "document.getElementById('m1stat').innerHTML=d.m1status=='Moving' "
            "|| d.m1dir=='UNKN'?"
            "svgs.Moving:svgs['Idle'+d.m1dir];";
    html += "document.getElementById('m2card').className='card "
            "'+(d.m2connected?'':'disabled');";
    html += "document.getElementById('m2stat').innerHTML=d.m2status=='Moving' "
            "|| d.m2dir=='UNKN'?"
            "svgs.Moving:svgs['Idle'+d.m2dir];";
    html += "});}refresh();setInterval(refresh,1000);</script></body></html>";
    return html;
}

void handleRoot()
{
    server.send(200, "text/html", buildPage());
}

void handleM1Droit()
{
    sendMotorCommand(SerialMotor1, Motor1_Status, NORM, Motor1_CommandSentTime);
    server.send(200, "text/plain", "OK");
}
void handleM1Tourner()
{
    sendMotorCommand(SerialMotor1, Motor1_Status, DEVI, Motor1_CommandSentTime);
    server.send(200, "text/plain", "OK");
}
void handleM2Droit()
{
    sendMotorCommand(SerialMotor2, Motor2_Status, NORM, Motor2_CommandSentTime);
    server.send(200, "text/plain", "OK");
}
void handleM2Tourner()
{
    sendMotorCommand(SerialMotor2, Motor2_Status, DEVI, Motor2_CommandSentTime);
    server.send(200, "text/plain", "OK");
}

void handleStatus()
{
    String json =
        "{\"m1connected\":" + String(Motor1_Connected ? "true" : "false")
        + ",\"m1status\":\"" + statusToString(Motor1_Status) + "\",\"m1dir\":\""
        + dirToString(M1_Dir)
        + "\",\"m2connected\":" + String(Motor2_Connected ? "true" : "false")
        + ",\"m2status\":\"" + statusToString(Motor2_Status) + "\",\"m2dir\":\""
        + dirToString(M2_Dir) + "\"}";
    server.send(200, "application/json", json);
}

void setupServer()
{
    server.on("/", handleRoot);
    server.on("/m1/droit", handleM1Droit);
    server.on("/m1/tourner", handleM1Tourner);
    server.on("/m2/droit", handleM2Droit);
    server.on("/m2/tourner", handleM2Tourner);
    server.on("/status", handleStatus);
    server.begin();
}

void setup()
{
    Wire.begin(SDA_PIN, SCL_PIN);
    setupLCD();
    Serial.begin(9600);
    Serial.println("Starting...");
    setupPins();
    SerialMotor1.begin(9600, SERIAL_8N1, 32, 33); // RX, TX
    SerialMotor2.begin(9600, SERIAL_8N1, 22, 23); // RX, TX
    SerialMotor1.setTimeout(50);
    SerialMotor2.setTimeout(50);
    runInitPhase();
    connectWifi();
    setupServer();
}

void loop()
{
    server.handleClient();

    handleButton(Butt1, lastButt1_State, Motor1_Status, SerialMotor1, M1_Dir,
                 18, 2, Motor1_CommandSentTime);
    handleButton(Butt2, lastButt2_State, Motor2_Status, SerialMotor2, M2_Dir,
                 18, 3, Motor2_CommandSentTime);

    handleMotorSerial(SerialMotor1, Motor1_Status, M1_Dir, 18, 2,
                       Motor1_CommandSentTime);
    handleMotorSerial(SerialMotor2, Motor2_Status, M2_Dir, 18, 3,
                       Motor2_CommandSentTime);

    checkMotorTimeout(Motor1_Status, Motor1_CommandSentTime, 2);
    checkMotorTimeout(Motor2_Status, Motor2_CommandSentTime, 3);
}