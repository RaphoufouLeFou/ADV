#include <Servo.h>

#define MIN 18
#define MAX 90

Servo servo;
int pos = 0;

enum State
{
    DEVI,
    NORM,
};

enum Command
{
    CMD_INIT,
    CMD_NORM,
    CMD_DEVI,
    CMD_UNKNOWN,
};

State s = NORM;

void setupServo()
{
    servo.attach(2);
}

Command parseCommand(const String& data)
{
    if (data.indexOf("INIT") != -1)
    {
        return CMD_INIT;
    }
    if (data.indexOf("NORM") != -1)
    {
        return CMD_NORM;
    }
    if (data.indexOf("DEVI") != -1)
    {
        return CMD_DEVI;
    }
    return CMD_UNKNOWN;
}



void moveToNorm()
{
    for (pos = MIN; pos <= MAX; pos += 1)
    {
        servo.write(pos);
        delay(30);
    }
    pos -= 5;
    servo.write(pos);
    Serial.readString();
    Serial.println("DONE:NORM");
    s = NORM;
}

void moveToDevi()
{
    for (pos = MAX; pos >= MIN; pos -= 1)
    {
        servo.write(pos);
        delay(30);
    }
    pos += 5;
    servo.write(pos);
    Serial.readString();
    Serial.println("DONE:DEVI");
    s = DEVI;
}

void handleNorm()
{
    if (s == NORM)
    {
        Serial.println("SKIP:NORM");
    }
    else
    {
        Serial.println("RECV:NORM");
        moveToNorm();
    }
}

void handleInit()
{
    Serial.println("INIT:NORM");
    moveToNorm();
}

void handleDevi()
{
    if (s == DEVI)
    {
        Serial.println("SKIP:DEVI");
    }
    else
    {
        Serial.println("RECV:DEVI");
        moveToDevi();
    }
}

void handleUnknown(const String& data)
{
    Serial.print("UNKN:");
    Serial.println(data);
}

void processCommand(const String& data)
{
    switch (parseCommand(data))
    {
    case CMD_INIT:
        handleInit();
        break;
    case CMD_NORM:
        handleNorm();
        break;
    case CMD_DEVI:
        handleDevi();
        break;
    default:
        handleUnknown(data);
        break;
    }
}

void setup()
{
    setupServo();
    Serial.begin(9600);

    Serial.setTimeout(50);
    Serial.println("Booting...");
}

void loop()
{
    if (Serial.available())
    {
        String data = Serial.readString();
        processCommand(data);
    }
}
